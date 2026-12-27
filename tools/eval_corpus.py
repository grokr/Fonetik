#!/usr/bin/env python3
"""Score Fonetik on the GitHub Typo Corpus halves made by tools/github_typos.py --all.

usage: tools/eval_corpus.py learn [--home DIR] [--every N] [--misses FILE]
       tools/eval_corpus.py test  [--home DIR]          totals only: the test half stays locked

Groups: "real word" = the misspelling is itself in the dictionary, so a one-word check accepts it;
"unknown answer" = flagged, but the right word is not in the dictionary; "spelling" = the rest,
which is what the algorithms can fix. "All, by use" counts a pair as often as it occurs.
"""
import argparse, os, re, subprocess, tempfile

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))

def suggest(words, home, top=5):
    """{word: suggestions}; None when the word is accepted."""
    words, jobs = sorted(set(words)), max(1, (os.cpu_count() or 4) - 2)
    out, files = {}, [tempfile.TemporaryFile('w+') for _ in range(jobs)]   # files, not pipes: a full pipe stalls the engine
    procs = [subprocess.Popen([ROOT + '/build/fonetik', '--home', home, '--top', str(top), *words[i::jobs]],
                              stdout=f, stderr=subprocess.DEVNULL) for i, f in enumerate(files) if words[i::jobs]]
    for p in procs: p.wait(timeout=900)
    for f in files:
        f.seek(0)
        text = f.read()
        for line in text.splitlines():
            word, sep, rest = line.partition(':')
            if sep: out[word] = None if '(correct)' in rest else re.findall(r' (\w+)\(', rest)
    missing = [w for w in words if w not in out]
    if missing: raise SystemExit(f'no answer from the engine for {len(missing)} words, e.g. {missing[0]}')
    return out

def main():
    a = argparse.ArgumentParser()
    a.add_argument('half', choices=['learn', 'test']); a.add_argument('--home', default=ROOT + '/data')
    a.add_argument('--every', type=int, default=1, help='use every Nth pair, for quick comparisons')
    a.add_argument('--misses', help='write the pairs not solved first (learning half only)')
    a = a.parse_args()
    if a.half == 'test' and a.misses: raise SystemExit('the test half is locked: totals only')
    rows = [l.rstrip('\n').split('\t') for l in open(f'{ROOT}/data/corpus/{a.half}_counts.tsv')][::a.every]
    known = {l.split(';')[0] for l in open(a.home + '/config/dict_en.txt')}
    got = suggest([r[0] for r in rows], a.home)
    groups = {k: [0, 0, 0] for k in ('all', 'all, by use', 'real word', 'unknown answer', 'spelling')}
    misses = []
    for miss, want, count in rows:
        c = got[miss]
        group = 'real word' if c is None else 'spelling' if want in known else 'unknown answer'
        rank = c.index(want) + 1 if c and want in c else 0
        for g, n in (('all', 1), ('all, by use', int(count)), (group, 1)):
            groups[g][0] += n; groups[g][1] += n * (rank == 1); groups[g][2] += n * (rank > 0)
        if rank != 1: misses.append((group, miss, want, count, str(rank), ' '.join(c or [])))
    for g, (n, one, five) in groups.items():
        print(f'{g:15} {n:6}  first {one / max(n, 1):6.1%}  top 5 {five / max(n, 1):6.1%}')
    if a.misses:
        with open(a.misses, 'w') as f: f.writelines('\t'.join(m) + '\n' for m in misses)

if __name__ == '__main__':
    main()
