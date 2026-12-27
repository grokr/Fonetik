#!/usr/bin/env python3
"""Sentences for the extension's local model test (test/local-model.html): Fonetik against Chrome's built-in model.

usage: tools/model_test_sentences.py [EXTENSION_DIR]      default ../fonetik-for-chrome; about a minute
writes EXTENSION_DIR/test/model-sentences.json, which git ignores: it has text of the GitHub Typo Corpus
Four groups of 100, each sentence with one real word used wrongly or none: everyday sentences (Tatoeba), with common
mix-ups put in or as they are, and lines of the corpus's LEARNING half. The locked half is never used.
The corpus lines come from the 30% of projects that train_context.py sets aside, and the file has a context model
trained without them, so that Fonetik does not know the answers beforehand.
Two more groups if they are there: the LOCKED Wikipedia test (tools/eval_wikipedia.py), all its real words used wrongly, as
typed and corrected. They are marked "locked", and the page shows only totals for them.
"""
import bz2, collections, gzip, hashlib, json, os, random, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import context_corpus as CC, eval_wikipedia as W, github_typos as G, train_context as T
EACH = 100

def core(raw): return re.sub(r"^[\W_]+|[\W_]+$", '', raw).replace('\u2019', "'")
def fits(text): return 5 <= len(text.split()) <= 40 and len(text) < 300 and '\n' not in text
def aside(project): return hashlib.sha256(project.encode()).digest()[1] % 10 < 3        # as in train_context.py

def everyday():
    """the sentences train_context.py measures on; they are in no count and no training"""
    held = [l.rstrip('\n').split('\t')[2] for i, l in enumerate(bz2.open(T.ROOT + '/data/context/eng_sentences.tsv.bz2', 'rt')) if i % 50 == 0][:12000]
    choose = random.Random(3); choose.shuffle(held)
    held = [s for s in held if fits(s)]
    wrong = []
    for text in held[:len(held) // 2]:
        raw = text.split()
        places = [(i, b) for i, r in enumerate(raw) for a, b in sorted(T.standard) if core(r) == a and b in T.frequency]
        if places:
            i, other = choose.choice(places)
            wrong.append((' '.join(raw[:i] + [raw[i].replace(core(raw[i]), other, 1)] + raw[i + 1:]), text))
    return wrong[:EACH], [(s, s) for s in held[len(held) // 2:][:EACH]]

def project():
    """raw text of the learning half's lines, chosen by the same rules as in context_corpus.py"""
    half = {tuple(l.split()): name for name in ('learn', 'test') for l in open(f'{G.DATA}/corpus/{name}_pairs.txt')}
    wrong, right, seen = [], [], set()
    for line in gzip.open(G.ARCHIVE):
        commit = json.loads(line)
        if not aside(commit['repo']): continue
        edits = [e for e in commit['edits'] if e['src']['lang'] == 'eng' and e.get('is_typo')]
        pairs = [G.word_pair(e['src']['text'], e['tgt']['text']) for e in edits]
        found = [p for p in pairs if p]
        if any(half[p] == 'test' for p in found) or (not found and hashlib.sha256(commit['commit'].encode()).digest()[0] & 1): continue
        for e, p in zip(edits, pairs):
            a, b = e['src']['text'].strip(), e['tgt']['text'].strip()
            if b in seen or not (fits(a) and fits(b)): continue
            seen.add(b)
            x, y = CC.tokens(a), CC.tokens(b)
            if p and p[0] in T.frequency and p[1] in T.frequency:
                if len(a.split()) == len(b.split()) and len(x) == len(y) and sum(i != j for i, j in zip(x, y)) == 1: wrong.append((a, b))
            else: right.append((b, b))
    choose = random.Random(4); choose.shuffle(wrong); choose.shuffle(right)
    return wrong[:EACH], right[:EACH]

def model():
    held = [('', t, None, None) for t in T.build_counts()]
    bad, good = T.read('learn'); random.Random(1).shuffle(good)
    bad, good = [x for x in bad if not aside(x[0])], [x for x in good if not aside(x[0])]
    T.learn_habits(bad, good)
    spare = held[12000:24000]; extra = T.mix_ups(spare[:6000]) + spare[6000:]
    weights = T.fit([r for part in T.parallel(T._rows, bad + good[:4000] + extra) for r in part])
    threshold = next(float(l.split()[1]) for l in open(T.MODEL) if l.startswith('threshold'))  # made with this same model
    return T.model_text(weights, threshold), threshold

def main():
    out = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else T.ROOT + '/../fonetik-for-chrome')
    T.load()
    (a, b), (c, d) = everyday(), project()
    text, threshold = model()
    groups = [('Everyday sentences with a mix-up', a), ('Everyday sentences, correct', b),
              ('Project text with a wrong word', c), ('Project text, correct', d)]
    locked = 0
    if os.path.exists(T.ROOT + '/data/corpus/tudatalib/content.txt'):
        items, _, known = W.load(); items = [(x[5], x[6]) for x in items if x[3] in known]
        random.Random(5).shuffle(items); locked = 2
        groups += [('Wikipedia with a wrong word', items), ('Wikipedia, corrected', [(y, y) for _, y in items])]
    with open(out + '/test/model-sentences.json', 'w') as f:
        json.dump({'threshold': threshold, 'contextModel': text, 'groups': [{'name': n, 'locked': i >= len(groups) - locked,
                   'items': [{'text': x, 'right': y} for x, y in g]} for i, (n, g) in enumerate(groups)]}, f)
    print([(n, len(g)) for n, g in groups], 'threshold', threshold)

if __name__ == '__main__': main()
