#!/usr/bin/env python3
"""Summarise our asset phase records without reading resource contents."""
import argparse
import json
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("log", type=Path)
args = parser.parse_args()
resources = {}
events = []
active = []
status = {}
phases = ("other", "lock", "lookup", "allocate", "extract", "crc", "descriptor")
with args.log.open(errors="replace") as source:
    for line in source:
        fields = line.split()
        if not fields or not fields[0].startswith("MENU_ASSET"):
            continue
        try:
            row = {key: int(value) for key, value in
                   (field.split("=", 1) for field in fields[1:])}
        except (ValueError, TypeError):
            continue  # An FTP snapshot can end partway through a log record.
        if fields[0] == "MENU_ASSET_TOTAL":
            if "key" in row and "total_us" in row:
                resources[row["key"]] = row
        elif fields[0] == "MENU_ASSET":
            if not all(k in row for k in ("start_us", "end_us", "tid", "key")):
                continue
            if row["end_us"] < row["start_us"]:
                continue
            row["elapsed_us"] = row["end_us"] - row["start_us"]
            events.append(row)
        elif fields[0] == "MENU_ASSET_ACTIVE":
            if all(k in row for k in ("at_us", "phase_at_us", "phase")):
                row["observed_phase_age_us"] = max(0, row["at_us"] - row["phase_at_us"])
                row["phase_name"] = phases[row["phase"]] if 0 <= row["phase"] < len(phases) else "unknown"
                active.append(row)
        elif fields[0] == "MENU_ASSET_STATUS":
            status = row
print(json.dumps({
    "resources_observed": len(resources),
    "completed_events_observed": len(events),
    "latest_drop_counters": status,
    "resource_phase_totals_us": {phase: sum(r.get(phase + "_us", 0)
                                             for r in resources.values()) for phase in phases},
    "slowest_resources": sorted(resources.values(), key=lambda r: r["total_us"], reverse=True)[:20],
    "slowest_completed_events": sorted(events, key=lambda r: r["elapsed_us"], reverse=True)[:20],
    "longest_observed_active_phases": sorted(active, key=lambda r: r["observed_phase_age_us"], reverse=True)[:20],
    "limitations": ["Concurrent cumulative resource snapshots are approximate.",
                    "Phase totals include overlapping thread time, not wall-clock attribution.",
                    "Completed event records exclude operations shorter than 10 ms.",
                    "Missing or dropped records do not establish absence of work."]
}, indent=2))
