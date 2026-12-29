"""Summarize camera and controller results separately. Keep excluded samples."""
from pathlib import Path
import csv
import json
import sys
from statistics import median
from math import ceil


def summary(values):
    valid = sorted(v for v in values if v is not None)
    if not valid:
        return '—'
    p90 = valid[ceil(.9*len(valid))-1]
    return f'{median(valid):.0f}/{p90:.0f} ({len(valid)}/{len(values)})'


def read(paths):
    rows = []
    for path in paths:
        for filename in ('records.jsonl', 'settled.jsonl'):
            dataset = path/filename
            if not dataset.is_file():
                continue
            for line in dataset.read_text().splitlines():
                r = json.loads(line)
                source = r.get('source', '')
                target = r['target']
                phase = 'local' if filename=='settled.jsonl' else r['kind']
                preload = r.get('preload') or {}
                fields = dict(run=path.name, phase=phase, tone='mono' if target>=5 else 'gray',
                              prediction=int(r['hit']), source=source, target=target,
                              illustrated=int(target==0), repeat=r.get('index',''), sequence=r['sequence'],
                              preload_ms=preload.get('complete_ms'),
                              rejection=r.get('rejected',''), dark_ghost=r.get('residual',{}).get('black_to_white'))
                for name in ('read_ms','calibrated_ms','stable_ms','ink_ms','clear_ms','illustration_ms',
                             'preview_ms','complete_ms','wall_ms','match','start_match','end_match'):
                    fields[name]=r.get(name)
                rows.append(fields)
    return rows


def report(rows):
    print('Run  phase  tone  predicted   read   marker-adjusted   stable   preview   complete')
    keys = ['run','phase','tone','prediction']
    for group in sorted({tuple(r[k] for k in keys) for r in rows}):
        samples = [r for r in rows if tuple(r[k] for k in keys)==group]
        if group[1]=='rapid':
            samples = [r for r in samples if r['repeat']>=1]
        if group[1]=='reference':
            continue
        print(*group,*[summary([s[k] for s in samples]) for k in
                       ('read_ms','calibrated_ms','stable_ms','preview_ms','complete_ms')])


if __name__ == '__main__':
    rows = read([Path(arg) for arg in sys.argv[2:]])
    with Path(sys.argv[1]).open('w',newline='') as f:
        writer = csv.DictWriter(f,fieldnames=rows[0],lineterminator='\n')
        writer.writeheader()
        writer.writerows(rows)
    report(rows)
