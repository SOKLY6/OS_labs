"""Summarize measured CSV without third-party packages."""
import csv
import statistics
from pathlib import Path

rows = list(csv.DictReader(Path(__file__).with_name('benchmark.csv').open()))
print('| Нагрузка | Алгоритм | Успешно / 48000 | alloc, нс | free, нс | U | E |')
print('|---|---|---:|---:|---:|---:|---:|')
for scenario in ('fixed64', 'mixed', 'boundary'):
    for algorithm in ('best_fit', 'power_of_two'):
        subset = [r for r in rows if r['scenario'] == scenario and r['algorithm'] == algorithm]
        values = [statistics.median(float(r[key]) for r in subset) for key in
                  ('successes', 'alloc_ns_per_attempt', 'free_ns_per_success', 'utilization', 'block_efficiency')]
        print(f'| {scenario} | {algorithm} | {values[0]:.0f} | {values[1]:.2f} | {values[2]:.2f} | {values[3]:.4f} | {values[4]:.4f} |')
