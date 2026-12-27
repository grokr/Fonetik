#!/usr/bin/env python3
"""Download the first English typos of the GitHub Typo Corpus as a Fonetik test set.

The corpus (github.com/mhagiwara/github-typo-corpus) records whole edited lines, and many of them
are code or formatting edits. This keeps an edit when the corpus labels it an English typo and
exactly one plain word changed, by a few letters. Fonetik is not consulted, so words it accepts
or cannot know stay in the set. Repeated pairs are kept once.

The authors' download bucket no longer exists, so the file comes from the Internet Archive. It is
read as a stream and the download stops as soon as enough typos are found.

usage: tools/github_typos.py [COUNT]        (default 50)
writes data/corpus/github<COUNT>_pairs.txt   "misspelled expected", one pair per line
       data/output/github<COUNT>_source.tsv  pair, repository, commit and both lines
test:  python3 tools/tune.py eval data/corpus/github50_pairs.txt -v

usage: tools/github_typos.py --all
Reads the whole corpus (44 MB, kept in data/corpus/) and splits its different pairs into two halves
by a hash of the pair, so the split never changes and no pair is in both:
       data/corpus/learn_pairs.txt   for tuning, new words and studying misses
       data/corpus/test_pairs.txt    LOCKED: only for total scores; never tune on it or read its misses
The first pairs of the corpus (github50) were studied before the split, so they are always in the
learning half. *_counts.tsv also has how many times each pair occurs.
       data/corpus/{learn,test}_words.tsv   words of the corrected lines: word, uses, repositories,
                                            uses with a capital. For false alarms and vocabulary.
A commit that fixes a typo of the test half gives its lines to the test side only.
"""
import collections, gzip, hashlib, json, os, re, shutil, sys, urllib.request, zlib

URL = ('https://web.archive.org/web/20260217103607id_/https://github-typo-corpus.s3.amazonaws.com'
       '/data/github-typo-corpus.v1.0.0.jsonl.gz')
DATA = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'data'))
MAX_EDITS = 3
SHA1 = '40e2ccf135110cf0053e29657273486c65a585f6'   # the same in all archived copies, 2020-2026
ARCHIVE = os.path.join(DATA, 'corpus', 'github-typo-corpus.v1.0.0.jsonl.gz')

def commits():
    """Yield commit objects, downloading only as much as the caller reads."""
    request = urllib.request.Request(URL, headers={'User-Agent': 'typo-sample/1.0'})
    unzip, rest = zlib.decompressobj(31), b''
    with urllib.request.urlopen(request, timeout=90) as response:
        while block := response.read(16384):
            *lines, rest = (rest + unzip.decompress(block)).split(b'\n')
            yield from map(json.loads, lines)
    if rest.strip(): yield json.loads(rest)

def distance(a, b):
    """Edit distance where swapping two neighbouring letters counts as one edit."""
    before, prev = None, list(range(len(b) + 1))
    for i, x in enumerate(a, 1):
        row = [i]
        for j, y in enumerate(b, 1):
            d = min(prev[j] + 1, row[-1] + 1, prev[j - 1] + (x != y))
            if i > 1 and j > 1 and x == b[j - 2] and a[i - 2] == y: d = min(d, before[j - 2] + 1)
            row.append(d)
        before, prev = prev, row
    return prev[-1]

def word_pair(before, after):
    """(misspelled, expected) if exactly one plain word changed, else None."""
    a, b = before.split(), after.split()
    changed = [(x, y) for x, y in zip(a, b) if x != y]
    if len(a) != len(b) or len(changed) != 1: return None
    x, y = (re.sub(r'^[\W_]+|[\W_]+$', '', w) for w in changed[0])
    if not all(re.fullmatch(r'[A-Z]?[a-z]+|[A-Z]+', w) for w in (x, y)): return None   # skips camelCase, a.b, x_y
    x, y = x.lower(), y.lower()
    return (x, y) if x != y and distance(x, y) <= min(MAX_EDITS, len(y) // 2) else None

def write_words(texts, locked):
    words = {'learn': {}, 'test': {}}
    for repo, commit, fixed, lines in texts:
        test = any(p in locked for p in fixed) or (not fixed and hashlib.sha256(commit.encode()).digest()[0] & 1)
        side = words['test' if test else 'learn']
        for token in ' '.join(lines).split():
            token = re.sub(r'^[\W_]+|[\W_]+$', '', token)
            if re.fullmatch(r'[A-Z]?[a-z]+', token):
                w = side.setdefault(token.lower(), [0, set(), 0])
                w[0] += 1; w[1].add(repo); w[2] += token[0].isupper()
    for name, side in words.items():
        with open(os.path.join(DATA, 'corpus', name + '_words.tsv'), 'w') as f:
            f.writelines(f'{w}\t{n}\t{len(repos)}\t{caps}\n' for w, (n, repos, caps) in sorted(side.items()))

def split_all():
    os.makedirs(os.path.dirname(ARCHIVE), exist_ok=True)
    if not os.path.exists(ARCHIVE):
        request = urllib.request.Request(URL, headers={'User-Agent': 'typo-sample/1.0'})
        with urllib.request.urlopen(request, timeout=90) as response, open(ARCHIVE + '.part', 'wb') as f:
            shutil.copyfileobj(response, f)
        os.replace(ARCHIVE + '.part', ARCHIVE)
    if hashlib.sha1(open(ARCHIVE, 'rb').read()).hexdigest() != SHA1:
        sys.exit(f'{ARCHIVE} is damaged or not the original: delete it and run this again')
    pairs, seen, texts = collections.Counter(), 0, []
    for line in gzip.open(ARCHIVE):
        commit, fixed, lines = json.loads(line), [], set()
        for edit in commit['edits']:
            if edit['src']['lang'] != 'eng' or not edit.get('is_typo'): continue
            seen += 1
            lines.add(edit['tgt']['text'])
            pair = word_pair(edit['src']['text'], edit['tgt']['text'])
            if pair: pairs[pair] += 1; fixed.append(pair)
        texts.append((commit['repo'], commit['commit'], fixed, lines))
    studied = set(list(pairs)[:50])
    halves = {'learn': [], 'test': []}
    for pair in sorted(pairs):
        odd = hashlib.sha256(' '.join(pair).encode()).digest()[0] & 1
        halves['test' if odd and pair not in studied else 'learn'].append(pair)
    write_words(texts, set(halves['test']))
    print(f'{seen} English typo entries, {sum(pairs.values())} one-word typos, {len(pairs)} different pairs')
    for name, half in halves.items():
        base = os.path.join(DATA, 'corpus', name)
        with open(base + '_pairs.txt', 'w') as f: f.writelines(f'{x} {y}\n' for x, y in half)
        with open(base + '_counts.tsv', 'w') as f: f.writelines(f'{x}\t{y}\t{pairs[x, y]}\n' for x, y in half)
        print(f'{name}: {len(half)} pairs ({sum(pairs[p] for p in half)} typos) -> {base}_pairs.txt')

def main():
    if '--all' in sys.argv: return split_all()
    count = int(sys.argv[1]) if len(sys.argv) > 1 else 50
    found, seen = {}, 0
    for commit in commits():
        for edit in commit['edits']:
            if len(found) == count: break
            if edit['src']['lang'] != 'eng' or not edit.get('is_typo'): continue
            seen += 1
            pair = word_pair(edit['src']['text'], edit['tgt']['text'])
            if pair and pair not in found:
                found[pair] = [commit['repo'], commit['commit']] + [' '.join(edit[k]['text'].split()) for k in ('src', 'tgt')]
        if len(found) == count: break
    pairs_file = os.path.join(DATA, 'corpus', f'github{count}_pairs.txt')
    with open(pairs_file, 'w') as f:
        f.writelines(f'{x} {y}\n' for x, y in found)
    # not in tests/: the Chrome extension packages that folder
    with open(os.path.join(DATA, 'output', f'github{count}_source.tsv'), 'w') as f:
        f.writelines('\t'.join([*pair, *source]) + '\n' for pair, source in found.items())
    print(f'{len(found)} one-word typos from the first {seen} English typo entries -> {pairs_file}')

if __name__ == '__main__':
    main()
