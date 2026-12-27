# Third-party data

The MIT license in [LICENSE](LICENSE) covers Fonetik's code. Borrowed code in the 2009 version (edit distance by Zvika Ben-Haim, a reader-writer lock,
an ini file reader, a Viterbi example, Double Metaphone) was removed or written anew before Fonetik became public. The files below were made from
the work of others. Raw data whose owner states no license is not in this repository: `tools/get_data.py` downloads it from its source.

| File | Made from | Terms of the source |
|---|---|---|
| `tools/modern_words_en.txt`, `everyday_words_en.txt`, `british_words_en.txt`, `typo_words_en.txt`, `not_words_en.txt` | single words, picked by hand with the help of the sources below | see below |
| `tools/edit_costs_en.txt` | counts of letter slips in the [GitHub Typo Corpus](https://github.com/mhagiwara/github-typo-corpus) (Hagiwara and Mita) | each text follows the license of the project it came from; no text or word pairs are included here |
| `tools/slip_patterns_en.txt` | counts of letter-group slips in the same corpus and in the misspelling lists of Birkbeck and Holbrook (collected by Roger Mitton), GNU Aspell and Wikipedia | no license confirmed for the lists; no word pairs are included here |
| `tools/context_model_en.txt` | numeric weights trained on the GitHub Typo Corpus and Tatoeba sentences, and a hand-written list of common mix-ups | as above; no text or word pairs of the corpus are included |

Downloaded, not included:

| File | Origin | Terms |
|---|---|---|
| `count_1w.txt`, `count_2w.txt` | [norvig.com/ngrams](https://norvig.com/ngrams/), derived from the Google Web Trillion Word Corpus | the page gives Norvig's code under the MIT license and states nothing for the data |
| `spell-testset1.txt`, `spell-testset2.txt` | [norvig.com](https://norvig.com/spell-correct.html) | none stated |
| `eng_sentences.tsv.bz2` | sentences by the contributors of [Tatoeba](https://tatoeba.org) | CC BY 2.0 FR |

The dictionary is built from the word list of your system; on macOS that is Webster's Second International (1934).

`MetaphoneIndex` and `MetaphoneBuilder` (2009) are kept for history. They are not built: they need the Double Metaphone code of Lawrence
Philips, which is not in this repository.
