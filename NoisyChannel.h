// NoisyChannel.h - re-ranks the pipeline's final suggestions by how likely the typo is.
//
// The pipeline finds the right word almost always but often puts it second. This ranks each
// candidate by adding up (weights: [NoisyChannelConstants] in parameters.ini; each has a second part, ...Far, that counts
// more the further the typo is from every candidate)
//   - how likely these slips are when groups of letters count as one slip (SlipPatterns.h)
//   - how likely people are to make exactly these slips: config/editCosts_<lang>.txt has a cost for
//     every letter left out, added, changed or swapped, given the letter next to it. The costs are
//     counted from real typos by tools/train_ranker.py. The cheapest way from the candidate to the
//     typo is used.
//   - how common the word is (dictionary frequency, 0-10)
//   - the pipeline's own score, and whether the first and last letters match and the length differs
// learn() adds the user's own corrections: every slip the user makes gets cheaper for every word, so
// after "bery" -> "very" and "bisit" -> "visit", "b" for "v" is expected. A slip's rate is
//   (general rate * PersonalPrior + times this user made it) / (PersonalPrior + times they could have)
// so a single odd correction changes little. A pattern seen in two different corrections ("f" for "ph")
// also proposes words the pipeline missed: proposals("fase") has "phase". Kept in memory: the host replays corrections at start.
// Without the cost file, or with Enabled = 0, the pipeline's order is kept.
#ifndef __NOISYCHANNEL_H__
#define __NOISYCHANNEL_H__

#include "TypeDefs.h"
#include "SlipPatterns.h"
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace SpellChecker
{
	class NoisyChannel
	{
	public:
		enum Input { PATTERN, EDIT, FREQUENCY, SCORE, FIRST_LETTER, LAST_LETTER, LENGTH, IN_PIPELINE, INPUTS };	// tools/train_slips.cpp has the same
		static const char *const NAMES[INPUTS];        // in parameters.ini
		struct Weights { double near[INPUTS] = {}, far[INPUTS] = {}, personalPrior = 0; bool enabled = false; };

		NoisyChannel() : _loaded(false) {}
		bool load(const std::string &path);           // false: no usable file, rank() does nothing
		void setWeights(const Weights &w) { _w = w; }
		// candidates that the pipeline did not have come with score 0; without `patterns` single slips are all there is
		void rank(const std::string &typo, std::vector<ds_pair> &candidates,
		          const std::function<double(const std::string &)> &frequency, const SlipPatterns &patterns) const;
		bool enabled() const { return _loaded && _w.enabled; }
		double editCost(const std::string &word, const std::string &typo) const { return align(word, typo, true, nullptr); }
		// the user corrected `typo` to `word`; a new choice for the same typo replaces the old one
		void learn(const std::string &typo, const std::string &word);
		// `typo` with each learned pattern undone, one place at a time (the caller keeps the real words),
		// and the cost of that pattern as a single slip: "f" for "ph" is one habit, not two mistakes
		std::map<std::string, double> proposals(const std::string &typo) const;

	private:
		enum { LEFT_OUT, ADDED, CHANGED, SWAPPED, KINDS };
		static const int LETTERS = 27;                 // 0 = start of the word, 1-26 = a-z
		static int index(int kind, int a, int b) { return (kind * LETTERS + a) * LETTERS + b; }
		double cost(int slip, bool personal) const;
		double align(const std::string &word, const std::string &typo, bool personal, std::vector<int> *slips) const;
		void count(const std::string &typo, const std::string &word, int by);

		Weights _w;
		bool _loaded;
		std::vector<double> _cost;
		std::map<std::string, std::string> _corrections;	// this user's: typo -> word
		std::map<std::pair<std::string, std::string>, int> _patterns;	// (typed, meant) -> number of corrections
		std::vector<int> _made, _chances;				// per slip; empty until something is learned
	};
}
#endif
