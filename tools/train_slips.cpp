// train_slips.cpp - counts which groups of letters people write for which others (SlipPatterns.h) and fits the final
// ranking ([NoisyChannelConstants]) to them.
//
// usage: train_slips CANDIDATES OUT [key=value...]      CANDIDATES: "typo word score word score ..." of the 2009 pipeline
// Reads the learning halves only: data/corpus/lists_learn.tsv and learn_pairs.txt, tests/norvig1_pairs.txt, dev_pairs.txt.
// The pairs are split in four by right word (relatives together). Each quarter is ranked with costs counted on the other three and
// weights fitted on two of those quarters, so every number printed is for words the ranking has not seen.
// Then the costs are counted on all pairs and written to OUT, and the weights are printed.
#include "../NoisyChannel.h"
#include "../SlipPatterns.h"
#include "../AutoFix.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <map>
#include <random>
#include <sstream>
#include <thread>
#include <unordered_map>

using namespace SpellChecker;
typedef std::string str;
struct Pair { str typo, word; std::vector<str> groups; int fold; double weight, fitWeight; };
static std::map<str, double> P = { {"K", 6}, {"min", 1}, {"gain", .1}, {"N", 40}, {"share", .5}, {"birkbeck", 1}, {"folds", 4}, {"rounds", 12}, {"every", 1}, {"far", 1} };
static const int BASE = NoisyChannel::INPUTS, FEATURES = 2 * BASE;	// each input also times how far the typo is from every word

template <class F> static void parallel(size_t n, F f)
{
	std::atomic<size_t> next(0);
	std::vector<std::thread> threads;
	for (int t = 0; t < 10; ++t) threads.emplace_back([&] { for (size_t i; (i = next++) < n; ) f(i); });
	for (auto &t : threads) t.join();
}

typedef std::unordered_map<str, double> Costs;                // "meant typed"
static double get(const Costs &c, const str &k) { auto i = c.find(k); return i == c.end() ? 9 : i->second; }
struct Step { str meant, typed; };

// letter by letter: the cheapest way from ^word$ to ^typo$
static std::vector<Step> align(const str &word, const str &typo, const Costs &c)
{
	const str w = "^" + word + "$", t = "^" + typo + "$";
	const int n = (int)w.size(), m = (int)t.size();
	std::vector<double> d((n + 1) * (m + 1), 1e9);
	std::vector<std::pair<int, int>> from(d.size());
	d[0] = 0;
	for (int i = 0; i <= n; ++i) for (int j = 0; j <= m; ++j) {
		if (!i && !j) continue;
		auto way = [&](int a, int b, double cost) {
			const double v = d[(i - a) * (m + 1) + j - b] + cost;
			if (v < d[i * (m + 1) + j]) { d[i * (m + 1) + j] = v; from[i * (m + 1) + j] = { a, b }; }
		};
		const bool edge = (i && !isalpha(w[i - 1])) , tedge = (j && !isalpha(t[j - 1]));
		if (i && j && w[i - 1] == t[j - 1]) way(1, 1, 0);
		else if (i && j && !edge && !tedge) way(1, 1, get(c, str(1, w[i - 1]) + " " + t[j - 1]));
		if (i > 2 && j > 2 && w[i - 1] == t[j - 2] && w[i - 2] == t[j - 1] && w[i - 1] != w[i - 2] && !edge) way(2, 2, 5);
		if (i && !edge) way(1, 0, get(c, str(1, w[i - 1]) + " "));
		if (j && !tedge) way(0, 1, get(c, str(" ") + t[j - 1]));
	}
	std::vector<Step> out;
	for (int i = n, j = m; i || j; ) {
		const auto s = from[i * (m + 1) + j];
		out.push_back(Step{ w.substr(i - s.first, s.first), t.substr(j - s.second, s.second) });
		i -= s.first; j -= s.second;
	}
	std::reverse(out.begin(), out.end());
	return out;
}

static bool single(const str &meant, const str &typed) { return meant.size() + typed.size() == 1 || (meant.size() == 1 && typed.size() == 1); }

static void train(const std::vector<Pair> &pairs, int without, SlipPatterns &out, const char *file = nullptr)
{
	std::unordered_map<str, double> chances;
	double places = 0;
	for (const Pair &p : pairs) if (p.fold != without) {
		const str w = "^" + p.word + "$";
		places += p.weight * (p.word.size() + 1);
		for (int l = 1; l <= 3; ++l) for (size_t i = 0; i + l <= w.size(); ++i) chances[w.substr(i, l)] += p.weight;
	}
	const str vowels = "aeiouy";
	auto group = [&](const str &meant, const str &typed) {
		if (meant.empty()) return str("added");
		if (typed.empty()) return str("left out");
		return str(vowels.find(meant[0]) != str::npos ? "v" : "c") + (vowels.find(typed[0]) != str::npos ? "v" : "c");
	};
	Costs costs;
	std::unordered_map<str, double> made;
	for (int round = 0; round < 3; ++round) {
		made.clear();
		for (const Pair &p : pairs) if (p.fold != without) {
			const std::vector<Step> s = align(p.word, p.typo, costs);
			for (size_t i = 0; i < s.size(); ++i) {
				str meant, typed;
				bool slip = false;
				for (size_t k = i; k < s.size(); ++k) {
					meant += s[k].meant; typed += s[k].typed;
					if (meant.size() > 3 || typed.size() > 3) break;
					slip = slip || s[k].meant != s[k].typed;
					if (slip && (!meant.empty() || typed.size() == 1)) made[meant + " " + typed] += p.weight;
				}
			}
		}
		std::map<str, double> groupMade, groupChances;
		const str letters = "abcdefghijklmnopqrstuvwxyz";
		auto all = [&](const std::function<void(const str &, const str &)> &f) {
			for (char a : letters) { f("", str(1, a)); f(str(1, a), ""); for (char b : letters) if (a != b) f(str(1, a), str(1, b)); }
		};
		auto chance = [&](const str &meant) { return meant.empty() ? places : chances[meant]; };
		all([&](const str &a, const str &b) { groupMade[group(a, b)] += made[a + " " + b]; groupChances[group(a, b)] += chance(a); });
		costs.clear();
		all([&](const str &a, const str &b) {
			const double prior = groupMade[group(a, b)] / groupChances[group(a, b)];
			costs[a + " " + b] = -std::log((made[a + " " + b] + P["K"] * prior) / (chance(a) + P["K"]));
		});
	}
	out.clear();
	std::ofstream os;
	if (file) { os.open(file); os << "# Cost of writing one group of letters for another (SlipPatterns.h), made by tools/train_slips.cpp.\n# meant, typed, cost; - is nothing, ^ the beginning and $ the end of a word\n"; }
	size_t written = 0;
	auto keep = [&](const str &meant, const str &typed, double cost) {
		out.add(meant, typed, cost); ++written;
		if (file) { char number[32]; snprintf(number, sizeof number, "%.2f", cost); os << (meant.empty() ? "-" : meant) << " " << (typed.empty() ? "-" : typed) << " " << number << "\n"; }
	};
	// short patterns first: a longer one is kept only if it is cheaper than the way made of shorter ones
	std::vector<std::pair<str, str>> order;
	for (const auto &c : costs) { const size_t s = c.first.find(' '); order.push_back({ c.first.substr(0, s), c.first.substr(s + 1) }); }
	for (const auto &m : made) { const size_t s = m.first.find(' '); const str a = m.first.substr(0, s), b = m.first.substr(s + 1); if (!single(a, b) && m.second >= P["min"]) order.push_back({ a, b }); }
	std::sort(order.begin(), order.end(), [](const std::pair<str, str> &x, const std::pair<str, str> &y) {
		const size_t a = single(x.first, x.second) ? 0 : x.first.size() + x.second.size(), b = single(y.first, y.second) ? 0 : y.first.size() + y.second.size();
		return a != b ? a < b : x < y; });
	Costs best = costs;
	for (const auto &o : order) {
		const str &a = o.first, &b = o.second;
		if (single(a, b)) { keep(a, b, costs[a + " " + b]); continue; }
		// the cheapest way made of the patterns so far
		const int n = (int)a.size(), m = (int)b.size();
		double d[4][4];
		for (int i = 0; i <= n; ++i) for (int j = 0; j <= m; ++j) {
			d[i][j] = i || j ? 1e9 : 0;
			for (int x = 0; x <= i; ++x) for (int y = 0; y <= j; ++y) {
				if ((!x && !y) || (x == n && y == m)) continue;
				const str meant = a.substr(i - x, x), typed = b.substr(j - y, y);
				double c = 1e9;
				if (meant == typed && x == 1) c = 0; else { auto k = best.find(meant + " " + typed); if (k != best.end()) c = k->second; }
				d[i][j] = std::min(d[i][j], d[i - x][j - y] + c);
			}
		}
		const double prior = std::exp(-d[n][m]), c = -std::log(std::min(.9, (made[a + " " + b] + P["K"] * prior) / (chances[a] + P["K"])));
		if (c < d[n][m] - P["gain"]) { best[a + " " + b] = c; keep(a, b, c); }
	}
	if (file) std::cout << written << " patterns\n";
}

struct Candidate { double x[FEATURES]; bool right; };
struct Query { std::vector<Candidate> c; const Pair *p; };
typedef std::vector<double> Weights;

static Weights fit(const std::vector<const Query *> &queries)
{
	std::mt19937 rng(0);
	Weights w = { .5, .3, .7, 1, 0, 0, 0, 0 }; w.resize(FEATURES);
	std::vector<double> seen(FEATURES, 1e-6);
	std::vector<const Query *> q;
	for (const Query *x : queries) if (std::any_of(x->c.begin(), x->c.end(), [](const Candidate &c) { return c.right; })) q.push_back(x);
	for (int round = 0; round < P["rounds"]; ++round) {
		std::shuffle(q.begin(), q.end(), rng);
		for (const Query *x : q) {
			std::vector<double> s;
			for (const Candidate &c : x->c) { double v = 0; for (int i = 0; i < FEATURES; ++i) v += w[i] * c.x[i]; s.push_back(v); }
			const double top = *std::max_element(s.begin(), s.end());
			double total = 0;
			for (double &v : s) total += v = std::exp(v - top);
			for (int i = 0; i < FEATURES; ++i) {
				double g = 0;
				for (size_t k = 0; k < s.size(); ++k) g += (x->c[k].right - s[k] / total) * x->c[k].x[i];
				g *= x->p->fitWeight;
				seen[i] += g * g; w[i] += .05 * g / std::sqrt(seen[i]);
			}
		}
	}
	return w;
}

int main(int argc, char **argv)
{
	for (int i = 3; i < argc; ++i) { const str a = argv[i]; P[a.substr(0, a.find('='))] = atof(a.c_str() + a.find('=') + 1); }
	std::unordered_map<str, double> frequency;
	std::vector<std::pair<str, double>> words;
	std::ifstream dictionary("data/config/dict_en.txt");
	for (str line; std::getline(dictionary, line); ) { const size_t s = line.find(';'); words.push_back({ line.substr(0, s), atof(line.c_str() + s + 1) }); frequency[words.back().first] = std::min(10., words.back().second); }
	std::unordered_map<str, std::vector<std::pair<str, double>>> raw;
	std::ifstream candidates(argv[1]);
	for (str line; std::getline(candidates, line); ) { std::istringstream is(line); str typo, w; double s; is >> typo; auto &r = raw[typo]; while (is >> w >> s) r.push_back({ w, s }); }
	NoisyChannel letters;
	if (!letters.load("data/config/editCosts_en.txt")) return 1;

	std::map<std::pair<str, str>, std::vector<str>> found;
	auto read = [&](const char *path, const char *group) {
		std::ifstream is(path);
		for (str line; std::getline(is, line); ) {
			std::replace(line.begin(), line.end(), ',', ' ');
			std::istringstream s(line); str typo, word, list; s >> typo >> word;
			auto &g = found[{ typo, word }];
			if (*group) g.push_back(group); else while (s >> list) g.push_back(list);
		}
	};
	read("data/corpus/lists_learn.tsv", ""); read("data/corpus/learn_pairs.txt", "github"); read("data/tests/norvig1_pairs.txt", "norvig1"); read("data/tests/dev_pairs.txt", "dev");
	std::vector<Pair> pairs;
	std::unordered_map<str, int> times;
	for (const auto &f : found) ++times[f.first.second];
	const int folds = (int)P["folds"];
	for (const auto &f : found) {
		auto plain = [](const str &s) { return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return c >= 'a' && c <= 'z'; }); };
		if (!plain(f.first.first) || !plain(f.first.second)) continue;
		const double w = std::pow((double)times[f.first.second], -P["share"]);
		const bool only = f.second.size() == 1 && f.second[0] == "birkbeck";
		pairs.push_back(Pair{ f.first.first, f.first.second, f.second, (int)(crc32(f.first.second.substr(0, 6)) % folds), only ? w * P["birkbeck"] : w, only ? w * P["birkbeck"] : w });
	}
	std::vector<SlipPatterns> models(folds);
	parallel(folds, [&](size_t k) { train(pairs, (int)k, models[k]); models[k].setWords(words); });
	std::vector<const Pair *> usable;
	for (const Pair &p : pairs) if (crc32(p.typo) % (int)P["every"] == 0 && raw.count(p.typo) && frequency.count(p.word)) usable.push_back(&p);
	std::vector<Query> queries(usable.size());
	const auto start = std::chrono::steady_clock::now();
	std::atomic<long> spent(0);
	parallel(usable.size(), [&](size_t i) {
		const Pair &p = *usable[i];
		const SlipPatterns &m = models[p.fold];
		std::map<str, std::pair<double, double>> all;         // score, cost
		const auto &r = raw[p.typo];
		std::vector<std::pair<str, double>> known;
		for (const auto &c : r) { all[c.first] = { c.second / r[0].second, -1 }; if (known.size() < 15) known.push_back({ c.first, frequency[c.first] }); }
		const auto t = std::chrono::steady_clock::now();
		const auto more = m.search(p.typo, (size_t)P["N"], known);
		spent += std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t).count();
		for (const auto &f : more) { auto &a = all[f.word]; a.second = f.cost; if (!a.first) a.first = 0; }
		queries[i].p = &p;
		for (const auto &a : all) {
			const str &w = a.first;
			const double cost = a.second.second >= 0 ? a.second.second : m.cost(w, p.typo);
			queries[i].c.push_back(Candidate{ { -std::min(cost, 60.), -letters.editCost(w, p.typo), frequency[w], a.second.first, double(w[0] == p.typo[0]), double(w.back() == p.typo.back()),
				(double)w.size() - (double)p.typo.size(), double(a.second.first > 0) }, w == p.word });
		}
		double least = 60;
		for (const Candidate &c : queries[i].c) least = std::min(least, -c.x[0]);
		const double far = P["far"] ? std::min(1., least / 20) : 0;
		for (Candidate &c : queries[i].c) for (int k = 0; k < BASE; ++k) { c.x[BASE + k] = far * c.x[k]; }
	});
	std::cout << queries.size() << " typos, search " << spent / 1000. / queries.size() << " ms each\n";
	std::map<str, std::vector<double>> total;                   // n, before first, before five, first, five, proposed
	std::vector<Weights> fitted(folds);
	parallel(folds, [&](size_t k) { std::vector<const Query *> q; for (const Query &x : queries) if (x.p->fold != (int)k) q.push_back(&x); fitted[k] = fit(q); });
	Weights old = { 0, .70, .85, 2.75, .76, .57, -.30, 0 }; old.resize(FEATURES);
	for (const Query &q : queries) {
		auto rank = [&](const Weights &w, bool pipelineOnly) {
			double right = -1e18; int better = 0;
			auto score = [&](const Candidate &c) { double s = 0; for (int i = 0; i < FEATURES; ++i) s += w[i] * c.x[i]; return s; };
			for (const Candidate &c : q.c) if (c.right && !(pipelineOnly && !c.x[7])) right = score(c);
			if (right < -1e17) return 99;
			for (const Candidate &c : q.c) better += !c.right && !(pipelineOnly && !c.x[7]) && score(c) > right;
			return better;
		};
		const int before = rank(old, true), after = rank(fitted[q.p->fold], false);
		auto add = [&](const str &g) { auto &t = total[g]; t.resize(6); ++t[0]; t[1] += before == 0; t[2] += before < 5; t[3] += after == 0; t[4] += after < 5; t[5] += after < 99; };
		for (const str &g : q.p->groups) add(g);
	}
	for (const auto &t : total) { const auto &v = t.second; printf("%-10s %6.0f   before %5.1f%% / %5.1f%%   after %5.1f%% / %5.1f%%   proposed %5.1f%%\n", t.first.c_str(), v[0], 100 * v[1] / v[0], 100 * v[2] / v[0], 100 * v[3] / v[0], 100 * v[4] / v[0], 100 * v[5] / v[0]); }
	for (int i = 0; i < FEATURES; ++i) { double s = 0; for (const Weights &w : fitted) s += w[i] / folds; printf("%s%s = %.3f\n", NoisyChannel::NAMES[i % BASE], i < BASE ? "" : "Far", s); }
	if (str(argv[2]) != "-") { SlipPatterns all; train(pairs, -1, all, argv[2]); }
}
