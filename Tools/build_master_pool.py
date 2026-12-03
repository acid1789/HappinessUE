"""Build/verify the compiled Master seed pool using the Puzzle commandlet.

Close this checkout's editor and build HappinessEditor first. Generate 100 single
candidates per clue/stage, retain the 20 with the most solve steps (rating, then seed
break ties), write MasterPuzzlePoolData.inl, rebuild, then run --verify.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
import json
import math
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / 'Tools'))
from editor import engine_directory

SAVED = ROOT / 'Saved' / 'MasterPool'
DATA = ROOT / 'Source/Happiness/HappinessClassic/MasterPuzzlePoolData.inl'
SAMPLES = 100
KEEP = 20


def definitions():
    classic = ROOT / 'Source/Happiness/HappinessClassic'
    tree = (classic / 'CampaignTree.cpp').read_text()
    columns = tree.split('static const TArray<TArray<ECampaignLesson>> Columns =', 1)[1].split('return Columns;', 1)[0]
    names = re.findall(r'ECampaignLesson::(\w+)', columns)
    assert len(names) == len(set(names))
    enum = (classic / 'CampaignLesson.h').read_text().split('enum class ECampaignLesson', 1)[1]
    values = {name: i for i, name in enumerate(re.findall(r'^\s*(\w+),', enum, re.M))}
    campaign = (classic / 'CampaignProgress.cpp').read_text()
    stages = re.search(r'CampaignStages\s*=\s*\{(.*?)\};', campaign, re.S)[1]
    first = len(re.findall(r'\{\s*\d+,\s*\d+,\s*\d+\s*\}', stages))
    master = re.search(r'CampaignMaster\s*=\s*\{(.*?)\};', campaign, re.S)[1]
    master_stages = [tuple(map(int, entry)) for entry in re.findall(r'\{\s*(\d+),\s*(\d+),\s*(\d+)\s*\}', master)]
    assert master_stages == [(8, 1, 0), (8, 2, 4)]
    return [(name, values[name], first + i, difficulty, i, len(master_stages))
            for name in names for i, (_, difficulty, _) in enumerate(master_stages)]


def raw_seed(counter, lesson, master_index, master_count):
    return (((counter * master_count + master_index) << 6) | lesson) | (1 << 28) | (1 << 27)


def read_records(path):
    return [json.loads(line) for line in path.read_text(encoding='utf-8-sig').splitlines() if line.strip()]


def check_record(record):
    assert len(record['solution']) == 64
    for row in range(8):
        assert sorted(record['solution'][row * 8:row * 8 + 8]) == list(range(8))
    assert record['clues'] and all(isinstance(value, int) and 0 <= value < 2**63 for value in record['clues'])
    assert math.isfinite(record['rating']) and record['rating'] > 0 and record['steps'] > 0


def run_case(case, executable, verify, reuse):
    name, lesson, stage, difficulty, master_index, master_count = case
    kind = 'runtime' if verify else 'samples'
    stem = SAVED / f'{name}_{stage}_{kind}'
    records_path = stem.with_suffix('.jsonl')
    report_path = stem.with_suffix('.txt')
    if not reuse or not records_path.exists() or not report_path.exists():
        args = [str(executable), str(ROOT / 'Happiness.uproject'), '-run=Puzzle', '-campaignmode',
                f'-lesson={name}', f'-stage={stage}', f'-seeds=0-{KEEP - 1 if verify else SAMPLES - 1}',
                f'-masterpoolout={records_path}', f'-out={report_path}', f'-abslog={stem.with_suffix(".log")}',
                '-unattended', '-nopause', '-nosplash', '-nullrhi', '-nosound']
        if not verify:
            args.append('-nomasterpool')
        with stem.with_suffix('.stdout').open('wb') as log:
            subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
    report = report_path.read_text(encoding='utf-8-sig')
    assert 'analyzeFail=0 hintFail=0 withErrors=0' in report, report
    assert 'failedToRequireLesson=0' in report and 'fails=0' in report, report
    records = read_records(records_path)
    assert len(records) == (KEEP if verify else SAMPLES), (stem, len(records))
    for i, record in enumerate(records):
        check_record(record)
        assert record['seed'] == raw_seed(i, lesson, master_index, master_count)
        assert record['pooled'] == verify
        assert record['lesson'] == lesson and record['difficulty'] == difficulty
    if verify:
        expected = read_records(SAVED / f'{name}_{stage}_selected.jsonl')
        for ordinal, (actual, selected) in enumerate(zip(records, expected)):
            reference = dict(selected)
            reference.pop('sourceSeed')
            reference['pooled'] = True
            assert actual == reference, (name, stage, ordinal, 'regenerated puzzle differs from selected candidate')
        selected_steps = [record['steps'] for record in expected]
        detail = f'selected-seed steps={min(selected_steps)}..{max(selected_steps)}'
    else:
        # Stable tie-breaks make regeneration deterministic. Present the hardest first.
        winners = sorted(records, key=lambda record: (-record['steps'], -record['rating'], record['seed']))[:KEEP]
        selected = []
        for ordinal, winner in enumerate(winners):
            entry = dict(winner)
            entry['sourceSeed'] = winner['seed']
            entry['seed'] = raw_seed(ordinal, lesson, master_index, master_count)
            selected.append(entry)
        path = SAVED / f'{name}_{stage}_selected.jsonl'
        path.write_text(''.join(json.dumps(record, separators=(',', ':')) + '\n' for record in selected), encoding='utf-8')
        detail = f'kept steps={winners[-1]["steps"]}..{winners[0]["steps"]} from 100'
    summary = next(line for line in report.splitlines() if line.startswith('SUMMARY'))
    return f'{name} stage={stage}: {detail}; {summary}'


def write_data(cases):
    records = []
    for name, _, stage, _, _, _ in cases:
        selected = read_records(SAVED / f'{name}_{stage}_selected.jsonl')
        assert len(selected) == KEEP
        records.extend(selected)
    records.sort(key=lambda record: record['seed'])
    assert len(set(record['seed'] for record in records)) == len(records)
    lessons = sorted({case[1] for case in cases})
    assert lessons == list(range(1, len(lessons) + 1)), 'Seed table requires dense playable lesson IDs'
    stage_count = len(cases) // len(lessons)
    lines = [
        '// Generated by Tools/build_master_pool.py; do not edit by hand.',
        f'// {len(cases)} Master stages, {KEEP} winners per stage from {SAMPLES} single candidates.',
        '// Ranked by solve steps, then rating, then source seed. Player order is hardest first.',
        '// Rows: puzzle counter, then Master stage. Columns: playable lesson ID minus one.',
        '// Only generation seeds are shipped; each selected puzzle is regenerated once when requested.',
        f'static constexpr int32 MasterPoolSeeds[][{len(lessons)}] = {{',
    ]
    for group in range(KEEP * stage_count):
        row = records[group * len(lessons):(group + 1) * len(lessons)]
        counter, master_index = divmod(group, stage_count)
        assert [record['seed'] for record in row] == [raw_seed(counter, lesson, master_index, stage_count) for lesson in lessons]
        lines.append('\t{ ' + ', '.join(str(record['sourceSeed']) for record in row) + ' },')
    lines += ['};', '']
    DATA.write_bytes('\n'.join(lines).encode('utf-8'))
    print(f'Wrote {len(records)} seeds ({len(records) * 4} compiled bytes) to {DATA}', flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--verify', action='store_true', help='after rebuilding, regenerate every selected seed and compare it with the offline winner')
    parser.add_argument('--write-selected', action='store_true', help='rewrite the seed table from existing selected records without generating candidates again')
    parser.add_argument('--reuse-finished', action='store_true', help='resume this generation/verification pass without repeating completed stage jobs')
    parser.add_argument('--workers', type=int, default=4, help='independent headless commandlet processes; not game worker threads')
    args = parser.parse_args()
    SAVED.mkdir(parents=True, exist_ok=True)
    cases = definitions()
    if args.write_selected:
        write_data(cases)
        return
    executable = engine_directory(ROOT / 'Happiness.uproject') / 'Binaries/Win64/UnrealEditor-Cmd.exe'
    report = []
    with ThreadPoolExecutor(max_workers=max(1, args.workers)) as executor:
        jobs = [executor.submit(run_case, case, executable, args.verify, args.reuse_finished) for case in cases]
        for future in as_completed(jobs):
            line = future.result()
            report.append(line)
            print(f'[{len(report)}/{len(cases)}] {line}', flush=True)
    (SAVED / ('verify.txt' if args.verify else 'generation.txt')).write_text('\n'.join(report) + '\n', encoding='utf-8')
    if not args.verify:
        write_data(cases)


if __name__ == '__main__':
    main()
