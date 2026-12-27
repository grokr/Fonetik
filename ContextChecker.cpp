// ContextChecker.cpp - see ContextChecker.h
#include "ContextChecker.h"
#include "AutoFix.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <sstream>

namespace SpellChecker
{
	namespace {
		const double MIN_FREQUENCY = 4.0;          // of a suggested word; the same in tools/train_context.py
		const size_t INPUTS = 23;                  // and again for words that differ only by an ending, and for standard mix-ups

		bool isBreak(const std::string &w) { return w == "." || w == "*"; }
	}

	bool ContextChecker::load(const std::string &counts, const std::string &model, const std::string &dictionary, const std::string &editCosts)
	{
		_loaded = false;
		_weights.clear(); _frequency.clear(); _mistaken.clear(); _pairs.clear(); _standard.clear(); _candidates.clear();
		std::ifstream data(counts.c_str(), std::ios::binary);
		char mark[4]; unsigned char size[4];
		if (!data.read(mark, 4) || std::string(mark, 4) != "FCX1" || !data.read((char *)size, 4)) return false;
		const size_t n = size[0] | size[1] << 8 | size[2] << 16 | (size_t)size[3] << 24;
		if (n > 50000000) return false;
		std::vector<unsigned char> raw(n * 4);
		_values.assign(n, 0);
		if (!data.read((char *)raw.data(), raw.size()) || !data.read((char *)_values.data(), n)) return false;
		_keys.resize(n);
		for (size_t i = 0; i < n; ++i)
			_keys[i] = raw[4 * i] | raw[4 * i + 1] << 8 | raw[4 * i + 2] << 16 | (uint32_t)raw[4 * i + 3] << 24;

		std::ifstream words(dictionary.c_str());
		std::string line;
		while (std::getline(words, line)) {
			const size_t semicolon = line.find(';');
			if (semicolon != std::string::npos) _frequency[line.substr(0, semicolon)] = atof(line.c_str() + semicolon + 1);
		}

		std::ifstream settings(model.c_str());
		while (std::getline(settings, line)) {
			std::istringstream is(line);
			std::string kind, a, b;
			double value = 0;
			is >> kind;
			if (kind == "threshold") is >> _threshold;
			else if (kind == "scale") is >> _slope >> _offset;
			else if (kind == "weights") while (is >> value) _weights.push_back(value);
			else if (kind == "standard" && is >> a >> b) _standard.insert(std::make_pair(a, b));
			else if (kind == "pair" && is >> a >> b >> value) _pairs[std::make_pair(a, b)] = (int)value;
			else if (kind == "word" && is >> a >> value) _mistaken[a] = value;
		}
		return _loaded = n > 0 && !_frequency.empty() && _weights.size() == 3 * INPUTS && _slips.load(editCosts);
	}

	double ContextChecker::count(const std::string &key) const
	{
		const uint32_t h = crc32(key);
		const std::vector<uint32_t>::const_iterator it = std::lower_bound(_keys.begin(), _keys.end(), h);
		return it != _keys.end() && *it == h ? std::pow(2.0, _values[it - _keys.begin()] / 8.0) : 0;
	}

	// this word's share of all words on the web
	double ContextChecker::share(const std::string &word) const
	{
		return std::pow(10.0, _slope * _frequency.at(word) + _offset);
	}

	double ContextChecker::habit(const std::string &typed, const std::string &meant) const
	{
		const auto it = _pairs.find(std::make_pair(typed, meant));
		return it == _pairs.end() ? 0 : std::log(1.0 + it->second);
	}

	const ContextChecker::Candidates &ContextChecker::candidates(const std::string &w)
	{
		const auto known = _candidates.find(w);
		if (known != _candidates.end()) return known->second;
		std::set<std::string> near;
		auto add = [&](const std::string &c) {
			const auto it = _frequency.find(c);
			if (c.size() > 1 && c != w && it != _frequency.end() && it->second >= MIN_FREQUENCY) near.insert(c);
		};
		for (size_t i = 0; i <= w.size(); ++i) {
			for (char x = 'a'; x <= 'z'; ++x) {
				add(w.substr(0, i) + x + w.substr(i));
				if (i < w.size()) add(w.substr(0, i) + x + w.substr(i + 1));
			}
			if (i < w.size()) add(w.substr(0, i) + w.substr(i + 1));
			if (i + 1 < w.size()) add(w.substr(0, i) + w[i + 1] + w[i] + w.substr(i + 2));
		}
		// their/there: two slips apart, but often mixed up
		for (auto it = _standard.lower_bound(std::make_pair(w, std::string())); it != _standard.end() && it->first == w; ++it)
			if (_frequency.count(it->second)) near.insert(it->second);
		Candidates &out = _candidates[w];
		for (const std::string &c : near) out.push_back(std::make_pair(c, _slips.editCost(c, w)));
		return out;
	}

	std::vector<double> ContextChecker::inputs(const std::string &l2, const std::string &l1, const std::string &w, const std::string &r1,
	                                           const std::string &r2, const std::string &c, double slip) const
	{
		const double pc = share(c), pw = share(w);
		std::vector<double> f = { 1.0, std::log(pc / pw), slip };
		auto pair = [&](const char *kind, const std::string &x, const std::string &other, bool before) {
			return count(before ? kind + other + " " + x : kind + x + " " + other);
		};
		for (int before = 1; before >= 0; --before) {              // pairs on the web
			const std::string &other = before ? l1 : r1;
			if (isBreak(other) || other.find('\'') != std::string::npos) { f.push_back(0); f.push_back(0); continue; }
			const double a = pair("w ", c, other, before), b = pair("w ", w, other, before);
			f.push_back(std::log((a + 1e8 * pc + 2e4) / (b + 1e8 * pw + 2e4)));
			f.push_back(std::log(1 + b / 1e5));
		}
		for (int before = 1; before >= 0; --before) {              // pairs in sentences
			const std::string &other = before ? l1 : r1;
			if (other == "*") { f.push_back(0); f.push_back(0); continue; }
			const double a = pair("t ", c, other, before), b = pair("t ", w, other, before);
			f.push_back(std::log((a + .5 + 50 * pc) / (b + .5 + 50 * pw)));
			f.push_back(std::log(1 + b));
		}
		double middle = 0;
		auto triple = [&](const std::string &before, const std::string &after, const std::string &x, const std::string &y, bool isMiddle) {
			if (x == "*" || y == "*") { f.push_back(0); return; }
			const double a = count("t " + before + c + after), b = count("t " + before + w + after);
			f.push_back(std::log((a + .5) / (b + .5)));
			if (isMiddle) middle = b;
		};
		triple(l2 + " " + l1 + " ", "", l2, l1, false);
		triple(l1 + " ", " " + r1, l1, r1, true);
		triple("", " " + r1 + " " + r2, r1, r2, false);
		f.push_back(isBreak(l1)); f.push_back(isBreak(r1)); f.push_back((double)w.size());
		f.push_back(habit(w, c)); f.push_back(habit(c, w));
		const auto mistaken = _mistaken.find(w);
		f.push_back(mistaken == _mistaken.end() ? std::log(.5 / 20) : mistaken->second);
		f.push_back(_standard.count(std::make_pair(w, c)) ? 1 : 0);
		f.push_back(_frequency.at(w));
		f.push_back(std::log(1 + middle));
		return f;
	}

	std::vector<ContextChecker::Issue> ContextChecker::check(const std::vector<std::string> &words, double caution)
	{
		std::vector<Issue> issues;
		if (!_loaded) return issues;
		std::vector<std::string> low = words;
		for (std::string &w : low) for (char &c : w) c = (char)tolower((unsigned char)c);
		const std::string stop = ".";
		auto at = [&](long i) -> const std::string & { return i >= 0 && i < (long)low.size() ? low[i] : stop; };
		for (long i = 0; i < (long)words.size(); ++i) {
			const std::string &w = words[i];
			if (w.size() < 2 || w.size() > 40 || !_frequency.count(w)) continue;	// a capital: not found
			Issue issue; issue.position = i;
			for (const auto &c : candidates(w)) {
				const std::vector<double> f = inputs(at(i - 2), at(i - 1), w, at(i + 1), at(i + 2), c.first, c.second);
				const bool isEnding = differByEnding(w, c.first), isStandard = _standard.count(std::make_pair(w, c.first)) != 0;
				double score = 0;
				for (size_t k = 0; k < INPUTS; ++k) score += f[k] * (_weights[k] + (isEnding ? _weights[INPUTS + k] : 0) + (isStandard ? _weights[2 * INPUTS + k] : 0));
				issue.fixes.push_back(Fix{ c.first, score });
			}
			std::sort(issue.fixes.begin(), issue.fixes.end(), [](const Fix &a, const Fix &b) { return a.score > b.score; });
			if (issue.fixes.empty() || !(issue.fixes[0].score > _threshold + caution)) continue;
			// more choices only if they are not far behind
			size_t keep = 1;
			while (keep < issue.fixes.size() && keep < 5 && issue.fixes[keep].score > issue.fixes[0].score - 4) ++keep;
			issue.fixes.resize(keep);
			issues.push_back(issue);
		}
		return issues;
	}

	std::vector<std::string> ContextChecker::split(const std::string &text)
	{
		std::vector<std::string> out(1, ".");
		auto stop = [&] { if (out.back() != ".") out.push_back("."); };
		std::istringstream is(text);
		std::string raw;
		while (is >> raw) {
			size_t a = 0, b = raw.size();
			while (a < b && (unsigned char)raw[a] < 128 && !isalnum((unsigned char)raw[a])) ++a;
			while (b > a && (unsigned char)raw[b - 1] < 128 && !isalnum((unsigned char)raw[b - 1])) --b;
			std::string core = raw.substr(a, b - a);
			if (core.empty()) { stop(); continue; }
			if (std::string("(\"[").find(raw[0]) != std::string::npos) stop();
			size_t quotes = 0; bool plain = isalpha((unsigned char)core[0]) != 0;
			for (size_t i = 1; i < core.size(); ++i) {
				if (core[i] == '\'') ++quotes;
				else if (!islower((unsigned char)core[i])) plain = false;
			}
			if (!plain || quotes > 1) core = "*";
			else if (out.back() == "." || core.size() == 1) core[0] = (char)tolower((unsigned char)core[0]);
			out.push_back(core);
			if (std::string(".,;:!?)\"]").find(raw.back()) != std::string::npos) out.push_back(".");
		}
		stop();
		return out;
	}
}
