// SlipPatterns.h - finds the words a misspelling can stand for when it is written by sound: "sertenty", "fisix".
//
// NoisyChannel knows slips of one letter. Here a slip replaces up to three letters by up to three others ("ph" -> "f",
// "^kn" -> "^n"; ^ and $ are the beginning and end of the word), with a cost counted from real misspellings by
// tools/train_slips.cpp: config/slipPatterns_<lang>.txt, one "<meant> <typed> <cost>" per line; "-" = nothing.
// A single letter left out, added ("- x") or changed always has a cost there; letters that stay cost nothing.
//   cost(word, typo)   the cheapest way from the word to the typo
//   search(typo, n, known)   up to n words of the dictionary with the best cost - frequency * FREQUENCY that are not much
//                      worse than the best one or the best of the words `known` already. It walks the dictionary as a
//                      tree, so that words with the same beginning share the work
#ifndef __SLIP_PATTERNS_H__
#define __SLIP_PATTERNS_H__

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace SpellChecker
{
	class SlipPatterns
	{
	public:
		static constexpr float WITHIN = 8;                     // "not much worse" in search()
		static const int LONGEST = 3;                          // letters of a pattern, with ^ and $
		struct Found { std::string word; double cost; };

		bool load(const std::string &path);                    // false: no usable file, search() finds nothing
		bool loaded() const { return !_byTyped.empty(); }
		void clear();
		void add(const std::string &meant, const std::string &typed, double cost);
		void setWords(const std::vector<std::pair<std::string, double>> &words);	// sorted, with frequencies 0-10
		double cost(const std::string &word, const std::string &typo) const;
		std::vector<double> costs(const std::vector<std::string> &words, const std::string &typo) const;	// 1e9 where there is none
		std::vector<Found> search(const std::string &typo, size_t n, const std::vector<std::pair<std::string, double>> &known) const;	// with frequencies

	private:
		static const int CODES = 1 << 15;                      // three times five bits; ^ = 27, $ = 28
		static int letter(char c) { return c >= 'a' && c <= 'z' ? c - 'a' + 1 : c == '^' ? 27 : c == '$' ? 28 : 0; }
		static int code(const char *s, int length);
		struct Use { int start, end; float cost; };            // a pattern that fits the typo there
		struct Fits { std::vector<int> first; std::vector<Use> uses; };	// uses[first[c]] to uses[first[c + 1]]: meant side c
		struct Node { char c; bool isWord; float frequency, most; int child, sibling; };	// most: the highest frequency from here on

		double cost(const std::string &word, const std::string &t, const Fits &f) const;
		Fits fits(const std::string &typo) const;
		void finish(char c, const std::vector<float> &before, const std::string &t, std::vector<float> &row) const;	// c stays, or letters are added
		void step(const std::vector<float> *rows, int depth, const char *path, const Fits &f, int m, std::vector<float> &row, const float *least, float bound) const;

		struct Pattern { int meant; float cost; };
		std::vector<std::vector<Pattern>> _byTyped;            // [code of typed]
		float _added[32];                                      // cost of adding a letter
		std::vector<Node> _tree;                               // [0] = root
	};
}
#endif
