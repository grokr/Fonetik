#!/usr/bin/env python3
"""Build the Fonetik data folder (2026 port).

The original repository contains only source code: the ini files, the dictionary and the
rule files the speller loads at start-up are not in it. This script recreates them in the
formats the loaders expect (see README-PORT.md for each format).

usage: tools/build_data.py [WORDLIST] [OUT_DIR] [--freq COUNTS] [--add-top N]
  WORDLIST  one word per line; default /usr/share/dict/words (Webster's 2nd, no frequencies)
  OUT_DIR   default ./data
  --freq    "word<TAB>count" list (Norvig's count_1w.txt, see get_data.py); frequencies become 0..10 on a log scale
  --add-top also add the N most frequent words of that list to the dictionary (default 10000;
            web counts contain misspellings like "teh" from about rank 19000 on)
  --add-forms also add words among the N most frequent of that list that are a known word plus
            -s, -ed, -ing, -ly, -er or -est (default 100000). Webster's list has few such forms. The known-word
            condition keeps misspellings out; tools/not_words_en.txt lists wrong forms that
            still pass it ("informations"). Below rank 50000, which nobody has read through, a form is
            also left out if a word one letter away is 30 times more frequent.
  --names   also add names and months ("february") that are among the N most frequent (default 30000)
  --keep-rare  keep the words of WORDLIST that the web never uses. By default they are dropped: they are
            two thirds of Webster's list, almost nobody writes them, and they hide typos ("sned").
With --freq, tools/modern_words_en.txt, british_words_en.txt and everyday_words_en.txt are added too, and a rare word one letter away from a word that is
1000 times more frequent is dropped. tools/typo_words_en.txt
lists words that are never accepted.
"""
import collections, math, os, shutil, sys

args = sys.argv[1:]
freq_file, add_top = None, 10000
if '--freq' in args: i = args.index('--freq'); freq_file = args[i+1]; del args[i:i+2]
if '--add-top' in args: i = args.index('--add-top'); add_top = int(args[i+1]); del args[i:i+2]
add_forms = 100000
if '--add-forms' in args: i = args.index('--add-forms'); add_forms = int(args[i+1]); del args[i:i+2]
add_names = 30000
if '--names' in args: i = args.index('--names'); add_names = int(args[i+1]); del args[i:i+2]
keep_rare = '--keep-rare' in args
if keep_rare: args.remove('--keep-rare')
sys.argv = sys.argv[:1] + args

here = os.path.dirname(os.path.abspath(__file__))
wordlist = sys.argv[1] if len(sys.argv) > 1 else '/usr/share/dict/words'
out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(here, '..', 'data')
lang = 'en'

def w(path, text):
    path = os.path.join(out, path)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w', newline='\n') as f:
        f.write(text)

def bases(x):
    """Words that x could be a regular -s, -ed, -ing, -ly, -er or -est form of."""
    b = []
    if x.endswith('s') and not x.endswith('ss'):
        b.append(x[:-1])                                    # word-s
        if x.endswith('es'): b.append(x[:-2])               # box-es
        if x.endswith('ies'): b.append(x[:-3] + 'y')        # part-ies
    for end in ('ed', 'ing'):
        if x.endswith(end):
            stem = x[:-len(end)]
            b += [stem, stem + 'e']                         # test-ed, typ-ed
            if stem[-1:] == stem[-2:-1]: b.append(stem[:-1])  # stop-p-ed
            if end == 'ed' and stem.endswith('i'): b.append(stem[:-1] + 'y')   # tr-ied
    if x.endswith('ly'):
        b += [x[:-2], x[:-2] + 'le', x[:-1] + 'e']          # quick-ly, who(le)-ly, possib-ly
        if x.endswith('ally'): b.append(x[:-4])             # basic-ally
        if x.endswith('ily'): b.append(x[:-3] + 'y')        # eas-ily
    for end in ('er', 'est'):
        if x.endswith(end):
            stem = x[:-len(end)]
            b += [stem, stem + 'e']                         # tough-er, nic-est
            if stem[-1:] == stem[-2:-1]: b.append(stem[:-1])  # big-g-est
            if stem.endswith('i'): b.append(stem[:-1] + 'y')  # prett-iest
    return [w for w in b if len(w) > 2]

def comparable(x, counts):
    """-er and -est count only as a pair ("tougher", "toughest"): most other -er words are names."""
    return not x.endswith(('er', 'est')) or (x[:-2] + 'est' if x.endswith('er') else x[:-3] + 'er') in counts

def one_edit(x):
    """Every string one added, dropped, changed or swapped letter away from x."""
    letters = 'abcdefghijklmnopqrstuvwxyz'
    for i in range(len(x) + 1):
        for c in letters:
            yield x[:i] + c + x[i:]
            if i < len(x): yield x[:i] + c + x[i+1:]
        if i < len(x): yield x[:i] + x[i+1:]
        if i < len(x) - 1: yield x[:i] + x[i+1] + x[i] + x[i+2:]

# ---------------------------------------------------------------- dictionary
# Format (DictionaryIndex::load_dictionary): one "word;frequency" token per line, grouped by
# first letter (the first-letter index assumes the file is sorted).
words = set()
for line in open(wordlist, encoding='latin-1'):
    t = line.strip()
    if t.isalpha() and t.isascii() and t.islower() and len(t) >= 1:
        words.add(t)
common = [l.strip() for l in open(os.path.join(here, 'common_words_en.txt')) if l.strip() and not l.startswith('#')]
freq = {x: 1 for x in words}
if freq_file:
    # names: capitalised in Webster's list or in its proper-names list ("Missouri", "Italy");
    # the web counts are lower-cased, so "missouri" would otherwise be added as a word
    names = set()
    for f in ('/usr/share/dict/words', '/usr/share/dict/propernames'):
        if os.path.exists(f):
            names |= {l.strip().lower() for l in open(f) if l[:1].isupper()}
    counts = {}
    for rank, line in enumerate(open(freq_file)):
        k, c = line.split('\t')
        counts[k] = int(c)
        if rank < add_top and k.isalpha() and k.isascii() and k.islower() and k not in words and k not in names:
            words.add(k)
    not_words = {l.strip() for l in open(os.path.join(here, 'not_words_en.txt')) if l.strip() and not l.startswith('#')}
    forms = [k for k in list(counts)[:add_forms] if k.isalpha() and k.isascii() and k.islower()
             and k not in words and k not in names and k not in not_words and any(b in words for b in bases(k)) and comparable(k, counts)]
    order = {k: i for i, k in enumerate(counts)}
    forms = [k for k in forms if order[k] < 50000 or
             max((counts.get(y, 0) for y in one_edit(k) if y in words and y != k and y not in bases(k)), default=0) < 30 * counts[k]]
    words.update(forms)
    if not keep_rare: words &= set(counts)
    ranks = {k: i for i, k in enumerate(counts)}
    words |= {k for k in names if ranks.get(k, add_names) < add_names}
    modern = {l.strip() for f in ('modern', 'british', 'everyday') for l in open(os.path.join(here, f + '_words_en.txt')) if l.strip() and not l.startswith('#')}
    words |= modern
    words -= {l.strip() for l in open(os.path.join(here, 'typo_words_en.txt')) if l.strip() and not l.startswith('#')}
    if not keep_rare:
        words -= {x for x in words - modern if len(x) > 2 and ranks[x] >= 30000
                  and max((counts.get(y, 0) for y in one_edit(x) if y in words and y != x), default=0) >= 1000 * counts[x]}
    lo, hi = math.log10(min(counts.values())), math.log10(max(counts.values()))
    # frequency capped at 10 by DictionaryIndex::factorFrequency; words the web never uses get 0
    freq = {x: (round(1 + 9 * (math.log10(counts[x]) - lo) / (hi - lo), 2) if x in counts else 2.5 if x in modern else 0) for x in words}
    # the hand-written common-word list is NOT used here: it contains the test-set answers
else:
    # NOTE: common_words_en.txt contains all 55 test-set answers, so results with this
    # setup overstate accuracy on data/tests/test_pairs.txt
    for rank, x in enumerate(common):        # frequency capped at 10 by DictionaryIndex::factorFrequency
        words.add(x)
        freq[x] = max(freq.get(x, 1), 10 if rank < 300 else 5)
dictionary = sorted(words)
w(f'config/dict_{lang}.txt', ''.join(f'{x};{freq[x]}\n' for x in dictionary))

# ---------------------------------------------------------------- letter-set index
# Format (LetterSetIndex::load_letterSetIndex): "<sorted letters>:<n> <n>" where <n> is the
# word's line number in the dictionary (resolved by DictionaryIndex::getLetterIntersectionIndexMapping).
w(f'config/lettersSetIndex_{lang}.txt',
  ''.join(f"{''.join(sorted(x))}:{i} {i}\n" for i, x in enumerate(dictionary)))

# ---------------------------------------------------------------- character trigrams
# Format (IOManipulators::io_read): "<ngram> <count>". '#' marks a word boundary, as in
# NGramIndex::encode ("#ab", "abc", "bc#").
grams = collections.Counter()
for x in dictionary:
    if len(x) >= 2:
        grams['#' + x[:2]] += freq[x]
        grams[x[-2:] + '#'] += freq[x]
    for i in range(len(x) - 2):
        grams[x[i:i+3]] += freq[x]
w(f'config/3gram_freq2_{lang}.txt', ''.join(f'{g} {c}\n' for g, c in sorted(grams.items())))

# ---------------------------------------------------------------- keyboard neighbours (QWERTY)
# Format (KeysSwappingRules::load_KeysSwappingRules): "<key> <neighbouring keys>".
rows = ['qwertyuiop', 'asdfghjkl', 'zxcvbnm']
pos = {c: (r, i) for r, row in enumerate(rows) for i, c in enumerate(row)}
def near(c):
    r, i = pos[c]
    n = []
    for dr in (-1, 0, 1):
        for di in (-1, 0, 1):
            rr, ii = r + dr, i + di
            if (dr, di) == (0, 0) or not (0 <= rr < 3) or not (0 <= ii < len(rows[rr])):
                continue
            n.append(rows[rr][ii])
    return ''.join(n)
w(f'config/KeysMapping_{lang}.txt', ''.join(f'{c} {near(c)}\n' for c in sorted(pos)))

# ---------------------------------------------------------------- final ranking (NoisyChannel)
# costs of single-letter slips, counted from real typos by tools/train_ranker.py
costs = os.path.join(here, f'edit_costs_{lang}.txt')
if os.path.exists(costs): shutil.copy(costs, os.path.join(out, 'config', f'editCosts_{lang}.txt'))
slips = os.path.join(here, f'slip_patterns_{lang}.txt')           # groups of letters, by tools/train_slips.cpp
if os.path.exists(slips): shutil.copy(slips, os.path.join(out, 'config', f'slipPatterns_{lang}.txt'))
# the context check also needs config/contextCounts_<lang>.bin: run tools/train_context.py --write after a new dictionary,
# and tools/build_autofix.py for the words that autofix must leave alone
context = os.path.join(here, f'context_model_{lang}.txt')
if os.path.exists(context): shutil.copy(context, os.path.join(out, 'config', f'contextModel_{lang}.txt'))

# ---------------------------------------------------------------- learned rules: start empty
# wordsMapping: "<misspelled> <fix1>,<fix2>" ; LettersMapping: "<from> <to>,<count>;<to>,<count>;"
# Both are filled by `fonetik --learn pairs.txt` (SyntacticSpellerImp::add_correction).
w(f'config/wordsMapping_{lang}.txt', '')
w(f'config/LettersMapping_{lang}.txt', '')

# ---------------------------------------------------------------- ini files, tests, output
for sub in ('ini', 'users', 'tests'):
    src = os.path.join(here, 'data_template', sub)
    for name in os.listdir(src):
        os.makedirs(os.path.join(out, sub), exist_ok=True)
        shutil.copy(os.path.join(src, name), os.path.join(out, sub, name))
for name in ('norvig1_pairs.txt', 'norvig2_pairs.txt'):          # made by get_data.py
    if os.path.exists(os.path.join(here, 'norvig', name)): shutil.copy(os.path.join(here, 'norvig', name), os.path.join(out, 'tests', name))
os.makedirs(os.path.join(out, 'output'), exist_ok=True)
shutil.copy(os.path.join(here, 'data_template', 'tests', 'performance_report_template.html'),
            os.path.join(out, 'output', 'performance_report.html'))
print(f'{len(dictionary)} words, {len(grams)} trigrams -> {os.path.abspath(out)}')
