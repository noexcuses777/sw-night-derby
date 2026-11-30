"""Summarize measured wall-clock intervals from -DerbyCapture, using the Python standard library."""
import argparse
import csv
import json
import math
import statistics
from pathlib import Path


def summarize(intervals):
    ordered = sorted(intervals)
    if not ordered:
        return None
    count = len(ordered)
    slow_count = max(1, math.ceil(count * .01))
    return {
        'frames': count,
        'seconds': round(sum(ordered) / 1000, 3),
        'mean_fps': round(1000 / statistics.mean(ordered), 2),
        'one_percent_low_fps': round(1000 / statistics.mean(ordered[-slow_count:]), 2),
        'median_ms': round(statistics.median(ordered), 3),
        'p95_ms': round(ordered[math.ceil(.95 * count) - 1], 3),
        'p99_ms': round(ordered[math.ceil(.99 * count) - 1], 3),
        'max_ms': round(ordered[-1], 3),
    }


def main():
    args = argparse.ArgumentParser()
    args.add_argument('csv', type=Path)
    args.add_argument('--output', type=Path)
    options = args.parse_args()
    with options.csv.open(encoding='utf-8-sig', newline='') as stream:
        samples = [row for row in csv.DictReader(stream) if row['live_race'] == '1']
    race = [(float(row['frame_interval_ms']), int(row['camera']), int(row['capture_readback_previous_frame']))
            for row in samples]
    if not race or any(not math.isfinite(interval) or interval <= 0 for interval, _, _ in race):
        raise ValueError('No valid complete live-race frame sequence')
    report = {'live_race_all': summarize([interval for interval, _, _ in race]),
              'excluding_marked_png_readback': summarize([interval for interval, _, readback in race if not readback]),
              'camera': {name: summarize([interval for interval, mode, _ in race if mode == index])
                         for index, name in enumerate(('broadcast', 'chase', 'rider'))}}
    for column in ('engine_game_ms', 'engine_render_ms', 'engine_gpu0_ms'):
        positive = [float(row[column]) for row in samples if row.get(column) and float(row[column]) > 0]
        if positive:
            report[column + '_median'] = round(statistics.median(positive), 3)
    result = json.dumps(report, indent=2)
    if options.output:
        options.output.write_text(result + '\n', encoding='utf-8')
    print(result)


if __name__ == '__main__':
    main()
