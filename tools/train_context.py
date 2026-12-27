#!/usr/bin/env python3
"""Train the context check (ContextChecker.cpp): real words used wrongly, "form" for "from".

usage: tools/train_context.py --write      trains on the learning half (about a minute)
       tools/train_context.py --counts     writes only contextCounts_en.bin, for the model that is in the repository (20 seconds)
       tools/train_context.py --test       scores the installed model on the LOCKED half: totals only
       tools/train_context.py --compare    checks that the engine (build/fonetik) gives the same answers
needs  data/corpus/learn_context.tsv       tools/context_corpus.py (not for --counts)
       data/context/count_2w.txt           tools/get_data.py --all; norvig.com/ngrams: 286,000 frequent word pairs of the web
       data/context/eng_sentences.tsv.bz2  downloads.tatoeba.org/exports/per_language/eng/ (CC BY 2.0 FR)
writes tools/context_model_en.txt (copied to data/config/contextModel_en.txt)
       data/config/contextCounts_en.bin    word pairs and triples, 5 bytes each

For a word w and every frequent word c one slip away or on the STANDARD list, a logistic model compares how well w and c fit their two
neighbours on each side. Its other inputs: how often people make this slip and, with HABITS, how often they mix up these two
words (counted without the project being scored) and how often w is a mistake at all. Words that differ only by an ending
(exist/exists), and words on the STANDARD list, get weights of their own. Everyday sentences with such words swapped are
part of the training; other sentences, also left out of the counts, measure the result. The threshold is set on 30% of the projects, which the first training
does not see: FALSE_ALARMS per 1000 words. The final model uses all projects of the learning half.
"""
import array, bz2, collections, hashlib, math, multiprocessing as mp, os, random, struct, sys, zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import context_corpus as CC, train_ranker as R
ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
COUNTS, MODEL = ROOT + '/data/config/contextCounts_en.bin', ROOT + '/tools/context_model_en.txt'
FALSE_ALARMS, MIN_FREQUENCY, JOBS = 1.0, 4.0, 8
# The model is published, so it holds no word pairs and no word rates of the corpus, only weights: those inputs stay at their
# neutral values. True puts them in; use that for private experiments only.
HABITS = False
# words people are known to mix up
STANDARD = '''their/there then/than to/too form/from loose/lose affect/effect quite/quiet were/where of/off an/and your/you its/it
advice/advise accept/except chose/choose breath/breathe desert/dessert past/passed weather/whether principal/principle
complement/compliment who/how no/know no/not now/not knew/new hear/here threw/through though/through though/thought
thorough/through buy/by bay/by lead/led were/we was/has has/as as/is is/if if/it is/it in/is in/it on/in or/of on/of
one/on for/or the/they the/then the/them they/them this/his he/the be/by been/being bee/be live/leave price/prize fell/feel
fill/feel sit/set site/side brake/break week/weak wear/where whole/hole write/right plain/plane sale/sail see/sea sow/show
are/our our/out her/here his/is had/has have/has can/van costumer/customer man/many any/and at/a that/than that/what
what/want when/then which/witch will/with would/could trail/trial angel/angle bellow/below manger/manager casual/causal
united/untied sever/server to/do to/so like/link their/they there/they where/wear passed/past to/two too/two won/one
our/hour eat/it cite/site dairy/diary diner/dinner later/latter lay/lie moral/morale personal/personnel precede/proceed
stationary/stationery steal/steel tail/tale waist/waste wait/weight ware/wear forth/fourth formally/formerly allowed/aloud
born/borne coarse/course council/counsel hole/whole heal/heel knight/night knot/not meat/meet pair/pear pray/prey rain/reign
road/rode role/roll scene/seen some/sum son/sun than/thank thing/think'''

WEB_WORDS = 1.02e12
frequency, cost, table, confusable = {}, {}, {}, collections.defaultdict(list)
standard = {(a, b) for p in STANDARD.split() for x, y in [p.split('/')] for a, b in ((x, y), (y, x))}
pairs = collections.defaultdict(collections.Counter)      # (typed, meant) -> project -> mistakes
mistakes, uses = collections.defaultdict(collections.Counter), collections.Counter()
scale = []                                                # dictionary frequency (1-10) -> log10 of the word's share
model = None                                              # installed model: (weights, threshold, pairs, words)

def count(key): return 2 ** (table[h] / 8) if (h := zlib.crc32(key.encode())) in table else 0.0

def share(w): return 10 ** (scale[0] * frequency[w] + scale[1])     # of all words on the web

def load():
    for line in open(ROOT + '/data/config/dict_en.txt'):
        if line.strip(): w, f = line.split(';')[:2]; frequency[w] = float(f)
    counts = [int(line.split()[1]) for line in open(ROOT + '/tools/freq/count_1w.txt')]     # see build_data.py
    low, high = math.log10(min(counts)), math.log10(max(counts))
    scale[:] = [round((high - low) / 9, 6), round(low - (high - low) / 9 - math.log10(WEB_WORDS), 6)]
    for line in open(ROOT + '/tools/edit_costs_en.txt'):
        if line[0] != '#': k, a, b, c = line.split(); cost[k, a, b] = float(c)
    for w in frequency:
        if len(w) > 1 and frequency[w] >= MIN_FREQUENCY:
            for v in {w} | {w[:i] + w[i + 1:] for i in range(len(w))}: confusable[v].append(w)

def build_counts():
    counts, held = {}, []
    word = lambda w: w in frequency or w in ('a', 'i')
    web = collections.Counter()
    for line in open(ROOT + '/data/context/count_2w.txt'):
        a, b, n = line.lower().split()
        if word(a) and word(b): web['w', a, b] += int(n)
    two, three = collections.Counter(), collections.Counter()
    for i, line in enumerate(bz2.open(ROOT + '/data/context/eng_sentences.tsv.bz2', 'rt')):
        t = CC.tokens(line.rstrip('\n').split('\t')[2])
        if i % 50 == 0: held.append(t); continue          # kept aside to count false alarms
        t = [w.lower() for w in t]
        two.update(zip(t, t[1:])); three.update(zip(t, t[1:], t[2:]))
    kept = dict(web)
    kept.update({('t',) + k: n for k, n in two.items() if n > 2 and '*' not in k})
    kept.update({('t',) + k: n for k, n in three.items() if n > 7 and '*' not in k})
    for k, n in kept.items(): table[zlib.crc32(' '.join(k).encode())] = min(255, round(8 * math.log2(n)))
    return held

def write_counts():
    keys = sorted(table)
    with open(COUNTS, 'wb') as f:
        f.write(b'FCX1' + struct.pack('<I', len(keys)))
        f.write(array.array('I', keys).tobytes()); f.write(bytes(table[k] for k in keys))

def read_counts():
    raw = open(COUNTS, 'rb').read(); n, = struct.unpack('<I', raw[4:8])
    table.update(zip(array.array('I', raw[8:8 + 4 * n]), raw[8 + 4 * n:]))

_candidates = {}
def candidates(w):
    if w not in _candidates:
        near = {c for v in {w} | {w[:i] + w[i + 1:] for i in range(len(w))} for c in confusable.get(v, ())} - {w}
        near = [c for c in near if len(c) != len(w) or sum(x != y for x, y in zip(c, w)) == 1
                or (sum(x != y for x, y in zip(c, w)) == 2 and any(w[:i] + w[i + 1] + w[i] + w[i + 2:] == c for i in range(len(w) - 1)))]
        near += [c for a, c in standard if a == w and c in frequency and c not in near]   # their/there: two slips apart
        _candidates[w] = [(c, R.align(w, c, cost)[0]) for c in sorted(near)]
    return _candidates[w]

def ending(a, b):
    """exist/exists, formated/formats: the words differ only by an ending"""
    if len(a) > len(b): a, b = b, a
    if len(a) < len(b): return b.startswith(a) and b[len(a):] in ('s', 'd', 'n', 'r', 'y')
    return len(a) > 3 and a[:-1] == b[:-1] and a[-1] in 'sdnry' and b[-1] in 'sdnry'

def habits(w, c, project):
    if not HABITS: return 0, 0, math.log(.5 / 20)
    if model: return model[2].get((w, c), 0), model[2].get((c, w), 0), model[3].get(w, math.log(.5 / 20))
    without = lambda n: sum(n.values()) - n[project]
    return (without(pairs[w, c]) if (w, c) in pairs else 0, without(pairs[c, w]) if (c, w) in pairs else 0,
            math.log(((without(mistakes[w]) if w in mistakes else 0) + .5) / (uses[w] + 20)))

def inputs(l2, l1, w, r1, r2, c, slip, project):
    pc, pw = share(c), share(w)
    ratio = lambda a, b: math.log(a / b)
    f = [1.0, ratio(pc, pw), slip]
    for other, key in ((l1, 'w {1} {0}'), (r1, 'w {0} {1}')):                         # pairs on the web
        if other in '.*' or "'" in other: f += [0.0, 0.0]; continue
        a, b = count(key.format(c, other)), count(key.format(w, other))
        f += [ratio(a + 1e8 * pc + 2e4, b + 1e8 * pw + 2e4), math.log(1 + b / 1e5)]
    for other, key in ((l1, 't {1} {0}'), (r1, 't {0} {1}')):                         # pairs in sentences
        if other == '*': f += [0.0, 0.0]; continue
        a, b = count(key.format(c, other)), count(key.format(w, other))
        f += [ratio(a + .5 + 50 * pc, b + .5 + 50 * pw), math.log(1 + b)]
    middle = 0.0
    for x, y, key in ((l2, l1, 't {1} {2} {0}'), (l1, r1, 't {1} {0} {2}'), (r1, r2, 't {0} {1} {2}')):   # triples
        if x == '*' or y == '*': f.append(0.0); continue
        a, b = count(key.format(c, x, y)), count(key.format(w, x, y))
        f.append(ratio(a + .5, b + .5))
        if x is l1: middle = b
    there, back, rate = habits(w, c, project)
    f += [1.0 * (l1 in '.*'), 1.0 * (r1 in '.*'), 1.0 * len(w), math.log(1 + there), math.log(1 + back), rate,
          1.0 * ((w, c) in standard), frequency[w], math.log(1 + middle)]
    none = [0.0] * len(f)
    return f + (f if ending(w, c) else none) + (f if (w, c) in standard else none)

def rows(line, project='', only=None):
    at = lambda i: line[i].lower() if 0 <= i < len(line) else '.'
    for i, w in enumerate(line):
        if (only is None or i == only) and len(w) > 1 and w in frequency:             # a capital inside a sentence: a name
            for c, slip in candidates(w): yield i, c, inputs(at(i - 2), at(i - 1), w, at(i + 1), at(i + 2), c, slip, project)

# ---- logistic regression by Newton's method, shared between processes
def parallel(work, *shared):
    global _shared
    _shared = shared
    with mp.get_context('fork').Pool(JOBS) as pool: return pool.map(work, range(JOBS))

def _rows(job):
    out = []
    for project, line, only, right in _shared[0][job::JOBS]:
        out += [(array.array('d', f), 1.0 if c == right else 0.0) for _, c, f in rows(line, project, only)]
    return out

def _gradient(job):
    data, weights = _shared; d = len(weights)
    g, h = [0.0] * d, [[0.0] * d for _ in range(d)]
    for k in range(job, len(data), JOBS):
        x, y = data[k]; nonzero = [i for i in range(d) if x[i]]
        p = 1 / (1 + math.exp(-max(-30, min(30, sum(x[i] * weights[i] for i in nonzero)))))
        s = p * (1 - p)
        for n, i in enumerate(nonzero):
            g[i] += (p - y) * x[i]; sx, hi = s * x[i], h[i]
            for j in nonzero[n:]: hi[j] += sx * x[j]
    return g, h

def fit(data):
    d = len(data[0][0]); weights = [0.0] * d
    for _ in range(8):
        parts = parallel(_gradient, data, weights)
        a = [[sum(p[1][min(i, j)][max(i, j)] for p in parts) + (i == j) for j in range(d)]
             + [sum(p[0][i] for p in parts) + weights[i]] for i in range(d)]
        for i in range(d):
            pivot = max(range(i, d), key=lambda r: abs(a[r][i])); a[i], a[pivot] = a[pivot], a[i]
            for r in range(d):
                if r != i and a[r][i]:
                    q = a[r][i] / a[i][i]; a[r] = [u - q * v for u, v in zip(a[r], a[i])]
        weights = [w - a[i][d] / a[i][i] for i, w in enumerate(weights)]
    return weights

def _best(job):
    out = []
    for project, line, only, right in _shared[0][job::JOBS]:
        best = {}
        for i, c, f in rows(line, project, only):
            z = sum(a * b for a, b in zip(f, _shared[1]) if a)
            if i not in best or z > best[i][0]: best[i] = (z, c)
        out.append((right, list(best.values()), sum(w not in '.*' for w in line)))
    return out

def score(items, weights): return [x for part in parallel(_best, items, weights) for x in part]
def alarms(scored): return sorted((z for _, best, _ in scored for z, _ in best), reverse=True), sum(n for *_, n in scored)

def report(bad, good, everyday, threshold):
    print(f'threshold {threshold:.2f}: {len(bad)} mistakes, right word offered {sum(any(z > threshold and c == r for z, c in b) for r, b, _ in bad) / len(bad):.1%}'
          f', marked {sum(any(z > threshold for z, _ in b) for _, b, _ in bad) / len(bad):.1%}')
    for name, scored in (('corrected corpus lines', good), ('everyday sentences', everyday)):
        if scored: z, n = alarms(scored); print(f'  marked in {name}: {1000 * sum(x > threshold for x in z) / n:.2f} per 1000 words ({n} words)')

def mix_ups(everyday):
    """everyday sentences with one word replaced by the word people mix it up with"""
    out, choose = [], random.Random(2)
    for _, line, _, _ in everyday:
        places = [(i, b) for i, w in enumerate(line) for a, b in sorted(standard) if a == w and b in frequency]
        if places:
            i, wrong = choose.choice(places)
            out.append(('', line[:i] + [wrong] + line[i + 1:], i, line[i]))
    return out

def read(half):
    bad, good = [], []
    for line in open(f'{ROOT}/data/corpus/{half}_context.tsv'):
        kind, project, at, right, text = line.rstrip('\n').split('\t')
        if kind == 'B': bad.append((project, text.split(), int(at), right))
        else: good.append((project, text.split(), None, None))
    return bad, good

def learn_habits(bad, good):
    for counter in (pairs, mistakes, uses): counter.clear()
    for project, line, at, right in bad:
        w = line[at].lower(); pairs[w, right][project] += 1; mistakes[w][project] += 1
    for _, line, _, _ in good: uses.update(w.lower() for w in line)

def model_text(weights, threshold):
    out = ['# Made by tools/train_context.py from the learning half of the GitHub Typo Corpus. See ContextChecker.h\n',
           f'threshold {threshold:.3f}\nscale {scale[0]} {scale[1]}\nweights {" ".join(f"{w:.5f}" for w in weights)}\n']
    out += [f'standard {a} {b}\n' for a, b in sorted(standard)]
    if not HABITS: return ''.join(out)
    out += [f'pair {a} {b} {sum(n.values())}\n' for (a, b), n in sorted(pairs.items())]
    return ''.join(out + [f'word {w} {math.log((sum(mistakes[w].values()) + .5) / (uses[w] + 20)):.3f}\n' for w in sorted(set(uses) | set(mistakes))
                          if w in frequency and (w in mistakes or uses[w] >= 5)])

def train():
    load(); held = [('', t, None, None) for t in build_counts()]
    print(len(table), 'pairs and triples kept', flush=True)
    bad, good = read('learn'); random.Random(1).shuffle(good)
    aside = lambda item: hashlib.sha256(item[0].encode()).digest()[1] % 10 < 3
    first_bad, first_good = [x for x in bad if not aside(x)], [x for x in good if not aside(x)]
    learn_habits(first_bad, first_good)
    spare = held[12000:24000]; extra = mix_ups(spare[:6000]) + spare[6000:]      # not used to measure
    weights = fit([r for part in parallel(_rows, first_bad + first_good[:4000] + extra) for r in part])
    check = score([x for x in good if aside(x)][:12000], weights); z, n = alarms(check)
    threshold = z[int(FALSE_ALARMS * n / 1000)]
    report(score([x for x in bad if aside(x)], weights), check, score(held[:12000], weights), threshold)
    swapped = score(mix_ups(held[:12000]), weights)
    print(f'  common mix-ups put into everyday sentences: {sum(any(z > threshold and c == r for z, c in b) for r, b, _ in swapped) / len(swapped):.1%} of {len(swapped)} corrected')
    learn_habits(bad, good)
    weights = fit([r for part in parallel(_rows, bad + good[:5700] + extra) for r in part])    # the same share of correct lines
    if '--write' not in sys.argv: return
    write_counts()
    with open(MODEL, 'w') as f: f.write(model_text(weights, threshold))
    open(ROOT + '/data/config/contextModel_en.txt', 'w').write(open(MODEL).read())

def read_model():
    global model
    lines = [l.split() for l in open(ROOT + '/data/config/contextModel_en.txt') if l[0] != '#']
    first = {l[0]: l[1:] for l in lines[:3]}
    model = ([float(x) for x in first['weights']], float(first['threshold'][0]),
             {(l[1], l[2]): int(l[3]) for l in lines if l[0] == 'pair'}, {l[1]: float(l[2]) for l in lines if l[0] == 'word'})

def compare(lines=6000):
    """the engine and this script on the same lines of the learning half"""
    import json, subprocess, tempfile
    load(); read_counts(); read_model(); bad, good = read('learn')
    items = [('', line, None, None) for _, line, _, _ in bad[:lines // 2] + good[:lines // 2]]
    with tempfile.NamedTemporaryFile('w', suffix='.txt') as f:
        f.writelines(' '.join(x[1]) + '\n' for x in items); f.flush()
        out = subprocess.run([ROOT + '/build/fonetik', '--home', ROOT + '/data', '--context-file', f.name], capture_output=True, text=True, check=True).stdout
    engine = [json.loads(l)['issues'] for l in out.splitlines()]; assert len(engine) == len(items)
    different = found = 0
    for (_, line, _, _), issues in zip(items, engine):
        best = {}
        for i, c, f in rows(line):
            z = sum(a * b for a, b in zip(f, model[0]))
            if z > model[1] - .01 and (i not in best or z > best[i][1]): best[i] = (c, z)
        mine = {i: v for i, v in best.items() if v[1] > model[1]}
        theirs = {x['i']: (x['suggestions'][0]['w'], x['suggestions'][0]['s']) for x in issues}
        found += len(theirs)
        same = mine.keys() == theirs.keys() and all(abs(mine[i][1] - theirs[i][1]) < .001 for i in mine)
        if not same: different += 1; print('DIFFERENT', ' '.join(line)[:120], mine, theirs)
    print(f'{len(items)} lines, {found} words marked, {different} lines different')
    sys.exit(different > 0)

if __name__ == '__main__':
    if '--compare' in sys.argv: compare()
    if '--counts' in sys.argv: load(); build_counts(); write_counts()
    elif '--test' in sys.argv:
        load(); read_counts(); read_model(); bad, good = read('test')
        report(score(bad, model[0]), score(good, model[0]), [], model[1])
    else: train()
