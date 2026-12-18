"""Frozen staged-output baseline shared with native SDK conformance consumers."""
import asyncio
import json
from pathlib import Path
import unittest
import SdkTests

SIMPLE = SdkTests.SIMPLE
from termaster.Sdk import describe

FIXTURE = Path(__file__).with_name('SdkConformance.json')
SOURCES = {
    'identity': SIMPLE,
    'many': SIMPLE.replace('return data', "return [b'', data, b'\\x00\\xff']"),
    'mixed': SIMPLE.replace('return data', 'self.outgoing(data)\n        return data'),
    'invalid-result': SIMPLE.replace('return data', "return 'invalid'"),
    'throw-after-emit': SIMPLE.replace('return data', "self.outgoing(data)\n        raise RuntimeError('synthetic')"),
    'paired': '''from termaster import *
class Codeflow(Processor):
    tx = Input(flow='tx')
    txout = Output(flow='tx')
    rx = Input(flow='rx')
    rxout = Output(flow='rx')
    @handles(tx, output=txout)
    def send(self, data): return b'tx' + data
    @handles(rx, output=rxout)
    def receive(self, data): return b'rx' + data
''',
}
INVALID = {
    'missing-handler': SIMPLE.replace('@handles(incoming, output=outgoing)', '# no handler'),
    'duplicate-flows': SOURCES['paired'].replace("flow='tx'", "flow='rx'"),
}

def node(source):
    namespace = {}
    exec(source, namespace)
    return namespace['Codeflow']

class SharedFixtureTests(unittest.TestCase):
    def test_descriptions_and_validation(self):
        fixture = json.loads(FIXTURE.read_text(encoding='utf-8'))
        for name, expected in fixture['descriptions'].items():
            with self.subTest(name=name):
                self.assertEqual(describe(node(SOURCES[name])), expected)
        for case in fixture['validation']:
            with self.subTest(case=case['id']):
                with self.assertRaises(ValueError):
                    describe(node(INVALID[case['id']]))

class SharedProtocolTests(unittest.TestCase):
    setUp = SdkTests.ProtocolTests.setUp
    tearDown = SdkTests.ProtocolTests.tearDown
    create = SdkTests.ProtocolTests.create
    packet = SdkTests.ProtocolTests.packet
    # Inherit the protocol lifecycle helpers, without duplicating its test suite.
    def test_shared_packets(self):
        fixture = json.loads(FIXTURE.read_text(encoding='utf-8'))
        for index, case in enumerate(fixture['cases']):
            with self.subTest(case=case['id']):
                self.create(SOURCES[case['node']], node=str(index))
                packets, done = self.packet(bytes.fromhex(case['input']['hex']),
                                            node=str(index), port=case['input']['port'])
                self.assertEqual([{'port': p, 'hex': data.hex()} for p, data in packets],
                                 case['expected']['packets'])
                self.assertEqual(['output'] * len(packets) + ['done'],
                                 case['expected']['completionOrder'])
                error = done.get('error', '')
                category = ('mixed-results' if 'mix explicit' in error else
                            'invalid-packet' if 'packet must be' in error else
                            'handler-exception' if error else 'none')
                self.assertEqual(category, case['expected']['errorCategory'], error)

if __name__ == '__main__':
    unittest.main()
