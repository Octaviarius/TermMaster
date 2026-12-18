"""Run three fresh-process comparisons with rotated backend orders; never build."""
import argparse
import json
import os
from pathlib import Path
import platform
import statistics
import subprocess
import sys
import time


def aggregate(runs):
    values = {}
    for run in runs:
        for case in run["cases"]:
            key = (case["backend"], case["facade"], case["nodes"], case.get("paired", False))
            for sample in case["samples"]:
                bucket = values.setdefault((*key, sample["packetBytes"]), {})
                for field in ("packetsps", "throughputMiBps", "p50packetms", "p95packetms",
                              "rxP95ms", "txP95ms", "maxCompletionSkewMs", "peakQueuedBytes"):
                    if field in sample:
                        bucket.setdefault(field, []).append(sample[field])
                for field in ("startupMs", "stopMs"):
                    if field in case:
                        bucket.setdefault(field, []).append(case[field])
    return [dict(backend=key[0], facade=key[1], nodes=key[2], paired=key[3], packetBytes=key[4],
                 runs=len(next(iter(bucket.values()))),
                 **{field: max(samples) if field == "peakQueuedBytes" else statistics.median(samples)
                    for field, samples in bucket.items()})
            for key, bucket in sorted(values.items())]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("--iterations", type=int, default=1000)
    parser.add_argument("--dispatch", action="store_true", help="Compare one and two Lineflow nodes with Pass.py")
    parser.add_argument("--sdk", action="store_true", help="Add low-level and coroutine C++ controls")
    parser.add_argument("--timeout", type=float, default=90)
    parser.add_argument("--output", type=Path, required=True, help="Durable JSON summary including all raw runs")
    parser.add_argument("--dll-directory", type=Path, action="append", default=[])
    args = parser.parse_args()
    executable = args.executable.resolve(strict=True)
    if not 10 <= args.iterations <= 10000:
        parser.error("iterations must be between 10 and 10000")
    if not 1 <= args.timeout <= 300:
        parser.error("timeout must be between 1 and 300 seconds")
    environment = os.environ.copy()
    if args.dll_directory:
        environment["PATH"] = os.pathsep.join(str(path.resolve()) for path in args.dll_directory) + os.pathsep + environment.get("PATH", "")
    report = {"runnerPython": sys.version, "platform": platform.platform(),
              "cpu": platform.processor() or os.environ.get("PROCESSOR_IDENTIFIER", "unreported"),
              "logicalCpus": os.cpu_count(), "executable": str(executable),
              "aggregation": "median across three fresh processes with rotated backend orders",
              "iterations": args.iterations, "timeoutSecondsPerRun": args.timeout, "runs": []}
    orders = ("native,pipe,embedded", "pipe,embedded,native", "embedded,native,pipe")
    if args.sdk:
        orders = ("control,native,async,pipe,embedded", "pipe,embedded,async,native,control",
                  "embedded,async,control,pipe,native")
    exit_code = 0
    for index, order in enumerate(orders):
        command = [str(executable), "--iterations", str(args.iterations), "--order", order]
        if args.dispatch:
            command.extend(["--dispatch", str(Path(__file__).resolve().parents[1] / "AuditLineflow" / "Pass.py")])
        started = time.perf_counter()
        try:
            process = subprocess.run(command, capture_output=True, text=True, encoding="utf-8", errors="replace",
                                     env=environment, timeout=args.timeout, check=False)
        except subprocess.TimeoutExpired as error:
            # The benchmark makes no claim to interrupt embedded Python safely.
            # subprocess.run kills and joins the entire benchmark process here.
            report["error"] = f"Run {index + 1} exceeded {args.timeout:g} seconds and was terminated"
            report["timeoutStdout"] = (error.stdout or b"").decode("utf-8", "replace") if isinstance(error.stdout, bytes) else error.stdout
            report["timeoutStderr"] = (error.stderr or b"").decode("utf-8", "replace") if isinstance(error.stderr, bytes) else error.stderr
            exit_code = 1
            break
        try:
            result = json.loads(process.stdout)
        except json.JSONDecodeError:
            report["error"] = f"Run {index + 1} returned invalid JSON (exit {process.returncode})"
            report["invalidStdout"] = process.stdout
            report["invalidStderr"] = process.stderr
            exit_code = 1
            break
        result["runnerElapsedSeconds"] = time.perf_counter() - started
        result["stderr"] = process.stderr
        result["exitCode"] = process.returncode
        report["runs"].append(result)
        if process.returncode or result.get("error") or not result.get("finalizedAfterJoinedWorkers"):
            report["error"] = f"Run {index + 1} did not complete successfully"
            exit_code = 1
            break
        print(f"Completed comparison {index + 1}/3 ({order})", file=sys.stderr)
    if not exit_code:
        report["medians"] = aggregate(report["runs"])
        report["embeddedInitializeMsMedian"] = statistics.median(run["embeddedInitializeMs"] for run in report["runs"])
    args.output = args.output.resolve()
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"report": str(args.output), "successfulRuns": len(report["runs"]), "error": report.get("error")}, ensure_ascii=False))
    return exit_code


if __name__ == "__main__":
    raise SystemExit(main())
