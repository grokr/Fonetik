#!/usr/bin/env python3
"""Download the outside data that is not in this repository, because its owners state no license for passing it on.

usage: tools/get_data.py          what building the dictionary needs, and Norvig's two test sets (5 MB)
       tools/get_data.py --all    also what tools/train_context.py needs (another 25 MB or so)
writes tools/freq/count_1w.txt                                  norvig.com/ngrams: how often the web uses 333,000 words
       tools/norvig/ and tools/norvig/norvig{1,2}_pairs.txt     norvig.com: real misspellings; copied to data/tests by build_data.py
       data/context/count_2w.txt, eng_sentences.tsv.bz2         norvig.com/ngrams; tatoeba.org (CC BY 2.0 FR)
Files that are already there are kept.
"""
import os, sys, urllib.request
ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
FILES = {'tools/freq/count_1w.txt': 'https://norvig.com/ngrams/count_1w.txt',
         'tools/norvig/spell-testset1.txt': 'https://norvig.com/spell-testset1.txt',
         'tools/norvig/spell-testset2.txt': 'https://norvig.com/spell-testset2.txt'}
MORE = {'data/context/count_2w.txt': 'https://norvig.com/ngrams/count_2w.txt',
        'data/context/eng_sentences.tsv.bz2': 'https://downloads.tatoeba.org/exports/per_language/eng/eng_sentences.tsv.bz2'}

def fetch(path, url):
    path = os.path.join(ROOT, path)
    if os.path.exists(path): return
    print('downloading', url); os.makedirs(os.path.dirname(path), exist_ok=True)
    request = urllib.request.Request(url, headers={'User-Agent': 'Mozilla/5.0'})
    with urllib.request.urlopen(request) as answer, open(path + '.part', 'wb') as f:
        while block := answer.read(1 << 20): f.write(block)
    os.replace(path + '.part', path)

def test_sets():
    """one "typed meant" per line, without the misspellings that are also in train_pairs.txt"""
    known = {pair.split(',')[0] for line in open(ROOT + '/tools/data_template/tests/train_pairs.txt') for pair in line.split()}
    for n in (1, 2):
        with open(f'{ROOT}/tools/norvig/norvig{n}_pairs.txt', 'w') as f:
            for line in open(f'{ROOT}/tools/norvig/spell-testset{n}.txt'):
                right, typos = line.split(':')
                f.writelines(f'{typo} {right.strip()}\n' for typo in typos.split() if typo not in known)

if __name__ == '__main__':
    for path, url in {**FILES, **(MORE if '--all' in sys.argv else {})}.items(): fetch(path, url)
    test_sets()
