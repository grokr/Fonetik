// FixAnalyzer.cpp - tuned: learns from a fix the user typed in themself. See FixAnalyzer.h.
//
// Report (JSON):
//   {"misspelling":"..","fix":"..","in_dictionary":true,
//    "pipeline_rank":4,                       where the engine ranked `fix` (null: not suggested)
//    "algorithms":[{"name":"LettersMappingRulesList:SyntacticSimilarity","in_pipeline":true,"rank":1},..],
//                                             each algorithm run on its own (null rank: not suggested)
//    "verdict":"tuned",                       already_first | tuned | tuned_partly | feed
//    "reason":"..",                           why it went to NewAlgoDataFeed.txt (feed, tuned_partly)
//    "changes":[{"key":"DictionaryIndexConstants.SameFirstLetter","from":"0.2","to":"0.1"}],
//    "new_rank":1,"history":12,"general":20,"trials":37,"elapsed_ms":5321}
//                                             history/general: earlier user fixes / general pairs it was checked against

#include "FixAnalyzer.h"
#include "Application.h"
#include "ISpellChecker.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <sys/stat.h>
#include <vector>

namespace SpellChecker {
namespace {

typedef std::map<std::string, std::map<std::string, std::string> > Overrides;
typedef std::pair<std::string, std::string> Pair;     // misspelling, fix
const int NOT_FOUND = 1000;
const size_t HISTORY_MAX = 30;                         // earlier fixes that tuning must not hurt
const size_t GENERAL_MAX = 20;                         // general misspellings (tests/dev_pairs.txt) it must not hurt
const char *MEMORIZATION = "WordsMappingRulesList";   // recalls exact past corrections: not an algorithm to tune

// The engine the analysis runs on: the user's settings plus `extra`, running `algorithms`.
// One engine serves every trial: set() changes its settings live (Application::applySettings),
// so the dictionary and the other data are loaded once.
struct Engine {
	std::string home;
	std::unique_ptr<Application> app;
	std::unique_ptr<IAbstractProduct> product;
	Engine(const std::string &home, const std::string &algorithms, const Overrides &extra) : home(home) {
		build(algorithms, extra);
	}
	void build(const std::string &algorithms, const Overrides &extra) {
		product.reset(); app.reset();
		Application::extraOverrides = extra;
		try {
			app.reset(new Application(home, PRODUCTION, algorithms));
			product.reset(app->makeSpellChecker());
		}
		catch (...) { Application::extraOverrides.clear(); throw; }
		Application::extraOverrides.clear();
		if (!product) throw std::runtime_error("no spell checker");
	}
	// throws if `algorithms` is not a working combination (the engine keeps its previous settings)
	void set(const std::string &algorithms, const Overrides &extra) {
		if (app->applySettings(extra, algorithms) == Application::SETTINGS_NEED_REBUILD)
			build(algorithms, extra);                        // a setting that shapes the loaded data
	}
	ISpellChecker *speller() { return static_cast<ISpellChecker *>(product.get()); }
	int rank(const std::string &misspelling, const std::string &fix) {
		std::vector<ds_pair> s;
		std::string w = misspelling;
		app->resetContainerPtr();
		if (speller()->spell_word(w, s) == RET_FFAILURE2) return NOT_FOUND;
		for (size_t i = 0; i < s.size(); ++i) if (s[i].second == fix) return (int)i + 1;
		return NOT_FOUND;
	}
	bool known(const std::string &word) {
		std::vector<ds_pair> s;
		std::string w = word;
		app->resetContainerPtr();
		return speller()->spell_word(w, s) == RET_FFAILURE2;
	}
	double mrr(const std::vector<Pair> &pairs) {
		if (pairs.empty()) return 1;
		double sum = 0;
		for (size_t i = 0; i < pairs.size(); ++i) {
			int r = rank(pairs[i].first, pairs[i].second);
			if (r != NOT_FOUND) sum += 1.0 / r;
		}
		return sum / pairs.size();
	}
};

std::string paramOf(const Overrides &params, const std::string &section, const std::string &key)
{
	Overrides::const_iterator s = params.find(section);
	if (s == params.end()) return "";
	std::map<std::string, std::string>::const_iterator k = s->second.find(key);
	return k == s->second.end() ? "" : k->second;
}

// Parameters a tuning trial may change, by the algorithm part they belong to. `integer`: the engine
// reads it with atoi or keeps it in an int (length_difference_coeff is a divisor, so it starts at 1).
struct Knob { const char *owner, *section, *key; double lo, hi; bool integer; };
const Knob KNOBS[] = {
	// DictionaryIndex re-weights and filters every algorithm's candidates, so it is always tried
	{"DictionaryIndex", "DictionaryIndexConstants", "SameFirstLetter", 0, 1, false},
	{"DictionaryIndex", "DictionaryIndexConstants", "SameLastLetter", 0, 1, false},
	{"DictionaryIndex", "DictionaryIndexConstants", "DiffLastLetter", 0, 1, false},
	{"DictionaryIndex", "DictionaryIndexConstants", "AdjustedFreqWeight", 0, 200, false},
	{"DictionaryIndex", "DictionaryIndexConstants", "DictFreqWeight", 0, 30, false},
	{"DictionaryIndex", "DictionaryIndexConstants", "PrevCalcWeight", 0, 1, false},
	{"DictionaryIndex", "DictionaryIndexConstants", "RelativeMinSim", 0, 0.95, false},
	{"DictionaryIndex", "AlgorithmsConstants", "MinSim", 0, 60, true},
	// the final ranking also applies to every algorithm's candidates
	{"DictionaryIndex", "NoisyChannelConstants", "PatternWeight", 0, 3, false},
	{"DictionaryIndex", "NoisyChannelConstants", "EditWeight", 0, 3, false},
	{"DictionaryIndex", "NoisyChannelConstants", "FreqWeight", 0, 3, false},
	{"DictionaryIndex", "NoisyChannelConstants", "ScoreWeight", 0, 10, false},
	{"DictionaryIndex", "NoisyChannelConstants", "FirstLetter", 0, 3, false},
	{"SyntacticSimilarity", "SyntacticSimilarityConstants", "first_part_bonus", 0, 5, false},
	{"SyntacticSimilarity", "SyntacticSimilarityConstants", "middle_part_bonus", 0, 5, false},
	{"SyntacticSimilarity", "SyntacticSimilarityConstants", "ending_bonus", 0, 5, false},
	{"SyntacticSimilarity", "SyntacticSimilarityConstants", "transposition_bonus", 0, 10, false},
	{"SyntacticSimilarity", "SyntacticSimilarityConstants", "same_letterset_bonus", 0, 5, false},
	{"SyntacticSimilarity", "SyntacticSimilarityConstants", "letterset_difference_coeff", 0, 2, false},
	{"SyntacticSimilarity", "SyntacticSimilarityConstants", "length_difference_coeff", 1, 10, true},
	{"SyntacticSimilarity", "SyntacticSimilarityConstants", "doubles_full_match_bonus", 0, 5, false},
	{"LinearSimilarity", "DictionaryIndexConstants", "LinearWeight", 0, 3, false},
	{"LettersMappingRulesList", "LettersMappingRulesConstants", "MinSim", 0, 60, true},
	{"LettersMappingRulesList", "LettersMappingRulesConstants", "existing_word_bonus", 0, 200, true},
	{"LettersMappingRulesList", "LettersMappingRulesConstants", "rate_by_recursion_depth", 0, 20, false},
	{"LettersMappingRulesList", "LettersMappingRulesConstants", "substitute_ngram_star_bonus", 0, 50, true},
	{"LettersMappingRulesList", "LettersMappingRulesConstants", "max_length_diff", 1, 6, true},
	{"KeyboardRulesList", "KeyboardRulesListConstants", "only_exact_match_counts", 0, 1, true},
	{"LetterSetIntersectionList", "LetterSetIntersectionConstants", "MinSim", 0, 100, true},
	{"LetterSetIntersectionList", "LetterSetIntersectionConstants", "only_exact_match_counts", 0, 1, true},
	{"NGramIndex", "NGramConstants", "NGramStarValue", 0, 1, false},
	{"NGramIndex", "NGramConstants", "MeaningfulFrequency", 0, 1, false},
	{"NGramIndex", "NGramConstants", "NGramStarMargin", 0, 0.5, false},
};

std::string fmt(double v)
{
	char buf[32];
	snprintf(buf, sizeof(buf), "%.6g", v);
	return buf;
}

std::vector<double> trialValues(double v, const Knob &k)
{
	std::vector<double> t;
	if (k.integer && k.hi - k.lo == 1) t.push_back(1 - v);                       // on/off switch
	else if (v == 0) { t.push_back(k.lo + (k.hi - k.lo) * 0.1); t.push_back(k.lo + (k.hi - k.lo) * 0.3); }
	else { t.push_back(v * 0.5); t.push_back(v * 1.5); t.push_back(v * 2); if (k.lo == 0) t.push_back(0); }
	std::vector<double> out;
	for (size_t i = 0; i < t.size(); ++i) {
		double x = std::min(k.hi, std::max(k.lo, t[i]));
		if (k.integer) x = std::floor(x + 0.5);
		if (x != v && std::find(out.begin(), out.end(), x) == out.end()) out.push_back(x);
	}
	return out;
}

std::vector<std::string> split(const std::string &s, char delim)
{
	std::vector<std::string> out;
	std::string part;
	std::istringstream is(s);
	while (std::getline(is, part, delim)) {
		while (!part.empty() && (part.back() == '\r' || part.back() == ' ')) part.pop_back();
		while (!part.empty() && part[0] == ' ') part.erase(0, 1);
		if (!part.empty()) out.push_back(part);
	}
	return out;
}

std::string readFile(const std::string &path)
{
	std::ifstream f(path.c_str(), std::ios::binary);
	std::ostringstream os;
	os << f.rdbuf();
	return os.str();
}

std::string ch(char c) { return c == ' ' ? std::string("space") : std::string(1, c); }

// How `fix` differs from `misspelling`: optimal string alignment, positions 1-based in the misspelling.
std::string editOps(const std::string &a, const std::string &b, int &distance)
{
	size_t n = a.size(), m = b.size();
	std::vector<std::vector<int> > d(n + 1, std::vector<int>(m + 1));
	for (size_t i = 0; i <= n; ++i) d[i][0] = (int)i;
	for (size_t j = 0; j <= m; ++j) d[0][j] = (int)j;
	for (size_t i = 1; i <= n; ++i)
		for (size_t j = 1; j <= m; ++j) {
			d[i][j] = std::min(std::min(d[i - 1][j] + 1, d[i][j - 1] + 1), d[i - 1][j - 1] + (a[i - 1] != b[j - 1]));
			if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1])
				d[i][j] = std::min(d[i][j], d[i - 2][j - 2] + 1);
		}
	distance = d[n][m];
	std::vector<std::string> ops;
	size_t i = n, j = m;
	while (i > 0 || j > 0) {
		std::ostringstream op;
		if (i > 0 && j > 0 && a[i - 1] == b[j - 1] && d[i][j] == d[i - 1][j - 1]) { --i; --j; continue; }
		if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1] && d[i][j] == d[i - 2][j - 2] + 1) {
			op << "swap " << a.substr(i - 2, 2) << ">" << b.substr(j - 2, 2) << "@" << i - 1; i -= 2; j -= 2;
		}
		else if (i > 0 && j > 0 && d[i][j] == d[i - 1][j - 1] + 1) { op << "sub " << ch(a[i - 1]) << ">" << ch(b[j - 1]) << "@" << i; --i; --j; }
		else if (i > 0 && d[i][j] == d[i - 1][j] + 1) { op << "del " << ch(a[i - 1]) << "@" << i; --i; }
		else { op << "ins " << ch(b[j - 1]) << "@" << i + 1; --j; }
		ops.push_back(op.str());
	}
	std::reverse(ops.begin(), ops.end());
	std::string out;
	for (size_t k = 0; k < ops.size(); ++k) out += (k ? ", " : "") + ops[k];
	return out.empty() ? "-" : out;
}

std::string json(const std::string &s)
{
	std::string out = "\"";
	for (size_t i = 0; i < s.size(); ++i) {
		unsigned char c = (unsigned char)s[i];
		if (c == '"' || c == '\\') { out += '\\'; out += (char)c; }
		else if (c < 0x20) { char buf[8]; snprintf(buf, sizeof(buf), "\\u%04x", c); out += buf; }
		else out += (char)c;
	}
	return out + "\"";
}
std::string jsonRank(int r) { return r == NOT_FOUND ? "null" : std::to_string(r); }

std::string today()
{
	char buf[16];
	time_t t = time(NULL);
	strftime(buf, sizeof(buf), "%Y-%m-%d", localtime(&t));
	return buf;
}

const char *FEED_HEADER =
	"# NewAlgoDataFeed.txt - this user's fixes that no current Fonetik algorithm handles well.\n"
	"# Written by FixAnalyzer when the user types a fix in themself and no algorithm suggests it,\n"
	"# or tuning an algorithm's parameters could not make it the first suggestion.\n"
	"# Columns (tab-separated):\n"
	"#   misspelling  fix  count  reason  edits  distance  engine_rank  best_algorithm  last_seen\n"
	"# reason: not_in_dictionary | no_algorithm_suggests_it | tuning_could_not_rank_it_first\n"
	"#         misspelling_is_in_dictionary (the engine accepts it as correct) | not_a_single_word\n"
	"# edits: how to turn the misspelling into the fix (sub x>y, ins y, del x, swap xy>yx; @position in the misspelling)\n"
	"# engine_rank / best_algorithm: where the engine and the best single algorithm (#rank) ranked the fix; - = not suggested\n";

void updateFeed(const std::string &path, const std::string &misspelling, const std::string &fix,
                const std::string &rest)
{
	std::vector<std::string> lines = split(readFile(path), '\n'), kept;
	int count = 0;
	for (size_t i = 0; i < lines.size(); ++i) {
		if (lines[i][0] == '#') continue;
		std::vector<std::string> f = split(lines[i], '\t');
		if (f.size() > 2 && f[0] == misspelling && f[1] == fix) { count = atoi(f[2].c_str()); continue; }
		kept.push_back(lines[i]);
	}
	kept.push_back(misspelling + "\t" + fix + "\t" + std::to_string(count + 1) + "\t" + rest);
	std::ofstream out(path.c_str(), std::ios::binary);
	out << FEED_HEADER;
	for (size_t i = 0; i < kept.size(); ++i) out << kept[i] << "\n";
}

void saveParameters(const std::string &path, const Overrides &changes)
{
	Overrides all;
	if (std::ifstream(path.c_str()).good()) {
		IniFileNamespace::IniFile user(path);
		for (IniFileNamespace::INIBase::storage_t::const_iterator s = user.items().begin(); s != user.items().end(); ++s)
			for (IniFileNamespace::INISection::storage_t::const_iterator k = s->second.items().begin(); k != s->second.items().end(); ++k)
				all[s->first][k->first] = k->second;
	}
	for (Overrides::const_iterator s = changes.begin(); s != changes.end(); ++s)
		for (std::map<std::string, std::string>::const_iterator k = s->second.begin(); k != s->second.end(); ++k)
			all[s->first][k->first] = k->second;
	std::ofstream out(path.c_str(), std::ios::binary);
	for (Overrides::const_iterator s = all.begin(); s != all.end(); ++s) {
		out << "[" << s->first << "]\n";
		for (std::map<std::string, std::string>::const_iterator k = s->second.begin(); k != s->second.end(); ++k)
			out << k->first << " = " << k->second << "\n";
		out << "\n";
	}
}

} // namespace

std::string analyzeFix(const std::string &home, const std::string &misspelling, const std::string &fix, int timeBudgetMs)
{
	typedef std::chrono::steady_clock clock;
	const clock::time_point start = clock::now();
	const clock::time_point deadline = start + std::chrono::milliseconds(timeBudgetMs);
	std::ostringstream os;
	os << "{\"misspelling\":" << json(misspelling) << ",\"fix\":" << json(fix);
	try {
		// the user's current engine, without memorized corrections
		Engine base(home, "", Overrides());
		const std::string dir = base.app->userDir();
		mkdir(dir.c_str(), 0755);
		// "alot" -> "a lot", "dont" -> "don't": no algorithm suggests these yet, and they are not words to tune for
		if (fix.empty() || misspelling.empty() || fix.find_first_not_of("abcdefghijklmnopqrstuvwxyz") != std::string::npos
		    || misspelling.find_first_not_of("abcdefghijklmnopqrstuvwxyz") != std::string::npos) {
			int distance = 0;
			std::string edits = editOps(misspelling, fix, distance);
			updateFeed(dir + "NewAlgoDataFeed.txt", misspelling, fix,
				std::string("not_a_single_word\t") + edits + "\t" + std::to_string(distance) + "\t-\t-\t" + today());
			os << ",\"in_dictionary\":false,\"pipeline_rank\":null,\"algorithms\":[],\"verdict\":\"feed\","
			   << "\"reason\":\"not_a_single_word\",\"changes\":[],\"new_rank\":null,\"history\":0,\"general\":0,\"trials\":0";
			throw 0;                                           // done: skip to the elapsed time
		}
		std::string pipeline;                                  // "Container:Comparison;..."
		std::set<std::string> inPipeline;
		std::string memorized;
		for (ContainerNamesList::iterator it = base.app->getContainerNamesList()->begin();
		     it != base.app->getContainerNamesList()->end(); ++it) {
			std::string name = it->first.first + ":" + it->first.second;
			if (it->first.first == MEMORIZATION) { memorized += name + ";"; continue; }
			pipeline += name + ";";
			inPipeline.insert(name);
		}
		const bool inDictionary = base.known(fix);
		// "form" -> "from", "calender" -> "calendar": the engine accepts the misspelling, so nothing to tune
		const bool misspellingKnown = base.known(misspelling);

		// this user's earlier fixes (tuning must not hurt them), then this one
		std::vector<Pair> history;
		const std::string fixesPath = dir + "fixes.txt";
		std::vector<std::string> lines = split(readFile(fixesPath), '\n');
		for (size_t i = 0; i < lines.size(); ++i) {
			std::vector<std::string> f = split(lines[i], '\t');
			if (f.size() != 2 || f[0] == misspelling) continue;
			history.erase(std::remove_if(history.begin(), history.end(),
				[&](const Pair &p) { return p.first == f[0]; }), history.end());
			history.push_back(Pair(f[0], f[1]));
		}
		{
			std::ofstream out(fixesPath.c_str(), std::ios::binary);
			for (size_t i = 0; i < history.size(); ++i) out << history[i].first << "\t" << history[i].second << "\n";
			out << misspelling << "\t" << fix << "\n";
		}
		std::vector<Pair> regression;
		for (size_t i = history.size(); i-- > 0 && regression.size() < HISTORY_MAX;)
			if (base.known(history[i].second) && !base.known(history[i].first)) regression.push_back(history[i]);
		const size_t userFixes = regression.size();
		// and some general misspellings, so that one fix cannot skew the engine for everything else
		std::vector<std::string> general = split(readFile(home + "/tests/dev_pairs.txt"), '\n');
		for (size_t i = 0, added = 0; i < general.size() && added < GENERAL_MAX; ++i) {
			std::vector<std::string> f = split(general[i], ' ');
			if (f.size() == 2 && f[0] != misspelling && base.known(f[1])) { regression.push_back(Pair(f[0], f[1])); ++added; }
		}

		const Overrides baseParams = [&] {             // the user's settings, before any trial
			Overrides p;
			for (IniFileNamespace::INIBase::storage_t::const_iterator s = base.app->paramSet_inifile->items().begin(); s != base.app->paramSet_inifile->items().end(); ++s)
				for (IniFileNamespace::INISection::storage_t::const_iterator k = s->second.items().begin(); k != s->second.items().end(); ++k)
					p[s->first][k->first] = k->second;
			return p;
		}();
		Engine &engine = base;                                 // from here on, every trial runs on this one engine
		engine.set(pipeline, Overrides());
		const int pipelineRank = inDictionary ? engine.rank(misspelling, fix) : NOT_FOUND;

		// each algorithm on its own (no fall-back to the plain dictionary search)
		Overrides solo;
		solo[SEMANTICSPELLERCONSTANTS_SECTION][SAFE_FALL] = "0";
		std::vector<std::string> containers = split((*base.app->dict_inifile)[ALGORITHMS_DICTIONARY_SECTION][CONTAINERS], ';');
		std::vector<std::string> comparisons = split((*base.app->dict_inifile)[ALGORITHMS_DICTIONARY_SECTION][COMPARISON_FUNCTIONS], ';');
		std::vector<std::pair<int, std::string> > suited;      // rank, algorithm
		os << ",\"in_dictionary\":" << (inDictionary ? "true" : "false")
		   << ",\"pipeline_rank\":" << jsonRank(pipelineRank) << ",\"algorithms\":[";
		bool first = true;
		for (size_t c = 0; c < containers.size(); ++c) {
			if (containers[c] == MEMORIZATION) continue;
			for (size_t f = 0; f < comparisons.size(); ++f) {
				std::string name = containers[c] + ":" + comparisons[f];
				int r = NOT_FOUND;
				if (inDictionary) {
					try { engine.set(name + ";", solo); r = engine.rank(misspelling, fix); }
					catch (...) { continue; }                  // not a working combination
				}
				if (r != NOT_FOUND) suited.push_back(std::make_pair(r, name));
				os << (first ? "" : ",") << "{\"name\":" << json(name) << ",\"in_pipeline\":"
				   << (inPipeline.count(name) ? "true" : "false") << ",\"rank\":" << jsonRank(r) << "}";
				first = false;
			}
		}
		os << "]";
		std::sort(suited.begin(), suited.end());

		// tune: trials that move `fix` up are kept if this user's earlier fixes do not get worse
		Overrides changes;
		std::vector<std::string> changeLog;                    // "key\tfrom\tto"
		int bestRank = pipelineRank, trials = 0;
		std::string bestPipeline = pipeline;
		if (pipelineRank != 1 && !suited.empty()) {
			engine.set(pipeline, Overrides());
			double bestMrr = engine.mrr(regression);
			// a suited algorithm the user's pipeline does not run yet: if the pipeline runs its container
			// with another comparison function, try switching it, otherwise adding it before
			// DictionaryIndex; then try running it first
			std::vector<std::string> structural;
			for (size_t s = 0; s < suited.size(); ++s) {
				if (inPipeline.count(suited[s].second)) continue;
				std::string container = suited[s].second.substr(0, suited[s].second.find(':') + 1);
				std::string switched = pipeline, front;
				size_t at = (";" + switched).find(";" + container);
				if (at != std::string::npos) switched.replace(at, switched.find(';', at) - at, suited[s].second);
				else {
					at = switched.find("DictionaryIndex:");
					switched.insert(at == std::string::npos ? switched.size() : at, suited[s].second + ";");
				}
				std::vector<std::string> steps = split(pipeline, ';');
				front = suited[s].second + ";";
				for (size_t k = 0; k < steps.size(); ++k) if (steps[k].compare(0, container.size(), container)) front += steps[k] + ";";
				structural.push_back(switched);
				structural.push_back(front);
			}
			for (size_t s = 0; s < structural.size() && bestRank != 1 && clock::now() < deadline; ++s) {
				const std::string &candidate = structural[s];
				++trials;
				try { engine.set(candidate, changes); } catch (...) { continue; }
				int r = engine.rank(misspelling, fix);
				if (r < bestRank) {
					double m = engine.mrr(regression);
					if (m >= bestMrr - 1e-9) {
						changeLog.push_back(std::string(USER_PROFILE_APP_DATA_SECTION) + "." + USERDEFINEDALGORITHMSSEQUENCE
							+ "\t" + memorized + bestPipeline + "\t" + memorized + candidate);
						bestPipeline = candidate; bestRank = r; bestMrr = m;
						changes[USER_PROFILE_APP_DATA_SECTION][USERDEFINEDALGORITHMSSEQUENCE] = memorized + candidate;
					}
				}
			}
			// parameters of the suited algorithms, and of DictionaryIndex (it filters every algorithm)
			std::set<std::string> owners;
			owners.insert("DictionaryIndex");
			for (size_t s = 0; s < suited.size(); ++s) {
				std::vector<std::string> parts = split(suited[s].second, ':');
				for (size_t p = 0; p < parts.size(); ++p) owners.insert(parts[p]);
			}
			for (int pass = 0; pass < 2 && bestRank != 1; ++pass) {
				bool improved = false;
				for (size_t k = 0; k < sizeof(KNOBS) / sizeof(KNOBS[0]) && bestRank != 1; ++k) {
					const Knob &knob = KNOBS[k];
					if (!owners.count(knob.owner)) continue;
					std::string now = changes.count(knob.section) && changes[knob.section].count(knob.key)
						? changes[knob.section][knob.key] : paramOf(baseParams, knob.section, knob.key);
					if (now.empty()) continue;
					std::vector<double> values = trialValues(atof(now.c_str()), knob);
					for (size_t v = 0; v < values.size() && clock::now() < deadline; ++v) {
						Overrides trial = changes;
						trial[knob.section][knob.key] = fmt(values[v]);
						++trials;
						try { engine.set(bestPipeline, trial); } catch (...) { continue; }
						int r = engine.rank(misspelling, fix);
						if (r >= bestRank) continue;
						double m = engine.mrr(regression);
						if (m < bestMrr - 1e-9) continue;
						changeLog.push_back(std::string(knob.section) + "." + knob.key + "\t" + now + "\t" + fmt(values[v]));
						changes = trial; bestRank = r; bestMrr = m; improved = true;
						break;
					}
				}
				if (!improved) break;
			}
			if (!changes.empty()) saveParameters(dir + "parameters.ini", changes);
		}

		std::string verdict, reason;
		if (pipelineRank == 1) verdict = "already_first";
		else if (bestRank == 1) verdict = "tuned";
		else {
			verdict = changes.empty() ? "feed" : "tuned_partly";
			reason = misspellingKnown ? "misspelling_is_in_dictionary" : !inDictionary ? "not_in_dictionary"
			       : suited.empty() ? "no_algorithm_suggests_it" : "tuning_could_not_rank_it_first";
			int distance = 0;
			std::string edits = editOps(misspelling, fix, distance);
			std::string best = suited.empty() ? "-" : suited[0].second + "#" + std::to_string(suited[0].first);
			updateFeed(dir + "NewAlgoDataFeed.txt", misspelling, fix,
				reason + "\t" + edits + "\t" + std::to_string(distance) + "\t"
				+ (bestRank == NOT_FOUND ? "-" : std::to_string(bestRank)) + "\t" + best + "\t" + today());
		}
		os << ",\"verdict\":" << json(verdict);
		if (!reason.empty()) os << ",\"reason\":" << json(reason);
		os << ",\"changes\":[";
		for (size_t i = 0; i < changeLog.size(); ++i) {
			std::vector<std::string> f = split(changeLog[i], '\t');
			os << (i ? "," : "") << "{\"key\":" << json(f[0]) << ",\"from\":" << json(f.size() > 1 ? f[1] : "")
			   << ",\"to\":" << json(f.size() > 2 ? f[2] : "") << "}";
		}
		os << "],\"new_rank\":" << jsonRank(bestRank) << ",\"history\":" << userFixes << ",\"general\":" << (regression.size() - userFixes) << ",\"trials\":" << trials;
	}
	catch (int) {}
	catch (const std::exception &e) { os << ",\"error\":" << json(e.what()); }
	catch (const std::string &s)    { os << ",\"error\":" << json(s); }
	catch (...)                     { os << ",\"error\":\"exception\""; }
	os << ",\"elapsed_ms\":" << std::chrono::duration_cast<std::chrono::milliseconds>(clock::now() - start).count() << "}";
	return os.str();
}

} // namespace SpellChecker
