# Fonetik

A spell checker designed for people with dyslexia. It learns from your corrections.

Most spell checkers handle typos: a slipped key or a missing letter. Fonetik also targets
phonetic spelling. It combines several algorithms, ranks their suggestions together, and
adapts to each person's mistakes.

I wrote the original in 2009 as a Windows DLL. In 2026 it was ported to C++17, tuned on real
misspellings, and compiled to WebAssembly to run inside Gmail. Until December 2026
it was called Spellr, and some internal names in the code still use `spellr`.

## Example

```
$ ./build/fonetik --top 3 recieve importent definately
recieve: receive(100) received(45) receives(38)
importent: important(100) impotent(29) importantly(22)
definately: definitely(100) defiantly(25) definitively(22)
```

## Results

How often the right word is suggested, on Peter Norvig's lists of real misspellings:

| Test set | First suggestion | In the top 5 |
|---|---|---|
| Set 1 (265 words, used for tuning) | 91.3% | 96.6% |
| **Set 2 (397 words, never used for tuning)** | **87.4%** | **95.0%** |

On real typos from GitHub projects, most of them in technical text ([details](README-TUNING.md)):

| 19,028 typos kept aside, never learned from | First suggestion | In the top 5 |
|---|---|---|
| All | 64.9% | 71.6% |
| Without words used wrongly ("form" for "from") and right words Fonetik doesn't know | 89.5% | 98.6% |

On hard misspellings, most of them from the Birkbeck collection (14,760 kept aside, never learned from), the right word is first for
58.0% and in the top 5 for 77.3%.

## Quick start

Needs a C++17 compiler, Python 3 and a word list. Tested on macOS (Apple silicon).

```bash
make
python3 tools/get_data.py       # word counts and test sets from norvig.com, 5 MB
python3 tools/build_data.py /usr/share/dict/words data --freq tools/freq/count_1w.txt
./build/fonetik --learn data/tests/train_pairs.txt
./build/fonetik recieve
```

For real words used wrongly it also needs counts of word pairs (30 MB of downloads):

```bash
python3 tools/get_data.py --all && python3 tools/train_context.py --counts
```

## How it works

1. **Known corrections:** misspellings it has already learned.
2. **Letter rules:** learned sound and spelling patterns, such as `kwe → que`.
3. **Dictionary search:** 70,000 words, compared by beginning, middle and ending.
4. **Re-ranking:** by similarity, word frequency, length, and first and last letters.
5. **Likely slips:** Fonetik knows which groups of letters people write for which others ("f" for "ph", "shun" for "tion"), counted
   from 31,000 real misspellings. It searches the whole dictionary with them and orders all suggestions by them.
6. **Your own habits:** each correction you make teaches the ranking your slips, so after a few fixes of
   "f" for "ph", `fones` gives "phones" first ([details](README-TUNING.md#learning-from-the-users-corrections)).

Real words used wrongly ("remove it form the list") are found separately, from the words around them. This works for
common mix-ups and rarely for others ([details](README-TUNING.md#real-words-used-wrongly-the-context-check)):

```
./build/fonetik --context "Please remove it form the list."
```

Each user profile chooses its algorithms and their order. Settings live in `.ini` files, and
most can be changed while the engine is running.

## Learning from you

When you type your own fix, Fonetik checks which algorithm could have found it and tries small
setting changes. It keeps a change only if your earlier fixes and a set of common misspellings
don't get worse overall. Fixes it can't learn this way go to `NewAlgoDataFeed.txt`, as input
for new algorithms.

```bash
./build/fonetik --fix plesent pleasant
```

## Limitations

- English only.
- Spellings far from the word still fail: `woud` for "wonder".
- The original 2009 data files are missing, so the dictionary, rules and settings were rebuilt.
- The base word list is from 1934, so some rare words are accepted as correct.

## More

- [README-PORT.md](README-PORT.md): the port from Visual Studio 2008
- [README-TUNING.md](README-TUNING.md): tuning, measurements and internals
- [Fonetik for Chrome](https://github.com/grokr/fonetik-for-chrome): the extension that runs this engine in Gmail

## Credits

Created by Oxana Aelion. Word counts and test sets from [Peter Norvig](https://norvig.com). Everyday sentences by the
contributors of [Tatoeba](https://tatoeba.org) (CC BY 2.0 FR). Misspellings collected by Roger Mitton, GNU Aspell, Wikipedia, and the GitHub Typo
Corpus of Hagiwara and Mita.

## License

MIT, see [LICENSE](LICENSE). Data derived from the work of others is not covered by it:
see [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).
