// NoisyChannel.cpp - see NoisyChannel.h
#include "NoisyChannel.h"

#include <algorithm>
#include <cmath>
#include <fstream>

namespace SpellChecker
{
	namespace {
		int letter(char c) { return (c >= 'a' && c <= 'z') ? c - 'a' + 1 : 0; }
		bool plain(const std::string &s)
		{
			return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return letter(c) != 0; });
		}
	}

	// one cost per line: "<d|i|s|t> <letter or ^> <letter> <cost>"; # starts a comment line
	bool NoisyChannel::load(const std::string &path)
	{
		_loaded = false;
		std::ifstream is(path.c_str());
		if (!is.good()) return false;
		_cost.assign(KINDS * LETTERS * LETTERS, 12.0);
		const std::string kinds = "dist";
		const int kindOf[] = { LEFT_OUT, ADDED, CHANGED, SWAPPED };
		std::string kind, a, b, comment;
		double value;
		size_t read = 0;
		while (is >> kind) {
			if (kind[0] == '#') { std::getline(is, comment); continue; }
			if (!(is >> a >> b >> value)) return false;
			size_t k = kinds.find(kind);
			if (kind.size() != 1 || k == std::string::npos || !plain(b) || !(a == "^" || plain(a)) || !(value >= 0)) return false;
			_cost[(kindOf[k] * LETTERS + letter(a[0])) * LETTERS + letter(b[0])] = value;
			++read;
		}
		return _loaded = read > 0;
	}

	double NoisyChannel::cost(int slip, bool personal) const
	{
		const double general = _cost[slip];
		if (!personal || _chances.empty() || _w.personalPrior <= 0 || _chances[slip] == 0) return general;
		const double rate = (std::exp(-general) * _w.personalPrior + _made[slip]) / (_w.personalPrior + _chances[slip]);
		return -std::log(std::min(rate, 0.9));
	}

	// cost of the cheapest way to turn `word` into `typo`; `slips` gets the slips on that way
	double NoisyChannel::align(const std::string &word, const std::string &typo, bool personal, std::vector<int> *slips) const
	{
		struct Step { double cost; int slip, di, dj; };
		const size_t n = word.size(), m = typo.size();
		std::vector<Step> d((n + 1) * (m + 1), Step{ 0, -1, 0, 0 });
		auto at = [&](size_t i, size_t j) -> Step & { return d[i * (m + 1) + j]; };
		for (size_t i = 0; i <= n; ++i)
			for (size_t j = 0; j <= m; ++j) {
				if (i == 0 && j == 0) continue;
				Step best = { HUGE_VAL, -1, 0, 0 };
				auto way = [&](int di, int dj, int slip) {
					double c = at(i - di, j - dj).cost + (slip < 0 ? 0 : cost(slip, personal));
					if (c < best.cost) best = Step{ c, slip, di, dj };
				};
				const int before = i > 1 ? letter(word[i - 2]) : 0, w = i ? letter(word[i - 1]) : 0, t = j ? letter(typo[j - 1]) : 0;
				if (i && j) way(1, 1, w == t ? -1 : index(CHANGED, w, t));
				if (i > 1 && j > 1 && w != before && w == letter(typo[j - 2]) && before == t) way(2, 2, index(SWAPPED, before, w));
				if (i) way(1, 0, index(LEFT_OUT, before, w));
				if (j) way(0, 1, index(ADDED, w, t));
				at(i, j) = best;
			}
		if (slips)
			for (size_t i = n, j = m; i || j; ) {
				const Step &s = at(i, j);
				if (s.slip >= 0) slips->push_back(s.slip);
				i -= s.di; j -= s.dj;
			}
		return at(n, m).cost;
	}

	void NoisyChannel::learn(const std::string &typo, const std::string &word)
	{
		if (!_loaded || !plain(typo) || !plain(word) || typo == word) return;
		std::vector<int> slips;
		align(word, typo, false, &slips);
		std::map<std::string, std::string>::iterator old = _corrections.find(typo);
		if (old != _corrections.end()) {
			if (old->second == word) return;           // the same correction again is no new evidence
			count(typo, old->second, -1);
			_corrections.erase(old);
		}
		// "teh" -> "however" is a change of mind, not a slip
		if (slips.size() > 3 || slips.size() * 2 > word.size()) return;
		count(typo, word, 1);
		_corrections[typo] = word;
	}

	void NoisyChannel::count(const std::string &typo, const std::string &word, int by)
	{
		if (_chances.empty()) { _made.assign(_cost.size(), 0); _chances.assign(_cost.size(), 0); }
		std::vector<int> slips;
		align(word, typo, false, &slips);
		for (int s : slips) _made[s] += by;

		// the pattern: what is left without the common beginning and end, "elefant"/"elephant" -> "f"/"ph"
		size_t start = 0, end = 0;
		const size_t shorter = std::min(typo.size(), word.size());
		while (start < shorter && typo[start] == word[start]) ++start;
		while (end < shorter - start && typo[typo.size() - 1 - end] == word[word.size() - 1 - end]) ++end;
		if (typo.size() == start + end || word.size() == start + end) {	// a letter only added or left out: keep a neighbour
			if (start) --start; else if (end) --end;
		}
		const std::string typed = typo.substr(start, typo.size() - start - end), meant = word.substr(start, word.size() - start - end);
		if (!typed.empty() && typed.size() <= 3 && meant.size() <= 3) _patterns[std::make_pair(typed, meant)] += by;
		// every letter of the word was a chance to change it or add one after it (also before the first),
		// every pair of neighbours a chance to leave one out or swap them
		int before = 0;
		for (size_t i = 0; i <= word.size(); ++i) {
			const int w = i ? letter(word[i - 1]) : 0;
			for (int x = 1; x < LETTERS; ++x) { _chances[index(CHANGED, w, x)] += by; _chances[index(ADDED, w, x)] += by; }
			if (i) { _chances[index(LEFT_OUT, before, w)] += by; _chances[index(SWAPPED, before, w)] += by; }
			before = w;
		}
	}

	std::map<std::string, double> NoisyChannel::proposals(const std::string &typo) const
	{
		std::map<std::string, double> out;
		if (!_loaded || !_w.enabled || _w.personalPrior <= 0) return out;
		for (const auto &p : _patterns) {
			if (p.second < 2) continue;
			const std::string &typed = p.first.first, &meant = p.first.second;
			if (typo.find(typed) == std::string::npos) continue;
			int chances = 0;                           // corrected words where the user could have done this
			for (const auto &c : _corrections) chances += c.second.find(meant) != std::string::npos;
			const double cost = -std::log(p.second / (_w.personalPrior + std::max(chances, p.second)));
			for (size_t at = typo.find(typed); at != std::string::npos; at = typo.find(typed, at + 1))
			{
				const std::string word = typo.substr(0, at) + meant + typo.substr(at + typed.size());
				const auto known = out.emplace(word, cost).first;
				known->second = std::min(known->second, cost);
			}
		}
		return out;
	}

	const char *const NoisyChannel::NAMES[INPUTS] = { "PatternWeight", "EditWeight", "FreqWeight", "ScoreWeight", "FirstLetter", "LastLetter", "LengthDifference", "InPipeline" };

	void NoisyChannel::rank(const std::string &typo, std::vector<ds_pair> &candidates,
	                        const std::function<double(const std::string &)> &frequency, const SlipPatterns &patterns) const
	{
		if (!enabled() || candidates.size() < 2 || !plain(typo)) return;
		double top = 0;
		for (const ds_pair &c : candidates) {
			if (!plain(c.second)) return;              // e.g. a learned "a lot": not a slip of single letters
			top = std::max(top, (double)c.first);
		}
		if (top <= 0) return;
		const std::map<std::string, double> habits = proposals(typo);
		std::vector<std::string> words;
		for (const ds_pair &c : candidates) words.push_back(c.second);
		std::vector<double> costs = patterns.costs(words, typo), total;
		std::vector<std::vector<double>> inputs;
		double least = 60;
		for (size_t i = 0; i < words.size(); ++i) {
			const std::string &w = words[i];
			const double general = align(w, typo, false, nullptr);
			double edit = _chances.empty() ? general : editCost(w, typo);
			if (costs.empty() || costs[i] > 1e8) costs[i] = general;
			costs[i] = std::max(0.0, costs[i] - std::max(0.0, general - edit));	// what this user often does is cheaper here too
			const auto habit = habits.find(w);
			if (habit != habits.end()) { edit = std::min(edit, habit->second); costs[i] = std::min(costs[i], habit->second); }
			costs[i] = std::min(costs[i], 60.0);
			least = std::min(least, costs[i]);
			inputs.push_back({ -costs[i], -edit, frequency(w), candidates[i].first / top, double(w[0] == typo[0]), double(w.back() == typo.back()),
				(double)w.size() - (double)typo.size(), double(candidates[i].first > 0) });
		}
		const double far = std::min(1.0, least / 20);      // the same in tools/train_slips.cpp
		for (const std::vector<double> &x : inputs) {
			double sum = 0;
			for (int k = 0; k < INPUTS; ++k) sum += x[k] * (_w.near[k] + far * _w.far[k]);
			total.push_back(sum);
		}
		const double best = *std::max_element(total.begin(), total.end());
		// totals are log-likelihoods: shown as 100 for the best and falling with distance from it
		for (size_t i = 0; i < candidates.size(); ++i) candidates[i].first = 100 * std::exp((total[i] - best) / 4);
		std::stable_sort(candidates.begin(), candidates.end(), [](const ds_pair &a, const ds_pair &b) { return a.first > b.first; });
	}
}
