# Fonetik: 2026 port to modern C++

The project was called Spellr until December 2026, and this document uses that name for the 2009 code.

The 2009 code was a Visual Studio 2008 (ANSI, 32-bit) DLL. This port builds it with a current
compiler as C++17 (tested with Apple Clang 21 on macOS arm64), adds a command-line front end, and
rebuilds the data files the repository did not include.

The original source is kept as it was wherever possible: 196 lines changed across 27 files,
CRLF line endings preserved. The untouched original is in the
[Spellr-09](https://github.com/grokr/Spellr-09) repository (private).

## Build and run

```bash
make                                   # or: cmake -B build && cmake --build build
python3 tools/build_data.py            # creates ./data from /usr/share/dict/words
./build/fonetik fonetik recieve         # suggestions for each word
./build/fonetik --learn data/tests/train_pairs.txt   # learn rules from "misspelled,fixed" pairs
./build/fonetik --benchmark             # the original benchmark harness, report in data/output/
```

Options: `--home DIR` (data folder, default `$SPELLR_HOME` or `./data`), `--top N`, and
`--algorithms SEQ` to override the pipeline, for example
`"LettersMappingRulesList:SyntacticSimilarity;DictionaryIndex:SyntacticSimilarity"`.

Each run writes benchmark files to `data/output/`, because the original speller builds its
benchmark harness in its constructor (it was compiled with `BENCHMARK_TESTING_MODE`).

## What the port changed

| Change | Files |
|---|---|
| `<TCHAR.H>`, `_T()`, `TYPODLL_API` replaced by `Platform.h` (ANSI build, so `_TCHAR` = `char`) | Platform.h, data_types.h, DllCommunication.h |
| Missing `typename` in templates (MSVC accepted it); iterators now `auto` | ContainersManipulators.h, IOManipulators.h |
| `ctime_s`, `localtime_s`, `_itoa_s`, `bind2nd` replaced by standard calls | Timer.h, TestSpellerBenchmark.cpp |
| Windows paths (`"\\config\\dict_"`) wrapped in `SPELLR_PATH()`, converted to `/` off Windows | Constants.h, TestsConstants.h, TestSpellerBenchmark.cpp |
| **64-bit bug:** `abs(s1.length() - s2.length())` worked on 32-bit Windows by wrap-around; it now subtracts as `int` | SyntacticSimilarity, LettersMappingRules, LetterSetSimilarity, NGramSimilarity |
| Functions that fell off the end without `return` (undefined behaviour that optimized clang can turn into a crash) | DictionaryIndex.h, WordsMappingRules.h, IOManipulators.h, SimpleStringMatching.cpp |
| Temporary bound to a non-const reference (an MSVC extension) | LettersMappingRules.cpp |
| `it != v.end(), i < v.size()` (comma operator ignored the first test) changed to `&&` | NGramIndex.cpp |
| Default arguments repeated on a constructor definition | LetterSetIndex.cpp |
| `[ALG_CONSTANTS]` changed to `[ALG_CONSTANTS_SECTION]` (undeclared name) | SpellerTrainer.cpp |
| WordNet made optional (`-DSPELLR_WITH_WORDNET`); off by default | WordNetAPIHandler.h, WordNetApiHandler.cpp |
| Unused `ReadFile::read_utf8_file` wrote wide characters into a `std::string` buffer; it now reads bytes safely | IOManipulators.h |
| Blank lines in `wordsMapping_*.txt` created an empty entry that corrupted the file on save | WordMappingRules.cpp |
| The ini loader now prints which ini file is missing (in December 2026 the loader was written anew; the 2009 one was adapted from a forum post) | IniFileHandler.h |
| `#include "IniFilehandler.h"` case fixed (Linux file systems are case-sensitive) | IniFileHandler.cpp |

Build defines: `_DOUBLE` and `BENCHMARK_TESTING_MODE`. `_DOUBLE` must have been set in the
original project. Without it, scores are `int`, and weights such as `SameSizeWeight = 0.03` or
`cur_sim/D_HUNDRED` truncate to 0. `SyntacticSpellerImp` only compiles with `BENCHMARK_TESTING_MODE`.

Not built: `dllmain.cpp` (Windows entry point), `TestSpellerImp.cpp` (needs the missing
`SpellerImp.h` and `Paths.h`), `MetaphoneIndex/Builder` (need the missing third-party
`metaphone_std.h`), `DeprecatedSyntacticSimilarity.cpp` and `LetterSetBuilder1.cpp` (older
drafts that use removed members).

## What was missing and had to be reconstructed

The GitHub download contains only part of the project.

**Headers**, rebuilt from how they are used: `IAbstractProduct.h`, `Log.h`, `LogConstants.h`,
`StringManipulators.h`, `DllExports.h`, and `SimplePipeBuilder.h` (`SimplePipeBuilder` was the
earlier name of `Application`).

**Data and configuration**, rebuilt by `tools/build_data.py` and `tools/data_template/`:

| File | Format (from its loader) | Source in the port |
|---|---|---|
| `config/dict_en.txt` | `word;frequency`, sorted | `/usr/share/dict/words` (Webster's 2nd, 1934, no frequencies) plus `tools/common_words_en.txt`, boosted |
| `config/3gram_freq2_en.txt` | `ngram count`, `#` = word boundary | counted from the dictionary |
| `config/lettersSetIndex_en.txt` | `sortedletters:n n` (n = dictionary line) | generated |
| `config/KeysMapping_en.txt` | `key neighbours` | QWERTY adjacency (the original comment says Dvorak was the default) |
| `config/LettersMapping_en.txt` | `from to,count;to,count;` | **learned** with `--learn` |
| `config/wordsMapping_en.txt` | `misspelled fix1,fix2` | **learned** with `--learn` |
| `ini/*.ini`, `users/default.ini` | ini, `key = value`; the parser does not allow comment lines | written for the port |

**Parameters** (`ini/parameters.ini`): the values for `DictionaryIndexConstants` are the ones
written in the source comments (`//0.03` and so on). All others were chosen for the port and are
the main reason the results below may differ from what you measured in 2009.

## Results with the reconstructed data

The test set has 55 misspellings in `data/tests/`, including the examples from your code comments
(`ecspresif`, `litereche`, `aksplorertin`…). The training pairs in `train_pairs.txt` are
different words.

| Run | 1st | Top 5 | Top 10 | Found | Time |
|---|---|---|---|---|---|
| Dyslectics pipeline, before `--learn` | 21% | 41% | 52% | 67% | 1.6 s |
| After `--learn` (41 letter rules, 63 word mappings) | 21% | 41% | 52% | 67% | 1.6 s |

The learned rules do fire. `kwestion` gets `question` at score 100 through the learned rule
`#kwe → #que`. But the final re-ranking in `DictionaryIndex::adjustWeight` decides the order.

## Things noticed in the original code (left as they were)

- **The per-user learning loop is unfinished in this snapshot.** `SpellerTrainer::run` increments
  the winning algorithm's rating, but `run` is only called from commented-out code.
  `Application::saveStatisticsAnalizer` and `analizeSession` are `TBD` stubs, so ratings are never
  saved or used to reorder the pipeline. `run` also never updates `WinnerSimilarity`, so the
  "winner" is the last algorithm with any result.
- `DictionaryIndex::adjustWeight`: the size penalty `cur_sim -= cur_sim*diff*weight` uses a signed
  `diff`, so candidates *shorter* than the misspelling get a bonus. The `if (diff > 50)` guard
  next to it suggests an absolute difference was intended.
- `SyntacticSimilarity` keeps `_first/_middle/_ending_part_score` in member variables that are
  never reset between comparisons, so each score depends on the comparisons made before it.
  Transpositions (`ie`/`ei`) get no credit.
- `DictionaryIndex::getEndIndex` stops one word early, so `find()` misses the alphabetically last
  word for each starting letter.
- `DictionaryIndex::save_dictionary` prefixes `INSTALL_DIR` to a path that already contains it.
- `Constants.h` stores `—` in UTF-8 (3 bytes) inside punctuation sets that are compared byte by byte.
