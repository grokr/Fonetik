#!/usr/bin/env python3
"""Score Fonetik on real words used wrongly in Wikipedia: a LOCKED test, totals only. Never tune or learn on it.

usage: tools/eval_wikipedia.py
needs  data/corpus/tudatalib/content.txt      en_natural_test.txt of the RWSE Wikipedia Revision Dataset (Torsten Zesch, 2012,
       tudatalib.ulb.tu-darmstadt.de/handle/tudatalib/2451, CC BY 4.0): 467 mistakes checked by hand. Entries of 6 lines:
       article, revision, typed word, right word, place of the typed word in the sentence, sentence
The sentences are also scored corrected, to count false marks. The second line of results shows how often the right word is
among the choices if Fonetik passes on every word it has some doubt about: the most a second opinion could reach.
"""
import json, os, re, shutil, subprocess, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import context_corpus as CC, eval_corpus as E
ROOT = E.ROOT
DOUBT = -3                                                 # as in the extension's test/local-model.js

def context(lines, home):
    with tempfile.NamedTemporaryFile('w', suffix='.txt') as f:
        f.writelines(' '.join(l) + '\n' for l in lines); f.flush()
        out = subprocess.run([ROOT + '/build/fonetik', '--home', home, '--context-file', f.name], capture_output=True, text=True, check=True).stdout
    found = [json.loads(l)['issues'] for l in out.splitlines()]; assert len(found) == len(lines)
    return [{x['i']: [s['w'] for s in x['suggestions']] for x in issues} for issues in found]

def load():
    """[(words typed, words corrected, place, typed word, right word, sentence, corrected sentence)], how many were left out, the dictionary"""
    known = {l.split(';')[0] for l in open(ROOT + '/data/config/dict_en.txt') if l.strip()}
    entries = [e.split('\n') for e in open(ROOT + '/data/corpus/tudatalib/content.txt').read().strip().split('\n\n')]
    items, skipped = [], 0
    for _, _, typed, right, at, text in entries:
        at = int(at); assert text[at:at + len(typed)] == typed
        correct = text[:at] + right + text[at + len(typed):]
        a, b = CC.tokens(text), CC.tokens(correct)
        places = [i for i, (x, y) in enumerate(zip(a, b)) if x != y]
        if len(a) == len(b) and len(places) == 1 and a[places[0]] != '*': items.append((a, b, places[0], a[places[0]].lower(), right.lower(), text, correct))
        else: skipped += 1
    return items, skipped, known

def main():
    items, skipped, known = load()
    real = [x for x in items if x[3] in known]; other = [x for x in items if x[3] not in known]
    print(f'{len(items) + skipped} mistakes: {len(real)} real words, {len(other)} words Fonetik does not know, {skipped} left out (not one plain word)')
    with tempfile.TemporaryDirectory() as home:
        os.mkdir(home + '/output')
        for name in ('config', 'ini', 'users', 'tests'): shutil.copytree(f'{ROOT}/data/{name}', f'{home}/{name}')
        file = home + '/config/contextModel_en.txt'; model = open(file).read()
        for name, threshold in (('Fonetik as it is', None), ('every word in doubt', DOUBT)):
            if threshold is not None: open(file, 'w').write(re.sub(r'(?m)^threshold .*$', f'threshold {threshold}', model))
            typed, fixed = context([x[0] for x in real], home), context([x[1] for x in items], home)
            n = len(real); marked = [t.get(x[2], []) for x, t in zip(real, typed)]
            words = sum(w not in '.*' for x in items for w in x[1])
            print(f'{name}: marked {sum(map(bool, marked)) / n:.1%}, right word first {sum(m[:1] == [x[4]] for x, m in zip(real, marked)) / n:.1%}, '
                  f'offered {sum(x[4] in m for x, m in zip(real, marked)) / n:.1%}; corrected sentences: {sum(map(len, fixed))} words marked '
                  f'({1000 * sum(map(len, fixed)) / words:.2f} per 1000), {sum(map(bool, fixed))} of {len(items)} sentences')
    answers = E.suggest([x[3] for x in other], ROOT + '/data'); got = [answers[x[3]] or [] for x in other]
    print(f'words Fonetik does not know: right word first {sum(g[:1] == [x[4]] for x, g in zip(other, got))}, in the first five {sum(x[4] in g[:5] for x, g in zip(other, got))} of {len(other)}')
    print(f'right word in the dictionary: {sum(x[4] in known for x in items)} of {len(items)}')

if __name__ == '__main__': main()
