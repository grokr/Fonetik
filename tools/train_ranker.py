#!/usr/bin/env python3
"""Train the final ranking (NoisyChannel.h) on the learning half of the GitHub Typo Corpus.

1. counts which single-letter slips people make -> tools/edit_costs_en.txt
2. finds the weights of [NoisyChannelConstants]: prints them, and with --write puts them into
   tools/data_template/ini/parameters.ini and data/ini/parameters.ini
The pairs are split in four: costs are counted on three parts and the weights fitted on the fourth,
so the weights don't trust costs that have already seen the answer. The result is checked by
swapping parts. The final costs use all pairs. The locked test half is never read.

usage: tools/train_ranker.py [--home DIR] [--write]        (needs build/fonetik and data/corpus/)
"""
import collections, hashlib, math, os, random, re, subprocess, sys, tempfile

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
HOME = sys.argv[sys.argv.index('--home') + 1] if '--home' in sys.argv else ROOT + '/data'
LETTERS = 'abcdefghijklmnopqrstuvwxyz'
OPS = [(k, a, b) for k in 'sidt' for a in '^' + LETTERS for b in LETTERS if a != '^' or k in 'id']
NAMES = ['EditWeight', 'FreqWeight', 'ScoreWeight', 'FirstLetter', 'LastLetter', 'LengthDifference']
SMOOTHING = 20

def align(typo, word, cost):
    """(cost, slips) of the cheapest way to turn `word` into `typo`. Same rules as NoisyChannel::editCost."""
    n, m = len(word), len(typo)
    d = [[None] * (m + 1) for _ in range(n + 1)]
    d[0][0] = (0, None, None)
    for i in range(n + 1):
        for j in range(m + 1):
            if not (i or j): continue
            ways = []
            if i and j: ways.append((i - 1, j - 1, None if word[i-1] == typo[j-1] else ('s', word[i-1], typo[j-1])))
            if i > 1 and j > 1 and word[i-1] == typo[j-2] != word[i-2] == typo[j-1]: ways.append((i - 2, j - 2, ('t', word[i-2], word[i-1])))
            if i: ways.append((i - 1, j, ('d', word[i-2] if i > 1 else '^', word[i-1])))
            if j: ways.append((i, j - 1, ('i', word[i-1] if i else '^', typo[j-1])))
            d[i][j] = min(((d[a][b][0] + (cost[op] if op else 0), (a, b), op) for a, b, op in ways), key=lambda w: w[0])
    slips, i, j = [], n, m
    while i or j:
        _, (i, j), op = d[i][j]
        if op: slips.append(op)
    return d[n][m][0], slips

KEYS = {c: (r, i) for r, row in enumerate(('qwertyuiop', 'asdfghjkl', 'zxcvbnm')) for i, c in enumerate(row)}
def group(op):
    """Slips with few examples borrow the rate of their group."""
    kind, a, b = op
    if kind == 't': return 't'
    if a == b: return kind + ' double'
    if a == '^': return kind + ' first'
    if kind != 'd' and all(abs(x - y) <= 1 for x, y in zip(KEYS[a], KEYS[b])): return kind + ' keyboard'
    return kind + ' vowels' if kind == 's' and a in 'aeiou' and b in 'aeiou' else kind

def count_costs(pairs):
    single, double = collections.Counter(), collections.Counter()
    for _, word in pairs:
        single.update('^' + word); double.update(a + b for a, b in zip('^' + word, word))
    chances = lambda op: single[op[1]] if op[0] in 'si' else double[op[1] + op[2]]
    group_chances = collections.Counter()
    for op in OPS: group_chances[group(op)] += chances(op)
    cost = dict.fromkeys(OPS, 1)
    for _ in range(3):                       # align with the costs so far, count again
        n = collections.Counter(op for typo, word in pairs for op in align(typo, word, cost)[1])
        groups = collections.Counter()
        for op in n: groups[group(op)] += n[op]
        cost = {op: -math.log((n[op] + SMOOTHING * (groups[group(op)] + .5) / (group_chances[group(op)] + 1)) / (chances(op) + SMOOTHING)) for op in OPS}
    return cost

def suggestions(words):
    """The pipeline's own order (ranking switched off): {word: [(candidate, score)]}, without accepted words."""
    with tempfile.TemporaryDirectory() as home:
        for sub in ('config', 'ini', 'tests', 'users'): subprocess.run(['cp', '-R', f'{HOME}/{sub}', home], check=True)
        os.mkdir(home + '/output')
        for file in ('editCosts_en.txt', 'slipPatterns_en.txt'):
            if os.path.exists(f'{home}/config/{file}'): os.remove(f'{home}/config/{file}')
        jobs = max(1, (os.cpu_count() or 4) - 2)
        files = [tempfile.TemporaryFile('w+') for _ in range(jobs)]
        procs = [subprocess.Popen([ROOT + '/build/fonetik', '--home', home, '--top', '60', *words[i::jobs]], stdout=f, stderr=subprocess.DEVNULL) for i, f in enumerate(files)]
        if any([p.wait() for p in procs]): sys.exit('the engine failed')
        out = {}
        for f in files:
            f.seek(0)
            for line in f:
                word, _, rest = line.partition(':')
                if '(correct)' not in rest: out[word] = [(w, float(s)) for w, s in re.findall(r' (\w+)\(([\d.]+)\)', rest)]
        return out

def features(typo, word, score, cost, freq):
    return (-align(typo, word, cost)[0], min(10, freq.get(word, 0)), score / 100, word[0] == typo[0], word[-1] == typo[-1], len(word) - len(typo))

def fit(queries, rounds=12, rate=.05):
    """Weights that make the right candidate most likely (softmax, AdaGrad)."""
    rng, w, seen = random.Random(0), [1, .5, 1, 0, 0, 0], [1e-6] * 6
    queries = [q for q in queries if any(right for _, right in q)]
    for _ in range(rounds):
        rng.shuffle(queries)
        for q in queries:
            s = [sum(a * b for a, b in zip(w, x)) for x, _ in q]
            e = [math.exp(v - max(s)) for v in s]; total = sum(e)
            for i in range(6):
                g = sum((right - p / total) * x[i] for (x, right), p in zip(q, e))
                seen[i] += g * g; w[i] += rate * g / math.sqrt(seen[i])
    return w

def accuracy(queries, w):
    one = five = 0
    for q in queries:
        best = [right for _, right in sorted(q, key=lambda x: -sum(a * b for a, b in zip(w, x[0])))[:5]]
        one += any(best[:1]); five += any(best)
    return f'first {one / len(queries):.1%}  top 5 {five / len(queries):.1%}'

def main():
    pairs = [tuple(l.split()) for l in open(ROOT + '/data/corpus/learn_pairs.txt')]
    freq = {w: float(f) for w, f in (l.strip().split(';') for l in open(HOME + '/config/dict_en.txt') if l.strip())}
    got = suggestions(sorted({p[0] for p in pairs}))
    part = lambda p: hashlib.md5(' '.join(p).encode()).digest()[0] % 4
    usable = [p for p in pairs if got.get(p[0]) and p[1] in freq]
    def queries(k, cost): return [[(features(t, c, s, cost, freq), c == w) for c, s in got[t]] for t, w in usable if part((t, w)) == k]
    fitted = []
    for k in (0, 1):
        cost = count_costs([p for p in pairs if part(p) not in (k, k + 2)])
        w = fit(queries(k, cost)); fitted.append(w)
        check = queries(k + 2, cost)
        print(f'checked on unseen pairs: pipeline {accuracy(check, [0, 0, 1, 0, 0, 0])}   ranked {accuracy(check, w)}')
    w = {n: f'{sum(x) / 2:.2f}' for n, x in zip(NAMES, zip(*fitted))}
    print(' '.join(f'{k} = {v}' for k, v in w.items()))
    cost = count_costs(pairs)
    with open(ROOT + '/tools/edit_costs_en.txt', 'w') as f:
        f.write('# Cost of single-letter slips for the final ranking (NoisyChannel.h), made by tools/train_ranker.py.\n'
                '# kind, letter before (d: left out, i: added) or intended letter (s: changed, t: swapped), letter, cost\n')
        f.writelines(f'{k} {a} {b} {cost[k, a, b]:.3f}\n' for k, a, b in OPS)
    if '--write' in sys.argv:
        for path in (ROOT + '/tools/data_template/ini/parameters.ini', ROOT + '/data/ini/parameters.ini'):
            text = re.sub(r'\n*\[NoisyChannelConstants\][^\[]*', '\n', open(path).read()).rstrip('\n')
            open(path, 'w').write(text + '\n\n[NoisyChannelConstants]\nEnabled = 1\n' + ''.join(f'{k} = {v}\n' for k, v in w.items()) + 'PersonalPrior = 30\n')

if __name__ == '__main__':
    main()
