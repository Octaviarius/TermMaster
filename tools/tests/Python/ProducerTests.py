"""Synthetic producer admission and owner-loop lifecycle checks."""
import asyncio
from pathlib import Path
import sys
import threading
import unittest

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'src' / 'PythonProcessor' / 'Runtime'))
from termaster import SendStatus
from termaster.Sdk import Context


class ProducerTests(unittest.IsolatedAsyncioTestCase):
    def context(self, **limits):
        self.outputs = []
        self.logs = []
        self.owner = threading.get_ident()
        def publish(port, data, request):
            self.assertEqual(threading.get_ident(), self.owner)
            self.outputs.append((port, data, request))
        context = Context(publish, None, lambda *args: self.logs.append(args),
                          dict(maxBytes=4, maxChunks=2, **limits))
        context._bind_loop()
        return context

    async def test_byte_packet_bounds_snapshot_and_no_retry(self):
        context = self.context()
        results = []
        def producer(stop):
            borrowed = bytearray(b'a\0')
            results.append(context._send('out', memoryview(borrowed)).status)
            borrowed[:] = b'zz'
            results.append(context._send('out', b'bc').status)
            results.append(context._send('out', b'').status)
            results.append(context._send('out', b'x').status)
        context.create_thread(producer)
        context._activate_threads()
        # Joining this bounded fixture deliberately pauses draining to saturate it.
        context._workers[0][0].join(timeout=1)
        self.assertFalse(context._workers[0][0].is_alive())
        self.assertEqual(results, [SendStatus.Accepted, SendStatus.Accepted,
                                   SendStatus.WouldBlock, SendStatus.WouldBlock])
        await asyncio.sleep(0)
        self.assertEqual(self.outputs, [('out', b'a\0', 0), ('out', b'bc', 0)])
        await asyncio.sleep(0)
        self.assertEqual(len(self.outputs), 2)
        with self.assertRaises(ValueError):
            context._send('out', b'oversize')
        await context.close()
        self.assertEqual(context._send('out', b'').status, SendStatus.Closed)

    async def test_concurrent_producers_reserve_shared_capacity(self):
        context = self.context()
        barrier = threading.Barrier(2)
        results = []
        lock = threading.Lock()
        def producer(stop):
            barrier.wait(timeout=1)
            local = [context._send('out', bytes([i])).status for i in range(3)]
            with lock:
                results.extend(local)
        context.create_thread(producer)
        context.create_thread(producer)
        context._activate_threads()
        for thread, stop in context._workers:
            thread.join(timeout=1)
            self.assertFalse(thread.is_alive())
        self.assertEqual(results.count(SendStatus.Accepted), 2)
        self.assertEqual(results.count(SendStatus.WouldBlock), 4)
        await asyncio.sleep(0)
        self.assertEqual(len(self.outputs), 2)
        await context.close()

    async def test_close_before_activation_never_starts_workers(self):
        context = self.context()
        invoked = threading.Event()
        context.create_thread(lambda stop: invoked.set())
        await context.close()
        self.assertFalse(invoked.is_set())
        self.assertTrue(context._workers[0][1].is_set())
        self.assertIsNone(context._workers[0][0].ident)

    async def test_stop_event_join_discards_retired_output(self):
        context = self.context()
        exited = threading.Event()
        def producer(stop):
            context._send('out', b'old')  # Discarded results still insert exactly once.
            stop.wait()
            self.assertEqual(context._send('out', b'late').status, SendStatus.Closed)
            exited.set()
        context.create_thread(producer)
        context._activate_threads()
        # Close synchronously seals admission before the loop drains the wakeup.
        await context.close()
        self.assertTrue(exited.is_set())
        self.assertFalse(context._workers[0][0].is_alive())
        await asyncio.sleep(0)
        self.assertEqual(self.outputs, [])

    async def test_discarded_results_fifo_and_worker_error_owner_delivery(self):
        context = self.context()
        def producer(stop):
            context._send('out', b'1')
            context._send('out', b'2')
            raise RuntimeError('producer failed')
        context.create_thread(producer)
        context._activate_threads()
        context._workers[0][0].join(timeout=1)
        await asyncio.sleep(0)
        self.assertEqual([data for _, data, _ in self.outputs], [b'1', b'2'])
        self.assertTrue(any('producer failed' in str(entry) for entry in self.logs))
        await context.close()

    async def test_future_credit_before_and_after_wait_registration(self):
        for early in (False, True):
            with self.subTest(early=early):
                context = self.context()
                context._max_chunks = 1
                credits = []
                def publish(port, data, request):
                    self.outputs.append((port, data, request))
                    future = asyncio.get_running_loop().create_future()
                    credits.append(future)
                    return future
                context._publish = publish
                accepted = context._send('out', b'a')
                self.assertEqual(await accepted, SendStatus.Accepted)
                with self.assertRaises(RuntimeError):
                    await accepted
                blocked = context._send('out', b'b')
                self.assertEqual(blocked.status, SendStatus.WouldBlock)
                if early:
                    credits[0].set_result(None)
                    await asyncio.sleep(0)
                waiter = asyncio.ensure_future(blocked)
                await asyncio.sleep(0)
                if not early:
                    self.assertFalse(waiter.done())
                    self.assertEqual(len(self.outputs), 1)
                    credits[0].set_result(None)
                self.assertEqual(await asyncio.wait_for(waiter, 1), SendStatus.Accepted)
                self.assertEqual(blocked.status, SendStatus.WouldBlock)
                self.assertEqual([data for _, data, _ in self.outputs], [b'a', b'b'])
                with self.assertRaises(RuntimeError):
                    await blocked
                await context.close()

    async def test_discarded_blocked_future_credit_never_retries(self):
        context = self.context()
        context._max_chunks = 1
        credit = asyncio.get_running_loop().create_future()
        context._publish = lambda *args: credit
        self.assertEqual(context._send('out', b'a').status, SendStatus.Accepted)
        context._send('out', b'b')
        credit.set_result(None)
        await asyncio.sleep(0)
        self.assertFalse(context._send_queue)
        self.assertFalse(context._inflight)
        await context.close()

    async def test_worker_and_coroutine_share_fifo(self):
        context = self.context()
        context._max_chunks = 1
        context.create_thread(lambda stop: context._send('out', b'a'))
        context._activate_threads()
        context._workers[0][0].join(timeout=1)
        result = context._send('out', b'b')
        self.assertEqual(result.status, SendStatus.WouldBlock)
        self.assertEqual(await asyncio.wait_for(result, 1), SendStatus.Accepted)
        self.assertEqual([packet[1] for packet in self.outputs], [b'a', b'b'])
        await context.close()

    async def test_wait_cancellation_and_close_do_not_insert(self):
        for close in (False, True):
            with self.subTest(close=close):
                context = self.context()
                context._max_chunks = 1
                credit = asyncio.get_running_loop().create_future()
                calls = []
                def publish(port, data, request):
                    calls.append(data)
                    return credit
                context._publish = publish
                context._send('out', b'a')
                blocked = context._send('out', b'b')
                waiter = asyncio.ensure_future(blocked)
                await asyncio.sleep(0)
                if close:
                    await context.close()
                    with self.assertRaises(RuntimeError):
                        await waiter
                else:
                    waiter.cancel()
                    with self.assertRaises(asyncio.CancelledError):
                        await waiter
                    credit.set_result(None)
                    await asyncio.sleep(0)
                    await context.close()
                self.assertEqual(calls, [b'a'])
                self.assertIsNone(blocked._pending)

    async def test_retained_refusals_have_separate_budget(self):
        context = self.context()
        context._max_chunks = 1
        credit = asyncio.get_running_loop().create_future()
        context._publish = lambda *args: credit
        context._send('out', b'a')
        retained = context._send('out', b'b')
        with self.assertRaises(ValueError):
            context._send('out', b'c')
        del retained
        next_result = context._send('out', b'c')
        self.assertEqual(next_result.status, SendStatus.WouldBlock)
        await context.close()


if __name__ == '__main__':
    unittest.main()
