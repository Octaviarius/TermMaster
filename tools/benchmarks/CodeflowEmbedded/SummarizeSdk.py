"""Verify the dispatch matrix and publish portable metrics without local paths."""
import argparse
import json
from pathlib import Path


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def key(row):
    return tuple(row[k] for k in ("backend", "facade", "nodes", "paired", "packetBytes"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("comparison", type=Path)
    parser.add_argument("repeat", type=Path)
    parser.add_argument("native", type=Path)
    parser.add_argument("python", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    baseline = read(Path(__file__).resolve().parents[3] / "docs/benchmarks/LineflowSdkBaseline.json")
    previous = {key(row): row for row in baseline["medians"]}
    data = read(args.comparison)
    repeat = read(args.repeat)
    runs = data["runs"]
    for group in (data, repeat):
        if (group.get("error") or len(group["runs"]) != 3 or group["iterations"] != baseline["iterations"]
                or any(not r["dispatch"] or r["configuration"] != "Release"
                       or not r["finalizedAfterJoinedWorkers"] for r in group["runs"])):
            raise ValueError("Expected three successful Release dispatch runs at baseline iterations")
    expected = set(previous)
    for name in ("control", "async"):
        expected.update((name, *k[1:]) for k in previous if k[0] == "native")
    rows = data["medians"]
    for matrix in (rows, repeat["medians"]):
        if len(matrix) != len(expected) or {key(row) for row in matrix} != expected:
            raise ValueError("Incomplete SDK dispatch matrix")
    repeated = {key(row): row for row in repeat["medians"]}
    flags = 0
    for row in rows:
        check = repeated[key(row)]
        for sample in (row, check):
            if (sample["runs"] != 3 or sample["stopMs"] < 0 or sample["startupMs"] <= 0
                    or not 0 <= sample["peakQueuedBytes"] <= sample["packetBytes"] * (2 if sample["paired"] else 1)):
                raise ValueError(f"Invalid measurement for {key(row)}")
        row["peakQueuedBytes"] = max(row["peakQueuedBytes"], check["peakQueuedBytes"])
        old = previous.get(key(row))
        if old:
            latency = 100 * (row["p95packetms"] / old["p95packetms"] - 1)
            rate = 100 * (row["packetsps"] / old["packetsps"] - 1)
            latency2 = 100 * (check["p95packetms"] / old["p95packetms"] - 1)
            rate2 = 100 * (check["packetsps"] / old["packetsps"] - 1)
            row.update(p95DeltaPercent=round(latency, 2), rateDeltaPercent=round(rate, 2),
                       repeatP95DeltaPercent=round(latency2, 2), repeatRateDeltaPercent=round(rate2, 2),
                       flagged=min(latency, latency2) > 15 or max(rate, rate2) < -15)
            flags += row["flagged"]
        for field in ("packetsps", "throughputMiBps", "maxCompletionSkewMs"):
            if field in row:
                row[field] = round(row[field], 5)
    vectors = {"native": read(args.native), "python": read(args.python)}
    cases = [{v["case"] for v in group} for group in vectors.values()]
    if len(cases[0]) != 10 or cases[0] != cases[1]:
        raise ValueError("Expected ten matched standalone examples")
    host = {k: runs[0][k] for k in ("architecture", "configuration", "qtVersion", "pythonVersion",
                                     "operatingSystem", "logicalCpus")}
    result = dict(host=host, iterations=data["iterations"], aggregation=data["aggregation"],
                  peakQueuedBytes="Maximum payload accepted but not completed at the facade across all runs",
                  embeddedInitializeMsMedian=data["embeddedInitializeMsMedian"],
                  baselineCases=len(previous), flaggedCases=flags, medians=rows, standalone=vectors)
    args.output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(f"{len(rows)} measurements, {flags} of {len(previous)} matched cases flagged")


if __name__ == "__main__":
    main()
