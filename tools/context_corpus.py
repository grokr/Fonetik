#!/usr/bin/env python3
"""Lines of the GitHub Typo Corpus for the context check: real words used wrongly, with their neighbours.

usage: tools/context_corpus.py        after tools/github_typos.py --all
writes data/corpus/{learn,test}_context.tsv
    B <repo> <position> <right word> <words...>    the word at `position` is a real word used wrongly
    G <repo> - - <words...>                        a corrected line, for false alarms
The halves are those of github_typos.py: a mistake belongs to its pair's half, and a commit that fixes any
typo of the test half gives lines to the test side only. The test file is LOCKED: totals only.
Words are lower case, except a capitalized word inside a sentence, which is probably a name and is used only as
a neighbour. "." marks the start, the end and every break between sentences or phrases;
"*" stands for anything that is not a plain word (code, numbers, links).
"""
import gzip, hashlib, json, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import github_typos as G

def tokens(text):
    out = ['.']
    for raw in text.split():
        core = re.sub(r"^[\W_]+|[\W_]+$", '', raw).replace('\u2019', "'")
        if not core:
            if out[-1] != '.': out.append('.')
            continue
        if re.match(r'[("\[]', raw) and out[-1] != '.': out.append('.')
        plain = re.fullmatch(r"[A-Za-z]+('[A-Za-z]+)?", core) and (core[1:].islower() or len(core) == 1)
        out.append('*' if not plain else core.lower() if out[-1] == '.' or len(core) == 1 else core)
        if re.search(r'[.,;:!?)"\]]$', raw): out.append('.')
    if out[-1] != '.': out.append('.')
    return out

def main():
    known = {l.split(';')[0] for l in open(os.path.join(G.DATA, 'config', 'dict_en.txt'))}
    half = {tuple(l.split()): name for name in ('learn', 'test') for l in open(f'{G.DATA}/corpus/{name}_pairs.txt')}
    out, seen = {'learn': [], 'test': []}, set()
    for line in gzip.open(G.ARCHIVE):
        commit = json.loads(line)
        edits = [e for e in commit['edits'] if e['src']['lang'] == 'eng' and e.get('is_typo')]
        pairs = [G.word_pair(e['src']['text'], e['tgt']['text']) for e in edits]
        found = [p for p in pairs if p]
        test = any(half[p] == 'test' for p in found) or (not found and hashlib.sha256(commit['commit'].encode()).digest()[0] & 1)
        for e, p in zip(edits, pairs):
            right = tokens(e['tgt']['text'])
            if p and p[0] in known and p[1] in known:
                wrong = tokens(e['src']['text'])
                at = [i for i, (x, y) in enumerate(zip(wrong, right)) if x != y]
                key = (tuple(wrong), p)
                # a learning-half mistake from a commit that also has test-half pairs is left out
                if len(wrong) == len(right) and len(at) == 1 and wrong[at[0]].lower() == p[0] and key not in seen and test == (half[p] == 'test'):
                    seen.add(key)
                    out[half[p]].append(('B', commit['repo'], str(at[0]), p[1], ' '.join(wrong)))
            if tuple(right) not in seen and len(right) > 5:
                seen.add(tuple(right))
                out['test' if test else 'learn'].append(('G', commit['repo'], '-', '-', ' '.join(right)))
    for name, rows in out.items():
        with open(f'{G.DATA}/corpus/{name}_context.tsv', 'w') as f: f.writelines('\t'.join(r) + '\n' for r in rows)
        print(name, 'mistakes', sum(r[0] == 'B' for r in rows), 'corrected lines', sum(r[0] == 'G' for r in rows))

if __name__ == '__main__': main()
