#!/usr/bin/env python3
"""Make and measure the list of words that autofix must leave alone (AutoFix.h).

usage: tools/build_autofix.py                 writes data/config/autofixNever_en.bin and copies autofixAlways_en.txt
       tools/build_autofix.py --eval learn    how often autofix is right, on the corpus and on everyday sentences
       tools/build_autofix.py --eval test     the LOCKED half: totals only

A word that Fonetik does not know can still be right: "neighbours", "untied", a name. So a word in use on the web
(tools/freq/count_1w.txt) or in everyday sentences is never changed automatically, unless it is a proven misspelling:
in tools/autofix_always_en.txt, or a typo of the corpus's learning half that is no word of the system word list and no
British spelling. The list is stored as a Bloom filter: 10 bits per word, about 1% of other words are left alone too.
"""
import bz2, collections, os, re, shutil, struct, subprocess, sys, tempfile, zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import context_corpus as CC
ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
OUT = ROOT + '/data/config/autofixNever_en.bin'
HASHES = 7

def dictionary(): return {l.split(';')[0] for l in open(ROOT + '/data/config/dict_en.txt') if l.strip()}

def american(w):
    for a, b in (('our', 'or'), ('ys', 'yz'), ('is', 'iz'), ('ogue', 'og'), ('ae', 'e'), ('oe', 'e'), ('gement', 'gment'), ('tre', 'ter'), ('ence', 'ense')):
        w = w.replace(a, b)
    return re.sub(r'll(?=ed|ing|er|or|ous|ment)', 'l', w)

def everyday(step):
    """lower-case words of the everyday sentences, and how many words there are in all"""
    words, total = collections.Counter(), 0
    for i, line in enumerate(bz2.open(ROOT + '/data/context/eng_sentences.tsv.bz2', 'rt')):
        if step(i):
            for w in CC.tokens(line.rstrip('\n').split('\t')[2]):
                total += w not in '.*'
                if len(w) > 2 and w.islower() and w.isalpha(): words[w] += 1
    return words, total

def positions(w, bits):
    a, b = zlib.crc32(w.encode()), zlib.crc32(('#' + w).encode()) | 1
    return [((a + k * b) & 0xFFFFFFFF) % bits for k in range(HASHES)]

def build():
    known = dictionary()
    system = {l.strip() for l in open('/usr/share/dict/words')}
    always = dict(l.split() for l in open(ROOT + '/tools/autofix_always_en.txt') if l[0] != '#')
    typos = {}
    for line in open(ROOT + '/data/corpus/learn_counts.tsv'):
        typed, meant, _ = line.split()
        if typed not in system and american(typed) != american(meant) and typed not in (meant + 's', meant + 'd', meant + 'es', meant + 'ed'): typos[typed] = meant
    used, _ = everyday(lambda i: i % 4)                       # every 4th sentence is kept to measure
    never = {l.split()[0] for l in open(ROOT + '/tools/freq/count_1w.txt')} | {w for w, n in used.items() if n > 1}
    never = {w for w in never if len(w) > 2 and w not in known and w not in always and w not in typos}
    shutil.copy(ROOT + '/tools/autofix_always_en.txt', ROOT + '/data/config/autofixAlways_en.txt')
    bits = 10 * len(never); table = bytearray(bits // 8 + 1)
    for w in never:
        for p in positions(w, bits): table[p >> 3] |= 1 << (p & 7)
    with open(OUT, 'wb') as f: f.write(b'FAF1' + struct.pack('<I', bits) + table)
    print(f'{len(never)} words are never changed, {len(table) // 1024} KB')

def autofix(words):
    words = sorted(set(words)); files = [tempfile.TemporaryFile('w+') for _ in range(10)]; jobs = []
    for i, f in enumerate(files):
        if not words[i::10]: continue
        with tempfile.NamedTemporaryFile('w', delete=False) as g: g.write('\n'.join(words[i::10]) + '\n')
        jobs.append((g.name, subprocess.Popen([ROOT + '/build/fonetik', '--home', ROOT + '/data', '--autofix-file', g.name], stdout=f)))
    for name, job in jobs:
        if job.wait(): raise SystemExit('the engine failed')
        os.unlink(name)
    out = {}
    for f in files:
        f.seek(0)
        for line in f:
            a, b = line.split(); out[a] = None if b == '-' else b
    if len(out) != len(words): raise SystemExit('some words have no answer')
    return out

def evaluate(half):
    known = dictionary()
    pairs = [l.split() for l in open(f'{ROOT}/data/corpus/{half}_counts.tsv')]
    pairs = [(a, b, int(n)) for a, b, n in pairs]
    typed = {a for a, _, _ in pairs}
    correct = {}
    for line in open(f'{ROOT}/data/corpus/{half}_words.tsv'):
        w, n, _, capitals = line.split('\t')
        if len(w) > 1 and int(n) > int(capitals): correct[w] = int(n) - int(capitals)
    daily, total = everyday(lambda i: i % 4 == 0) if half == 'learn' else ({}, 0)
    got = autofix([w for w in {*typed, *correct, *daily} if w not in known])
    flagged = [p for p in pairs if p[0] not in known]
    for name, weight in (('different typos', lambda n: 1), ('typos by use', lambda n: n)):
        right = sum(weight(n) for a, b, n in flagged if got[a] == b); wrong = sum(weight(n) for a, b, n in flagged if got[a] not in (b, None))
        every = sum(weight(n) for *_, n in flagged)
        print(f'{name}: fixed {right / every:.1%}, changed to another word {wrong / every:.2%}; right when it acts {right / (right + wrong):.2%}')
    changed = {w: n for w, n in correct.items() if got.get(w) and w not in typed}
    print(f'corrected corpus lines: {1e6 * sum(changed.values()) / sum(correct.values()):.0f} words changed per million (includes typos nobody corrected)')
    if daily:
        changed = {w: n for w, n in daily.items() if got.get(w) and w not in typed}
        print(f'everyday sentences: {1e6 * sum(changed.values()) / total:.0f} words changed per million')
        print(' '.join(f'{w}>{got[w]}' for w in sorted(changed, key=changed.get, reverse=True)[:120]))

if __name__ == '__main__':
    if '--eval' in sys.argv: evaluate(sys.argv[sys.argv.index('--eval') + 1])
    else: build()
