#!/usr/bin/env python3
"""Learn which groups of letters people write for which others, and the final ranking (train_slips.cpp, SlipPatterns.h).

usage: tools/train_slips.py [key=value...]            shows before/after on words the ranking has not seen; writes nothing
       tools/train_slips.py --write [key=value...]    also writes tools/slip_patterns_en.txt (copied to data/config) and
                                                      [NoisyChannelConstants] in both parameters.ini
Reads the learning halves only. Needs `make`, data/ and the lists of spelling_lists.py and github_typos.py --all. About 2 minutes.
"""
import os, re, shutil, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
LISTS = ('corpus/lists_learn.tsv', 'corpus/learn_pairs.txt', 'tests/norvig1_pairs.txt', 'tests/dev_pairs.txt')
CANDIDATES, PATTERNS = ROOT + '/build/slip_candidates.txt', ROOT + '/tools/slip_patterns_en.txt'

def main():
    settings, write = [a for a in sys.argv[1:] if '=' in a], '--write' in sys.argv
    import train_ranker
    subprocess.run(['make', '-C', ROOT, 'build/train_slips'], check=True)
    typos = {re.split(r'[\s,]+', line)[0] for name in LISTS for line in open(f'{ROOT}/data/{name}')}
    found = train_ranker.suggestions(sorted(typos))          # of the 2009 pipeline alone
    with open(CANDIDATES, 'w') as f: f.writelines(f'{typo} ' + ' '.join(f'{w} {score}' for w, score in best) + '\n' for typo, best in found.items())
    out = subprocess.run([ROOT + '/build/train_slips', CANDIDATES, PATTERNS if write else '-'] + settings, cwd=ROOT, check=True, capture_output=True, text=True).stdout
    print(out)
    if not write: return
    shutil.copy(PATTERNS, ROOT + '/data/config/slipPatterns_en.txt')
    weights = '\n'.join(re.findall(r'^[A-Z]\w+ = \S+$', out, re.M))
    for path in (ROOT + '/data/ini/parameters.ini', ROOT + '/tools/data_template/ini/parameters.ini'):
        text = open(path).read()
        prior = re.search(r'^PersonalPrior = .*$', text, re.M)[0]
        text = re.sub(r'\[NoisyChannelConstants\][^\[]*', f'[NoisyChannelConstants]\nEnabled = 1\n{weights}\n{prior}\n\n', text)
        open(path, 'w').write(text)

if __name__ == '__main__': main()
