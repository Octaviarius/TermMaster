"""Run one isolated synthetic AuditProfile soak and validate its complete block journal."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
from datetime import datetime, timezone


def summarize_journal(journal, seconds):
    """Verify active load independently of process shutdown."""
    digest = hashlib.sha256()
    previous = 0
    peak_history = 0
    hours = []
    blocks = 0
    with journal.open("rb") as stream:
        for index, line in enumerate(stream, start=1):
            digest.update(line)
            row = json.loads(line)
            elapsed = row["elapsedMs"]
            counts = (row["block"], row["tabs"], row["bytes"], row["packets"], row["rounds"])
            if counts != (index, 1, 4096, 250, 250) or elapsed <= previous:
                raise ValueError(f"Invalid block sequence or payload at {index}")
            if not peak_history <= row["history"] <= 10000 or len(row["privateMiB"]) != 2:
                raise ValueError(f"Invalid history or memory samples at {index}")
            peak_history = row["history"]
            hour = previous // 3600000
            if len(hours) == hour:
                hours.append(dict(firstBlock=index, minMiB=row["privateMiB"][0], maxMiB=0,
                                  maxTurnMs=0, maxBlockMs=0, paints=0, cpuMs=0))
            bucket = hours[hour]
            bucket.update(lastBlock=index, elapsedMs=elapsed, history=peak_history,
                          minMiB=min(bucket["minMiB"], *row["privateMiB"]),
                          maxMiB=max(bucket["maxMiB"], *row["privateMiB"]),
                          lastMiB=row["privateMiB"][-1],
                          maxTurnMs=max(bucket["maxTurnMs"], row["turnMs"][-1]),
                          maxBlockMs=max(bucket["maxBlockMs"], elapsed - previous),
                          paints=bucket["paints"] + row["paints"],
                          cpuMs=bucket["cpuMs"] + row["cpuMs"])
            previous = elapsed
            blocks = index
    if previous < seconds * 1000:
        raise ValueError("Incomplete load interval")
    if seconds >= 90 and peak_history != 10000:
        raise ValueError("History did not reach capacity")
    return dict(secondsRequested=seconds, activeMs=previous, blocks=blocks,
                packets=blocks * 250,
                sha256=digest.hexdigest(), hours=hours)


def summarize(journal, report, seconds):
    summary = summarize_journal(journal, seconds)
    if summary["activeMs"] != report["activeMs"] or summary["blocks"] != report["blocks"]:
        raise ValueError("Inconsistent final report")
    summary["closedMiB"] = report["closedMiB"]
    return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--seconds", type=int, default=90)
    args = parser.parse_args()
    if not 1 <= args.seconds <= 86400:
        parser.error("duration must be 1 to 86400 seconds")
    directory = args.directory.resolve()
    directory.mkdir(parents=True, exist_ok=False)
    journal = directory / "Blocks.jsonl"
    env = {k: v for k, v in os.environ.items() if not k.startswith("TERMASTER_AUDIT_")}
    env.update(QT_QPA_PLATFORM="windows", QT_SCALE_FACTOR="1", TERMASTER_AUDIT_SOAK="1",
               TERMASTER_AUDIT_JOURNAL=str(journal), TERMASTER_AUDIT_SECONDS=str(args.seconds))
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow = subprocess.SW_HIDE
    start = datetime.now(timezone.utc).isoformat()
    result = directory / "Final.json"
    with result.open("xb") as out, (directory / "Probe.log").open("xb") as err:
        subprocess.run([args.executable.resolve()], env=env, stdout=out, stderr=err,
                       startupinfo=startup, check=True)
    finish = datetime.now(timezone.utc).isoformat()
    summary = summarize(journal, json.loads(result.read_bytes()), args.seconds)
    summary.update(startedUtc=start, finishedUtc=finish)
    (directory / "Summary.json").write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
