"""Audit raw TofFix serial logs. Never modify or phase-fold measured values."""
import argparse
from collections import Counter
import json
from pathlib import Path
import statistics


def audit(text):
    frames, hits, data, rejected = {}, {}, {}, {}
    errors, boots = [], []
    session = 0
    for lineno, line in enumerate(text.splitlines(), 1):
        pos = line.find('SONAR_')
        if pos < 0:
            continue
        parts = line[pos:].strip().split(',')
        tag = parts[0]
        if tag == 'SONAR_BOOT':
            session += 1
            boots.append(','.join(parts[1:]))
            continue
        if tag not in ('SONAR_TOF', 'SONAR_HIT', 'SONAR_DATA', 'SONAR_REJECT'):
            continue
        try:
            key = (session, int(parts[1]))
            if tag == 'SONAR_TOF':
                assert len(parts) == 11
                assert key not in frames, 'duplicate TOF'
                frames[key] = list(map(int, parts[2:]))
            elif tag == 'SONAR_HIT':
                assert len(parts) == 11 and parts[2] in ('F', 'B')
                hit_key = (key, parts[2], int(parts[3]))
                assert 0 <= hit_key[2] < 12 and hit_key not in hits, 'invalid/duplicate hit'
                # raw, converted ticks, end, start, tof, calibration, pointer
                hits[hit_key] = [int(parts[4], 16), *map(int, parts[5:9]),
                                 int(parts[9], 16), int(parts[10], 16)]
            elif tag == 'SONAR_DATA':
                assert len(parts) == 5 and key not in data, 'invalid/duplicate DATA'
                data[key] = list(map(int, parts[2:]))
            else:
                assert key not in rejected, 'duplicate REJECT'
                rejected[key] = parts[2:]
        except (ValueError, AssertionError, IndexError) as exc:
            errors.append(f'line {lineno}: {tag}: {exc}')

    flags = Counter()
    complete = 0
    raw_dt = []
    previous = {}
    candidates = []
    for key, f in sorted(frames.items()):
        mf, mb, sf, sb, dt, ef, eb, de, flag = f
        flags[flag] += 1
        rows = [[hits.get((key, d, i)) for i in range(12)] for d in ('F', 'B')]
        if all(row is not None for direction in rows for row in direction):
            complete += 1
            for d, direction in enumerate(rows):
                if any(r[5] != direction[0][5] or r[6] != 0x03030c0c for r in direction):
                    errors.append(f'{key}: calibration/pointer changes within direction {d}')
                if not flag & 16:
                    if any(r[2] - r[3] != r[4] for r in direction):
                        errors.append(f'{key}: hit start/end identity failed {d}')
                    mean = sum(r[4] for r in direction[3:9]) // 6
                    if mean != (mf, mb)[d]:
                        errors.append(f'{key}: middle-six mean failed {d}')
        else:
            errors.append(f'{key}: missing hits; expected F/B 12 each')
        if not flag & 16:
            raw_dt.append(dt)
            if dt != mb - mf or de != eb - ef or de - dt != sb - sf:
                errors.append(f'{key}: frame start/end/dtof identity failed')
            old = previous.get(key[0])
            if old and old[0] + 1 == key[1]:
                df, db = mf - old[1], mb - old[2]
                n = round(db / 964000)
                if n and abs(db - n * 964000) <= 50000 and abs(df) <= 100000:
                    candidates.append({'session': key[0], 'seq': key[1],
                                       'delta_f_ps': df, 'delta_b_ps': db, 'cycles_candidate': n})
            previous[key[0]] = (key[1], mf, mb)
        if key in data and (flag != 0 or data[key] != [dt, mf, mb]):
            errors.append(f'{key}: rejected/mismatched frame emitted as DATA')
        if flag == 0 and key not in data:
            errors.append(f'{key}: missing accepted DATA line')
    for key in data:
        if key not in frames:
            errors.append(f'{key}: DATA without raw TOF')
    for key, d, i in hits:
        if key not in frames:
            errors.append(f'{key}: orphan hit {d}/{i}')
    if not frames:
        errors.append('No SONAR_TOF frames; this tool requires TofFix raw serial text, not exported CSV.')
    return {
        'boots': boots, 'calculated_frames': len(frames), 'complete_hit_frames': complete,
        'accepted_frames': len(data), 'hardware_rejections': len(rejected),
        'flags_count': dict(sorted(flags.items())),
        'hardware_rejection_reasons': dict(Counter(v[0] for v in rejected.values())),
        'raw_dtof_std_ps': statistics.pstdev(raw_dt) if raw_dt else None,
        'reverse_cycle_candidates': candidates, 'audit_errors': errors,
        'note': 'Candidate period 964000 ps is a diagnostic hypothesis. No correction or measured improvement is inferred.'
    }


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('log', type=Path)
    parser.add_argument('--out', type=Path)
    args = parser.parse_args()
    blob = args.log.read_bytes()
    for encoding in ('utf-8-sig', 'gb18030'):
        try:
            source = blob.decode(encoding)
            break
        except UnicodeDecodeError:
            pass
    else:
        source = blob.decode('utf-8', errors='replace')
    result = audit(source)
    output = json.dumps(result, ensure_ascii=False, indent=2)
    if args.out:
        args.out.write_text(output, encoding='utf-8')
    print(output)
    raise SystemExit(1 if result['audit_errors'] else 0)
