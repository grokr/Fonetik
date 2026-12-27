// ContextChecker.h - finds real words used wrongly, from the words around them: "remove it form the list".
//
// For a dictionary word and every frequent word one slip away or often mixed up with it, a logistic model compares how well each fits
// between its two neighbours on either side. It uses word pairs and triples counted on the web and in everyday
// sentences, how likely the slip is (NoisyChannel), and how often people mix up these two words. The word is
// reported when another one is clearly better. tools/train_context.py trains the model and describes the inputs;
// inputs() here must compute exactly the same numbers (make context-test compares them).
//   config/contextCounts_<lang>.bin   "FCX1", n, n sorted CRC-32 of "w a b" / "t a b" / "t a b c", n bytes: 8*log2(count)
//   config/contextModel_<lang>.txt    threshold, weights and known mix-ups
// Without these files nothing is reported.
#ifndef __CONTEXT_CHECKER_H__
#define __CONTEXT_CHECKER_H__

#include "NoisyChannel.h"

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace SpellChecker
{
	class ContextChecker
	{
	public:
		struct Fix { std::string word; double score; };            // score: log-odds that this word was meant
		struct Issue { size_t position; std::vector<Fix> fixes; }; // best first

		ContextChecker() : _loaded(false), _threshold(0), _slope(0), _offset(0) {}
		bool load(const std::string &counts, const std::string &model, const std::string &dictionary, const std::string &editCosts);
		// `words` in order, lower case; "." = start, end or break; "*" = not a plain word; a capitalized word is a
		// name and only serves as a neighbour. `caution` raises the threshold (0 = as trained).
		std::vector<Issue> check(const std::vector<std::string> &words, double caution = 0);
		double threshold() const { return _threshold; }
		// splits English text into such words
		static std::vector<std::string> split(const std::string &text);

	private:
		typedef std::vector<std::pair<std::string, double>> Candidates;	// word, cost of the slip
		double count(const std::string &key) const;
		double share(const std::string &word) const;
		double habit(const std::string &typed, const std::string &meant) const;
		const Candidates &candidates(const std::string &word);
		std::vector<double> inputs(const std::string &l2, const std::string &l1, const std::string &w, const std::string &r1,
		                           const std::string &r2, const std::string &c, double slip) const;

		bool _loaded;
		double _threshold, _slope, _offset;
		NoisyChannel _slips;
		std::vector<double> _weights;
		std::vector<uint32_t> _keys;
		std::vector<unsigned char> _values;
		std::unordered_map<std::string, double> _frequency, _mistaken;
		std::map<std::pair<std::string, std::string>, int> _pairs;
		std::set<std::pair<std::string, std::string>> _standard;
		std::unordered_map<std::string, Candidates> _candidates;	// remembered per word
	};
}
#endif
