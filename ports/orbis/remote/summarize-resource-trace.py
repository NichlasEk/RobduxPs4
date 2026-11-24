"""Summarize private 0.81 resource logs. Pass either or both rotating parts."""
import argparse
from collections import Counter, defaultdict
from pathlib import Path

STAGES = ["", "cache miss", "cache open", "cache read", "cache publish",
          "APK request", "APK result", "GL pixels", "GL decode", "GL snapshot",
          "engine request", "engine failure", "engine disconnect", "join phase",
          "GL error site"]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("parts", nargs="+", type=Path)
    events = {}
    for path in parser.parse_args().parts:
        for line in path.read_text().splitlines():
            row = dict(word.split("=", 1) for word in line.split() if "=" in word)
            if not all(key in row for key in ("seq", "us", "stage", "id", "rev", "status", "bytes", "sample")):
                continue
            events[int(row["seq"])] = row
    stages = Counter()
    samples = defaultdict(set)
    gpu = defaultdict(set)
    errors = Counter()
    for _, row in sorted(events.items()):
        stage, status = int(row["stage"]), int(row["status"])
        stages[STAGES[stage]] += 1
        identity = row["id"], row["rev"]
        if status:
            errors[STAGES[stage], status] += 1
        if stage in (7, 8, 9) and not status:
            gpu[identity].add(stage)
        if stage in (3, 6, 7, 8) and not status and int(row["sample"], 16):
            samples[row["bytes"], row["sample"]].add(stage)
        if stage in (11, 12, 13):
            print(STAGES[stage], "us", row["us"], "id", row["id"], "status", status)
    print("Distinct GPU revisions with both CPU input and a ready snapshot:",
          sum(9 in s and bool(s & {7, 8}) for s in gpu.values()))
    print("Matching size/prefix samples across file and GL (candidates only):",
          sum(bool(s & {3, 6}) and bool(s & {7, 8}) for s in samples.values()))
    print("Recorded events:", dict(stages))
    print("Recorded nonzero status:", dict(errors))


if __name__ == "__main__":
    main()
