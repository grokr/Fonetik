# Fonetik: tuning

The project was called Spellr (folder `Spellr-tuned`) until December 2026. "Polisher" below is the Chrome
extension now called Fonetik for Chrome.

Fonetik started as a copy of the faithful port described in [README-PORT.md](README-PORT.md), with
three scoring fixes and parameters tuned on a separate dev set. The port itself is kept unchanged as
an earlier version that is not published.

## Results

Rank of the correct word among the suggestions, on Peter Norvig's sets of real misspellings
(norvig.com/spell-testset1.txt and spell-testset2.txt, in `tools/norvig/`). Set 1 (265 pairs,
`data/tests/norvig1_pairs.txt`) was used for tuning; **set 2 (397 pairs) was never used for tuning.**
Misspellings that are also in the `--learn` training pairs were removed from both.

| Setup | Set 1 top-1 | Set 1 top-5 | **Set 2 top-1** | **Set 2 top-5** |
|---|---|---|---|---|
| Web frequencies, parameters tuned on the small dev set | 59.2% | 81.5% | 61.5% | 77.6% |
| + frequency and relative threshold in `adjustWeight` (50 / 0.5) | 67.2% | 85.3% | – | – |
| + coordinate search on set 1 | 77.7% | 86.8% | 75.3% | 83.6% |
| + 6,778 missing word forms in the dictionary | 83.8% | 92.8% | 79.8% | 89.2% |
| + new vocabulary and learned ranking | 89.8% | 94.3% | 85.1% | 92.4% |
| **+ groups of letters, British spellings (current)** | **91.3%** | **96.6%** | **87.4%** | **95.0%** |

For comparison, Norvig's own corrector (frequencies + edit distance 2) reports about 75% on set 1
and 68% on set 2. On the older sets the current setup gets: dev 94.0% / 96.4%, small test
set 81.8% / 87.3% (top-1 / top-5).

Two new parameters in `DictionaryIndexConstants` (both 0 = original behaviour):
- `AdjustedFreqWeight = 70`: `adjustWeight` now adds the word's frequency (0–10) times this.
  Before, frequency only entered through the raw dictionary score.
- `RelativeMinSim = 0.5`: `filterOutSuggestions` first re-weights all candidates, then keeps those
  above `MinSim` **or** above half of the best score. Before, a strong candidate could be dropped
  just because every score was low (`importent` kept only `impotent`; now `important` is first).

Tune: `python3 tools/tune.py search` (uses set 1, 8 engine processes in parallel, ~3 s per evaluation).
Check: `python3 tools/tune.py eval data/tests/norvig2_pairs.txt`.

### Earlier results

**Correction (2026-12-20).** The first tuning round reported 61.8% top-1 on the test set. That number
is not valid: the hand-written `tools/common_words_en.txt`, which gave its words a high frequency,
contains all 55 test answers (and only 15 of the 83 dev answers). The port baseline had the same
advantage. The current setup uses web frequencies (Norvig's `count_1w.txt`) instead, which are
independent of the test set.

| Setup | Dev top-1 | Dev top-5 | Test top-1 | Test top-5 | Test found |
|---|---|---|---|---|---|
| Port, hand-written frequencies (test inflated) | 28.9% | 42.2% | (21.8%) | (41.8%) | (67.3%) |
| Tuned, hand-written frequencies (test inflated) | 61.4% | 77.1% | (61.8%) | (76.4%) | (87.3%) |
| **Tuned, web frequencies (current)** | **67.5%** | **83.1%** | **45.5%** | **65.5%** | **74.5%** |

The gap between dev and test means the parameters are fitted to the 83 dev words. The test words are
also harder (heavily phonetic: `fucher`, `oshun`, `becuz`). With so few words, one word is 1.8% of the
test set. A larger set of real misspellings is the next step.

Example of the over-fitting: for `importent` the dictionary scan ranks imported, important, importer,
impotent, but after `DictionaryIndex::adjustWeight` only `impotent` stays above `MinSim = 12`.

## Code changes (all marked `// tuned` in the source)

0. **`SyntacticSpellerImp::add_correction`** cast the dictionary to `IRulesList`, which it is not,
   so the call ran an unrelated virtual function. WebAssembly trapped on it. Now cast to `DictionaryIndex`.

1. **`DictionaryIndex::adjustWeight`**: the length penalty now uses the absolute difference.
   Before, candidates shorter than the misspelling got a bonus.
2. **`SyntacticSimilarity::computeSimilarityRatio`**: the per-part scores are reset for each
   comparison. Before, each score depended on every comparison made before it.
3. **`SyntacticSimilarity::compareLinearly`**: two swapped adjacent letters (`ie`/`ei`) earn
   `transposition_bonus` (a new parameter). Before, they got no credit.
4. **`SyntacticSpellerImp::do_spell_word`**: `SPELLR_DEBUG=1` prints the candidate list before and
   after each pipeline step.

## Learning from fixes the user types in (FixAnalyzer)

`FixAnalyzer.cpp` (`fonetik --fix MISSPELLING FIX`, `spellr_analyze_fix` in the C API, Polisher's
edit box) analyzes a fix the user typed in:

1. It ranks the fix with the user's pipeline, excluding WordsMappingRulesList (memorized
   corrections), and with each container:comparison pair on its own (Safe_Fall off).
2. If some algorithm suggests the fix, it tries small changes. First it tries the pipeline: switching
   a container to the comparison function that found the fix, adding that algorithm before
   DictionaryIndex, or running it first. Then it tries numeric parameters of the algorithms that
   found it, plus DictionaryIndex's re-weighting and filter, which affect every algorithm: ×0.5, ×1.5,
   ×2, or 0, in two greedy passes. A change is kept only if the fix moves up and the mean reciprocal
   rank does not drop on the user's last 30 fixes plus the first 20 pairs of `tests/dev_pairs.txt`.
   The second check keeps one fix from skewing the engine for everything else.
3. Kept changes are merged into `users/<profile>/parameters.ini`. `Application` now applies that
   file over `ini/parameters.ini` (and its `[UserConfiguration]` keys over the user profile) before
   anything reads the parameters.
4. If no algorithm suggests the fix, or tuning can't make it first, the fix is added to
   `users/<profile>/NewAlgoDataFeed.txt`. Each entry records the reason (`not_in_dictionary`,
   `misspelling_is_in_dictionary`,
   `no_algorithm_suggests_it`, `tuning_could_not_rank_it_first`, `not_a_single_word`), the edit
   operations, the edit distance, the engine's rank, the best single algorithm and its rank, a
   count, and the date. `users/<profile>/fixes.txt` keeps the history.

Examples, starting from the tuned engine with no history:

| Fix | Result |
|---|---|
| perminant → permanent | not suggested → 1st: DictFreqWeight 8 → 16 |
| plesent → pleasant | 3rd → 2nd: DiffLastLetter 0.2 → 0.3; also added to the feed |
| noe → now | 8th → 6th; KeyboardRulesList:LinearSimilarity alone ranks it 1st (e/w are adjacent keys); also added to the feed |
| hierachial → hierarchal | 2nd, no safe change; added to the feed |
| thermawere → thermawear | not in the dictionary; added to the feed |

A fix now takes about 0.2–7 s natively and about 4 s in WebAssembly (it was 5–25 s and 1–1.5 minutes
before the live-settings work below). Polisher still runs it in a separate worker. Found while building this: with `length_difference_coeff = 0`, SyntacticSimilarity
divides by zero. ARM returns 0 for that, but WebAssembly traps. It is now guarded, and the analyzer
keeps that knob at 1 or more. With no per-user files, the engine's output for all 787 test words is
unchanged.

## Live settings and speed-ups

Profiling one fix analysis (plesent → pleasant, 124 trials, 12.7 s natively) showed where the time
went: about 40% re-sorting candidate lists, about 30% building a new engine for every trial
(re-reading the dictionary, then 214,195 words), and only about 25% the actual dictionary scans.

1. **`DictionaryIndex::scanSorted`** (the candidate list). Each time a word passed the similarity
   threshold, the whole list (up to 900 entries) was sorted again with `std::sort`. Now the list is
   kept sorted: each word is inserted after those with an equal or better score. Accuracy is the
   same on all four test sets. 14 of the 787 test words list some candidates differently: the old
   unstable sort left exactly tied scores in an arbitrary order (which also decided which tied word
   was dropped at the 900 cap); now ties keep dictionary order.
2. **Live settings** (`Application::applySettings`, `reloadSettings`). A running engine takes new
   settings without being rebuilt. Every product the engine builds has `reloadParameters()` (most
   already read their numbers in one `readParameters()`; KeysSwappingRules, LetterSetIndex,
   NGramIndex and the speller implementations now do too), and containers with a comparison
   function have `setComparisonFunction()`. Settings are of three kinds (`settingKind`):
   - *knobs* change only scoring and are re-read by every algorithm;
   - *pipeline* settings (`[UserConfiguration]` algorithm sequences and `TargetGroup`,
     `[ContainersToComparisonMap]`) rewire the pipeline: containers already loaded are kept, new
     ones are loaded, and each gets the comparison function a new engine would give it;
   - *rebuild* settings shape the data in memory (`MaxDictSize`, `NGramLength`, the profile's
     speller type and language). `applySettings` refuses them (`SETTINGS_NEED_REBUILD`) and
     changes nothing, so the caller builds a new engine.

   Changes are applied in one step under a lock that lookups hold shared, so a lookup never sees
   half-changed settings. If rewiring fails (an unknown comparison function), everything is restored.
   `DictionaryIndex::adjustWeight` also made 2–3 new comparison objects for every candidate and
   never freed them; it now keeps one of each, which are reloaded with the rest.
3. **FixAnalyzer** runs every trial on one engine, changing its settings live.
4. **`spellr_reload_settings()`** in the C API: Polisher writes the new per-user files and the
   running engine applies them, keeping the corrections it learned.

Checks: `make live-test && build/live_settings_test DATA_DIR` drives one long-lived engine through
324 configurations (every setting in `parameters.ini` at several values, every algorithm alone,
other sequences and target groups, comparison-function maps, a per-user settings file written and
removed) and compares its full suggestion lists for 40 misspellings with a newly built engine each
time: all 324 identical, and all 8 rebuild settings refused. With the reload step switched off on
purpose, 125 configurations differ, so the test does
catch stale settings. The old and new analyzer give identical reports and files for a series of 10
typed fixes. Without per-user files the engine's output is the same as after step 1.

## Code cleanup

About 980 lines of commented-out code were removed from the sources, including whole
`/* ... */` blocks of old function versions and disabled Windows-only code. Ten files were deleted
because they were never built or were commented out entirely: `DeprecatedSyntacticSimilarity`,
`LetterSetBuilder1`, `TestSpellerImp`, `SpellerImpTestStrategy` and `NTEventLog` (each `.cpp`
and `.h`). Explanatory comments, doc comments and TBD notes are kept. The unpublished
port still has everything. After the cleanup, the engine's output for all 787 test words
is byte-for-byte identical, and the WebAssembly build is unchanged.

## The most important finding

`DictionaryIndex::filterOutSuggestions` divides the re-weighted score by 100 and then drops
candidates below `AlgorithmsConstants/MinSim`. `MinSim` is also the threshold for the raw
dictionary scan, where scores run from 0 to 300. With the reconstructed `MinSim = 20`, every
candidate was dropped after re-weighting. The "safe fall" then re-ran a plain dictionary scan,
so the re-ranking never counted. With `MinSim = 12` and a longer list (`SpellingsSuggestionsListSize = 30`),
the re-ranking works as designed. This alone took top-1 from 29% to 35% on the dev set.

## Tuned parameters (first round, hand-written frequencies)

The current values are in `data/ini/parameters.ini` and `tools/data_template/ini/parameters.ini`.

| Parameter | Port | Tuned |
|---|---|---|
| AlgorithmsConstants: MinSim | 20 | 12 |
| SpellingsSuggestionsListSize | 10 | 30 |
| max_length_diff | 4 | 2 |
| DictionaryIndex: LinearWeight | 0.8 | 1.2 |
| SyntacticWeight | 0.8 | 0.4 |
| SameSizeWeight | 0.03 | 0 |
| DiffSizeWeight | 0.02 | 0.1 |
| SameFirstLetter | 0.03 | 0.1 |
| DiffLastLetter | 0.05 | 0.1 |
| filter_out_length_factor | 3 | 30 |
| DictFreqWeight | 2 | 20 |
| SyntacticSimilarity: full_size_bonus | 2 | 1 |
| first_part_bonus | 1.5 | 1 |
| ending_bonus | 1.2 | 2 |
| same_letterset_bonus | 0.2 | 1 |
| length_difference_coeff | 3 | 2 |
| transposition_bonus | (new) | 8 |
| LettersMappingRules: recursiondepth | 2 | 1 |

Data is now built with web frequencies and the 10,000 most frequent web words (names excluded):
`python3 tools/build_data.py /usr/share/dict/words data --freq tools/freq/count_1w.txt` then
`./build/fonetik --learn data/tests/train_pairs.txt`.

### Missing word forms (2026-12-25)

Webster's 1934 list has few regular forms, and the 10,000 added web words reach only the most common
ones, so `occurrences`, `recursively` and `curtains` were unknown. `build_data.py` now also adds a word
from the 50,000 most frequent web words when removing -s, -ed, -ing or -ly leaves a known word
(`--add-forms N`). That adds 6,778 words, 3.2%, and makes a check about 3% slower. Misspellings such as `teh` don't pass
because they are not a form of anything. Those that do (`begining`, `informations`), and names, were
found by reading the whole list; they are in `tools/not_words_en.txt`.

Endings are handled here and not at lookup because the dictionary has no parts of speech: stripping
at lookup would accept `thes` and `wass`, and could not suggest a form that isn't stored.

### GitHub typos

`python3 tools/github_typos.py` downloads the first 50 one-word English typos of the
[GitHub Typo Corpus](https://github.com/mhagiwara/github-typo-corpus) (from the Internet Archive; the
original download is gone). Result: 38% / 52% before the word forms were added, 44% / 60% after
(top-1 / top-5). These 50 words prompted that change, so the second result is not independent. Many of
the rest are real words used wrongly (`if` for `it`), which a one-word check cannot see.

### The whole English corpus (2026-12-25)

`python3 tools/github_typos.py --all` splits the corpus's 38,059 different one-word typos into a learning
half and a test half. **The test half is locked:** never tune on it, pick words from it or read its misses.
`tools/eval_corpus.py test` prints totals only. Everything below was learned from the learning half.

| Step | Learning half, first / top 5 | Locked half, first / top 5 |
|---|---|---|
| Before | 58.2% / 65.8% | 57.7% / 65.5% |
| 1. New vocabulary | 63.1% / 71.4% | |
| 2. Learned ranking (`NoisyChannel`) | 65.7% / 71.8% | |
| 3. Typo words refused, rarer forms, -er/-est | 66.4% / 72.6% | |
| 4. Ranking retrained | 66.4% / 72.6% | **64.8% / 71.4%** |

Correct words wrongly flagged in the locked half's text: 3.12% before, 1.48% after.

- **Vocabulary** (`build_data.py`): 159,919 of 220,973 words never occur among the 333,000 most frequent web
  words. They hid typos and slowed the search, so they are dropped (`--keep-rare` keeps them). Names and
  months, and hand-picked modern words (`tools/modern_words_en.txt`), were added. The dictionary has 67,345
  words and a check takes about a third of the time. The price: a rare word such as "sapid" may be underlined.
- **Ranking** (`NoisyChannel.h`): `tools/train_ranker.py` counts which letter slips people make. Nine
  variants of the model came within 0.2 points of each other.

What is left in the locked half: 3,637 typos (19%) are real words used wrongly, which needs the surrounding words;
1,558 (8%) have a right word that isn't in the dictionary, mostly names; and 1,502 (8%) are spelling mistakes where the
right word isn't first, often because several fit (`coupld`: could or couple).

To retrain: `python3 tools/train_ranker.py --write`, then build the data again.

### Spelling lists: groups of letters (2026-12-26, version 0.12.0)

Five lists of misspellings (Aspell, Holbrook, Birkbeck, Wikipedia; `data/corpus/new_corpus/`, not in the repository) were split at random by
right word into a learning half (19,218 pairs) and a **locked** test half (17,105). `tools/spelling_lists.py test` prints
totals only; never learn from that half or read the original files, which hold both.

| Right word first / in the top 5 | Before | After |
|---|---|---|
| **Locked half of the lists, spelling mistakes** | 53.3% / 69.3% | **58.0% / 77.3%** |
| Locked half, all mistakes | 45.5% / 59.2% | 50.0% / 66.7% |
| GitHub locked half, spelling mistakes | 89.1% / 98.2% | 89.5% / 98.6% |
| Norvig set 2 | 85.1% / 92.4% | 87.4% / 95.0% |

- **`SlipPatterns`**: people write "f" for "ph" and "shun" for "tion", not single letters. `tools/train_slips.cpp` counts which groups of
  up to three letters are written for which others (13,948 patterns, `tools/slip_patterns_en.txt`) and the engine searches the whole
  dictionary, kept as a tree, for the words that explain the typo best. They join the candidates of the 2009 algorithms.
- **Ranking**: `NoisyChannel` has two more inputs, and second weights (`...Far`) that count when the typo is far from every word.
- **Vocabulary**: 507 British spellings (`tools/british_words_en.txt`) and about 2,300 everyday words and names
  (`tools/everyday_words_en.txt`); 43 misspellings that the word lists had are refused.
- A check takes about three times as long as before on the command line, 14 ms in Chrome.

What didn't help: groups of four letters, more rounds, fewer patterns, extra weights for short words. The last round changed the results by about 0.1 points.
Left over in the locked half: 12% are real words used wrongly, and many Birkbeck items are far from any clue (`woud` for "wonder").

To retrain: `python3 tools/train_slips.py --write` (about a minute), then `tools/build_autofix.py`. `make live-test` runs in 8 parts at once.

### Learning from the user's corrections

`spellr_learn(typo, word)` also teaches the final ranking (`NoisyChannel::learn`). It counts which letter slips
this user makes and how often they could have made them, on top of the general costs:
`rate = (general rate * PersonalPrior + made) / (PersonalPrior + chances)`. `PersonalPrior = 30` in
`parameters.ini` sets how much evidence it takes; 0 turns it off. A pattern seen in two different corrections ("f" for
"ph") counts as one slip and also proposes dictionary words the pipeline missed. Repeating a correction adds nothing, a new
choice for the same typo replaces the old one, and a fix that is mostly different letters is not counted.

Simulated through the real engine, each correction given after its word was scored. The habit users are invented:
one consistent habit each, short common words (16 habits, up to 80 words each).

| Right word first / in the top 5 | Without learning | With learning |
|---|---|---|
| One consistent habit, first 10 words | 73.8% / 91.9% | 87.5% / 96.2% |
| One consistent habit, after 10 words | 73.8% / 94.2% | 92.6% / 97.6% |
| Typos of 350 GitHub projects (no single habit) | 92.9% / 98.8% | 92.9% / 98.8% |

The last row says it does no harm to people without a clear habit, and also gives them nothing. Real users
will be somewhere in between. `make learning-test` checks it. The counts live in memory: the Chrome
extension stores the corrections and replays them at start; the command-line `--learn` does not keep these counts.

### Real words used wrongly: the context check

"remove it form the list": `form` is a word, so only its neighbours show the mistake. `ContextChecker` picks up the
idea of `SentenceNGramIndex` (2009): word pairs and triples. It compares a word with every frequent word one slip
away, and with words people often mix up (their/there), using counts from Norvig's `count_2w.txt` and 2 million Tatoeba
sentences. `./build/fonetik --context "Please remove it form the list."` shows it.

| Measured on (none of it used for training) | Corrected | Correct words marked, per 1,000 |
|---|---|---|
| Everyday sentences with one common mix-up put in | 67.1% of 11,316 | 0.65 |
| Real typos in GitHub projects kept aside, learning half | 11.5% of 2,966 | 1.00 |
| **Locked half** | **7.8% of 12,663** | **1.18** |

Until version 0.12.0 the model also held 3,000 word pairs and the error rates of single words from the corpus. They were taken out
before Fonetik became public (`HABITS` in `train_context.py`), and the check got better: 7.8% of the locked half instead of 3.1%, with fewer
correct words marked. It had relied on mix-ups it had seen, and the locked half has none of those. The everyday sentences are made up from the
same list of mix-ups that is in the training, so 67.1% is what to expect for those words, not for all mistakes.

To retrain (about 90 s, also needed after a new dictionary):

```
python3 tools/github_typos.py --all && python3 tools/context_corpus.py
python3 tools/get_data.py --all
python3 tools/train_context.py --write && make context-test
```

`[ContextConstants]` in `parameters.ini`: `Enabled = 0` turns it off; a higher `Caution` marks fewer words.

### Autofix: when a fix is nearly certain

`spellr_check` adds `"certain":true` when the first suggestion can replace the word without asking (rules in `AutoFix.h`,
limits in `[AutoFixConstants]`). The main danger is a correct word the dictionary doesn't have, so 262,000 words in use
("neighbours", "untied", names) are never changed. Real words used wrongly are only marked, never autofixed.

| | Learning half | **Locked half** |
|---|---|---|
| Typos fixed automatically, by use | 63.5% (57.2% before 0.12) | **40.7%** (36.8%) |
| Right when it acts, by use | 98.85% (98.92%) | **98.18%** (98.47%) |
| Words changed in corrected project text, per million | 560 (540) | 765 (705) |

In everyday sentences 18 words per million are changed, some of them real typos. The learning half fixes more because
its typos are proof that a word in use is a misspelling (`begining`); those of the locked half are not used.

`python3 tools/build_autofix.py` makes the list again (needed after a new dictionary); `--eval learn` measures it.
Add a common misspelling that autofix should always change to `tools/autofix_always_en.txt`.

## Tuning it again

```bash
python3 tools/tune.py eval data/tests/dev_pairs.txt -v   # rank for each word
python3 tools/tune.py search                              # coordinate search; rewrites parameters.ini
python3 tools/tune.py eval data/tests/test_pairs.txt      # check on held-out words
```

The search changes one parameter at a time over the values in `GRID` and keeps a change if
`MRR + 0.25 × top-5` improves on the dev set.

## Remaining failures (test set)

- **Misspellings that are real words in the 1934 Webster's list:** `calender` and `tung` are
  accepted as correct. Rare words such as `swotter` and `pilcher` also outrank the right answer.
  A modern dictionary with frequencies would fix most of these.
- **Heavy phonetic spellings:** `koras` (chorus), `oshun` (ocean), `fucher` (future), `nacher`
  (nature) and `valyoo` (value) need sound-based rules (`ch`↔`k`, `ture`↔`cher`, `sh`↔`c`) that
  the 63 training pairs didn't teach. More training pairs for `--learn` are the intended fix in
  your design.
