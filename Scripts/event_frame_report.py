"""Report the delivered Festival build's real-time, screenshot-free timing run."""
import argparse
import csv
import json
import math
import re
import statistics
from pathlib import Path


CAMERA = {
    3: "stacked opening broadcast", 4: "full field", 5: "course tracking",
    6: "featured action", 7: "home straight drone", 8: "chase", 9: "rider", 13: "lap bell",
}


def distribution(samples):
    intervals = sorted(row["frame_ms"] for row in samples)
    count = len(intervals)
    seconds = sum(intervals) / 1000
    median = statistics.median(intervals)
    p95 = intervals[math.ceil(count * 0.95) - 1]
    slow = intervals[-math.ceil(count * 0.01):]
    stats = {
        "samples": count,
        "wall_seconds": round(seconds, 4),
        "mean_fps": round(count / seconds, 2),
        "median_frame_ms": round(median, 3),
        "median_interval_fps": round(1000 / median, 2),
        "p95_frame_ms": round(p95, 3),
        "p95_interval_fps": round(1000 / p95, 2),
        "p99_frame_ms": round(intervals[math.ceil(count * 0.99) - 1], 3),
        "one_percent_low_fps": round(1000 / statistics.mean(slow), 2),
        "longest_frame_ms": round(intervals[-1], 3),
    }
    for key in ("game_thread_ms", "render_thread_ms", "gpu_ms"):
        values = [row[key] for row in samples if row[key] > 0]
        stats[f"median_{key}"] = round(statistics.median(values), 3) if values else None
    return stats


def report(source):
    status = source.with_name("status.txt").read_text(encoding="utf-8-sig")
    if "Unrecorded real-time run" not in status or not re.search(r"^PASS ", status, re.MULTILINE):
        raise ValueError("Expected the matching completed -FestivalCheck -FestivalNoFrames real-time run")
    data = []
    with source.open(encoding="utf-8-sig", newline="") as stream:
        for entry in csv.DictReader(stream):
            row = {key: float(entry[key]) for key in ("race_seconds", "frame_ms", "game_thread_ms", "render_thread_ms", "gpu_ms")}
            if not all(math.isfinite(value) for value in row.values()) or row["frame_ms"] <= 0:
                raise ValueError("Invalid timing sample")
            if data and row["race_seconds"] < data[-1]["race_seconds"]:
                raise ValueError("Race clock ran backwards")
            row["camera"] = int(entry["broadcast_shot"])
            row["split"] = bool(int(entry["opening_split"]))
            data.append(row)
    if not data:
        raise ValueError("Empty race timing file")
    feeds = {}
    for label, split in (("opening_split", True), ("after_opening", False)):
        group = [row for row in data if row["split"] == split]
        if not group:
            raise ValueError(f"Missing broadcast phase: {label}")
        feeds[label] = distribution(group)
    by_camera = {}
    for index in sorted({row["camera"] for row in data}):
        rows = [row for row in data if row["camera"] == index]
        by_camera[f"{index} {CAMERA.get(index, 'transition')}"] = distribution(rows)
    dims = re.search(r"^Frame .*?, (\d+)x(\d+)\.", status, re.MULTILINE)
    field = re.search(r"Teams (\d+); 3D models bound (\d+)", status)
    return {
        "teams": int(field[1]) if field else None,
        "bound_models": int(field[2]) if field else None,
        "output_pixels": [int(dims[1]), int(dims[2])] if dims else None,
        "settings": dict(re.findall(r"^((?:r|sg|t)\.\S+) (\S+)\s*$", status, re.MULTILINE)),
        "measured_clock_range_seconds": [data[0]["race_seconds"], data[-1]["race_seconds"]],
        "race": distribution(data), "broadcast_phases": feeds, "cameras": by_camera,
        "method": "Wall time between consecutive game ticks during the live race. No PNG or video capture. "
                  "1% low is the reciprocal mean interval of the slowest 1% of frames. GPU and thread fields are engine cycle samples.",
    }


if __name__ == "__main__":
    args = argparse.ArgumentParser()
    args.add_argument("frames_csv", type=Path)
    args.add_argument("--output", type=Path)
    options = args.parse_args()
    output = json.dumps(report(options.frames_csv), ensure_ascii=False, indent=2)
    if options.output:
        options.output.write_text(output + "\n", encoding="utf-8")
    print(output)
