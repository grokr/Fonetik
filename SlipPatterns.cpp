// SlipPatterns.cpp - see SlipPatterns.h
#include "SlipPatterns.h"

#include <algorithm>
#include <fstream>

namespace SpellChecker
{
	namespace {
		const float NEVER = 1e9f;
		const double FREQUENCY = 1.2;                          // what one step of frequency is worth in the search
		const float WIDEST = 30;                               // no word is found beyond this cost - frequency
		bool plain(const std::string &s)
		{
			return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return c >= 'a' && c <= 'z'; });
		}
	}

	int SlipPatterns::code(const char *s, int length)
	{
		int c = 0;
		for (int i = 0; i < length; ++i) c = c << 5 | letter(s[i]);
		return c;
	}

	void SlipPatterns::clear() { _byTyped.clear(); }

	void SlipPatterns::add(const std::string &meant, const std::string &typed, double cost)
	{
		if (_byTyped.empty()) { _byTyped.resize(CODES); std::fill(_added, _added + 32, NEVER); }
		if (meant.empty()) { if (typed.size() == 1) _added[letter(typed[0])] = (float)cost; return; }
		const Pattern p = { code(meant.data(), (int)meant.size()), (float)cost };
		_byTyped[code(typed.data(), (int)typed.size())].push_back(p);
	}

	bool SlipPatterns::load(const std::string &path)
	{
		clear();
		std::ifstream is(path.c_str());
		std::string meant, typed, comment;
		double value;
		while (is >> meant) {
			if (meant[0] == '#') { std::getline(is, comment); continue; }
			if (!(is >> typed >> value) || !(value >= 0)) { clear(); return false; }
			if (typed == "-") typed.clear();
			if (meant == "-") meant.clear();
			if (meant.size() > (size_t)LONGEST || typed.size() > (size_t)LONGEST) { clear(); return false; }
			add(meant, typed, value);
		}
		return loaded();
	}

	void SlipPatterns::setWords(const std::vector<std::pair<std::string, double>> &words)
	{
		_tree.assign(1, Node{ 0, false, 0, 0, -1, -1 });
		std::vector<int> path(1, 0), last(1, -1);              // last[d]: the newest child of path[d]
		std::string before;
		for (const auto &w : words) {
			if (!plain(w.first) || w.first.size() > 30) continue;
			size_t same = 0;
			while (same < before.size() && same < w.first.size() && before[same] == w.first[same]) ++same;
			path.resize(same + 1); last.resize(same + 1);
			for (size_t i = same; i < w.first.size(); ++i) {
				const int id = (int)_tree.size();
				_tree.push_back(Node{ w.first[i], false, 0, 0, -1, -1 });
				if (last[i] < 0) _tree[path[i]].child = id; else _tree[last[i]].sibling = id;
				last[i] = id;
				path.push_back(id); last.push_back(-1);
			}
			_tree[path.back()].isWord = true;
			_tree[path.back()].frequency = (float)w.second;
			for (int id : path) _tree[id].most = std::max(_tree[id].most, (float)w.second);
			before = w.first;
		}
	}

	// every pattern whose typed side occurs in the typo, by the code of its meant side
	SlipPatterns::Fits SlipPatterns::fits(const std::string &typo) const
	{
		Fits f;
		const int m = (int)typo.size();
		std::vector<std::pair<int, Use>> all;
		f.first.assign(CODES + 1, 0);
		for (int end = 0; end <= m; ++end)
			for (int length = 0; length <= LONGEST && length <= end; ++length)
				for (const Pattern &p : _byTyped[code(typo.data() + end - length, length)]) {
					all.push_back(std::make_pair(p.meant, Use{ end - length, end, p.cost }));
					++f.first[p.meant + 1];
				}
		for (int c = 0; c < CODES; ++c) f.first[c + 1] += f.first[c];
		f.uses.resize(all.size());
		std::vector<int> place(f.first.begin(), f.first.end() - 1);
		for (const auto &u : all) f.uses[place[u.first]++] = u.second;
		return f;
	}

	// rows[d][j]: the cost of turning the first d letters of the word into the first j of the typo
	void SlipPatterns::step(const std::vector<float> *rows, int depth, const char *path, const Fits &f, int m, std::vector<float> &row, const float *least, float bound) const
	{
		row.assign(m + 1, NEVER);
		for (int length = 1; length <= LONGEST && length <= depth; ++length) {
			if (least && least[depth - length] >= bound) continue;
			const float *from = rows[depth - length].data();
			const int meant = code(path + depth - length, length);
			for (int k = f.first[meant], last = f.first[meant + 1]; k < last; ++k) {
				const Use &u = f.uses[k];
				const float c = from[u.start] + u.cost;
				if (c < row[u.end]) row[u.end] = c;
			}
		}
	}

	void SlipPatterns::finish(char c, const std::vector<float> &before, const std::string &t, std::vector<float> &row) const
	{
		for (size_t j = 1; j <= t.size(); ++j) {
			if (t[j - 1] == c) row[j] = std::min(row[j], before[j - 1]);
			if (c != '$') row[j] = std::min(row[j], row[j - 1] + _added[letter(t[j - 1])]);
		}
	}

	double SlipPatterns::cost(const std::string &word, const std::string &typo) const
	{
		if (!loaded() || !plain(typo)) return NEVER;
		const std::string t = "^" + typo + "$";
		return cost(word, t, fits(t));
	}

	std::vector<double> SlipPatterns::costs(const std::vector<std::string> &words, const std::string &typo) const
	{
		std::vector<double> out(words.size(), NEVER);
		if (!loaded() || !plain(typo)) return out;
		const std::string t = "^" + typo + "$";
		const Fits f = fits(t);
		for (size_t i = 0; i < words.size(); ++i) out[i] = cost(words[i], t, f);
		return out;
	}

	double SlipPatterns::cost(const std::string &word, const std::string &t, const Fits &f) const
	{
		if (!plain(word)) return NEVER;
		const std::string w = "^" + word + "$";
		const int m = (int)t.size();
		std::vector<std::vector<float>> rows(w.size() + 1);
		rows[0].assign(m + 1, NEVER); rows[0][0] = 0;
		for (int d = 1; d <= (int)w.size(); ++d) {
			step(rows.data(), d, w.data(), f, m, rows[d], nullptr, 0);
			finish(w[d - 1], rows[d - 1], t, rows[d]);
		}
		return rows[w.size()][m];
	}

	std::vector<SlipPatterns::Found> SlipPatterns::search(const std::string &typo, size_t n, const std::vector<std::pair<std::string, double>> &known) const
	{
		std::vector<Found> out;
		if (!loaded() || _tree.empty() || !plain(typo) || typo.size() > 30 || !n) return out;
		const std::string t = "^" + typo + "$";
		const Fits f = fits(t);
		const int m = (int)t.size();
		float limit = WIDEST;                                  // of cost - frequency
		for (const auto &k : known) limit = std::min(limit, (float)(cost(k.first, t, f) - FREQUENCY * k.second + WITHIN));
		std::vector<std::vector<float>> rows(34);
		std::vector<float> least(34, NEVER), final;
		char path[34] = { '^' };
		rows[0].assign(m + 1, NEVER); rows[0][0] = 0; least[0] = 0;
		step(rows.data(), 1, path, f, m, rows[1], nullptr, 0);
		finish('^', rows[0], t, rows[1]);
		least[1] = 0;
		typedef std::pair<float, int> Best;                    // cost - frequency, position in `out`
		std::vector<Best> heap;
		std::vector<std::pair<int, int>> stack;                // node, depth of the rows before it
		if (_tree[0].child >= 0) stack.push_back(std::make_pair(_tree[0].child, 1));
		while (!stack.empty()) {
			const int id = stack.back().first, depth = stack.back().second + 1;
			stack.pop_back();
			const Node &node = _tree[id];
			if (node.sibling >= 0) stack.push_back(std::make_pair(node.sibling, depth - 1));
			path[depth - 1] = node.c;
			const float bound = limit + (float)FREQUENCY * node.most;	// a dearer beginning leads to no better word
			if (std::min(least[depth - 1], std::min(least[depth - 2], depth > 2 ? least[depth - 3] : NEVER)) >= bound) continue;
			step(rows.data(), depth, path, f, m, rows[depth], least.data(), bound);
			finish(node.c, rows[depth - 1], t, rows[depth]);
			const float low = least[depth] = *std::min_element(rows[depth].begin(), rows[depth].end());
			// a pattern can still start one or two letters back
			if (std::min(low, std::min(least[depth - 1], least[depth - 2])) >= bound) continue;
			if (node.isWord) {
				path[depth] = '$';
				step(rows.data(), depth + 1, path, f, m, final, least.data(), bound);
				const float c = std::min(final[m], rows[depth][m - 1]), score = c - (float)(FREQUENCY * node.frequency);
				if (c < NEVER && score < limit) {
					if (heap.size() == n) { std::pop_heap(heap.begin(), heap.end()); out[heap.back().second] = Found{ std::string(path + 1, depth - 1), c }; heap.back().first = score; }
					else { heap.push_back(Best(score, (int)out.size())); out.push_back(Found{ std::string(path + 1, depth - 1), c }); }
					std::push_heap(heap.begin(), heap.end());
					limit = std::min(limit, score + WITHIN);
					if (heap.size() == n) limit = std::min(limit, heap.front().first);
				}
			}
			if (node.child >= 0) stack.push_back(std::make_pair(node.child, depth));
		}
		return out;
	}
}
