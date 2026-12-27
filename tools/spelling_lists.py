#!/usr/bin/env python3
"""Roger Mitton's lists of misspellings (Birkbeck, Holbrook, Aspell, Wikipedia; the user put them in data/corpus/new_corpus/).

usage: tools/spelling_lists.py split                         makes data/corpus/lists_learn.tsv and lists_test.tsv
       tools/spelling_lists.py learn [--home DIR] [--every N] [--misses FILE]
       tools/spelling_lists.py test  [--home DIR]            totals only: this half is LOCKED

The split is random by right word, so all misspellings of a word are on one side; words with the same first six letters
(accommodate, accommodation) stay together. Pairs that another locked test has (GitHub test half, Norvig's set 2, the old
test set) are left out of the learning half; pairs Fonetik has already learned from are left out of the test half.
Only single words: "alot" -> "a lot" is left out. Rows: typo, right word, lists it is in, separated by tabs.
"""
import argparse, os, random, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from eval_corpus import ROOT, suggest
CORPUS = ROOT + '/data/corpus/'
FILES = {'aspell': 'aspell.dat.txt', 'holbrook': 'holbrook-missp.dat.txt', 'birkbeck': 'missp.dat.txt', 'wikipedia': 'wikipedia.dat.txt'}
LOCKED = ['corpus/test_pairs.txt', 'tests/norvig2_pairs.txt', 'tests/test_pairs.txt']
LEARNED = ['corpus/learn_pairs.txt', 'tests/norvig1_pairs.txt', 'tests/dev_pairs.txt', 'tests/train_pairs.txt', 'config/autofixAlways_en.txt']

def pairs(path):
    return {tuple(re.split(r'[\s,]+', l.strip())[:2]) for l in open(f'{ROOT}/data/{path}') if l.strip() and l[0] != '#'}

def split():
    found = {}
    for name, file in FILES.items():
        for line in open(CORPUS + 'new_corpus/' + file):
            line = line.strip()
            if line.startswith('$'): right = line[1:].lower()
            elif line:
                typo = line.split()[0].lower()
                if re.fullmatch('[a-z]+ [a-z]+', f'{typo} {right}') and typo != right: found.setdefault((typo, right), []).append(name)
    families = sorted({right[:6] for _, right in found})
    random.Random(20261227).shuffle(families)
    learning = set(families[::2])
    locked, learned = (set().union(*map(pairs, paths)) for paths in (LOCKED, LEARNED))
    halves = {'learn': [], 'test': []}
    out = [0, 0]
    for pair in sorted(found):
        learn = pair[1][:6] in learning
        if pair in (locked if learn else learned): out[not learn] += 1
        else: halves['learn' if learn else 'test'].append((*pair, ','.join(found[pair])))
    for half, rows in halves.items():
        path = f'{CORPUS}lists_{half}.tsv'
        if os.path.exists(path): sys.exit(f'{path} exists: the halves are made once')
        with open(path, 'w') as f: f.writelines('\t'.join(r) + '\n' for r in rows)
        print(half, len(rows), 'pairs,', len({r[1] for r in rows}), 'right words')
    print(f'left out: {out[0]} of the learning half (in another locked test), {out[1]} of the test half (already learned)')

def main():
    a = argparse.ArgumentParser()
    a.add_argument('what', choices=['split', 'learn', 'test']); a.add_argument('--home', default=ROOT + '/data')
    a.add_argument('--every', type=int, default=1); a.add_argument('--misses', help='learning half only')
    a = a.parse_args()
    if a.what == 'split': return split()
    if a.what == 'test' and a.misses: sys.exit('the test half is locked: totals only')
    rows = [l.rstrip('\n').split('\t') for l in open(f'{CORPUS}lists_{a.what}.tsv')][::a.every]
    known = {l.split(';')[0] for l in open(a.home + '/config/dict_en.txt')}
    got = suggest([r[0] for r in rows], a.home, 8)
    names = ['all', 'real word', 'unknown answer', 'spelling'] + ['spelling: ' + f for f in FILES]
    groups, misses = {k: [0, 0, 0] for k in names}, []
    for typo, right, lists in rows:
        c = got[typo]
        group = 'real word' if c is None else 'spelling' if right in known else 'unknown answer'
        rank = c.index(right) + 1 if c and right in c else 0
        for g in ['all', group] + (['spelling: ' + f for f in lists.split(',')] if group == 'spelling' else []):
            groups[g][0] += 1; groups[g][1] += rank == 1; groups[g][2] += 0 < rank < 6
        if rank != 1: misses.append((group, typo, right, lists, str(rank), ' '.join(c or [])))
    for g, (n, one, five) in groups.items(): print(f'{g:20} {n:6}  first {one / max(n, 1):6.1%}  top 5 {five / max(n, 1):6.1%}')
    if a.misses:
        with open(a.misses, 'w') as f: f.writelines('\t'.join(m) + '\n' for m in misses)

if __name__ == '__main__': main()
