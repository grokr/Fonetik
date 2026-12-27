// live_settings_test.cpp - checks Application::applySettings (live settings) against fresh engines.
//
// One long-lived engine goes through many configurations in a row: every setting in
// ini/parameters.ini at several values, algorithm sequences (each algorithm alone, switched
// comparison functions, other target groups), comparison-function maps, and back to the start.
// After each change its full suggestion lists for a set of misspellings must be identical to
// those of a new Application built with the same settings. Rebuild settings must be refused.
//
//   make live-test                                  runs it in 8 parts at the same time, each on its own copy of data/
//   build/live_settings_test DATA_DIR [WORDS [PART PARTS]]
// DATA_DIR should be a copy of data/ without a users/<user>/ folder. Exit code 0 = all identical.

#include "../Application.h"
#include "../ISpellChecker.h"
#include "../DictionaryIniConstants.h"

#include <cstdio>
#include <fstream>
#include <iostream>
#include <memory>
#include <set>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>

using namespace SpellChecker;
typedef Application::Settings Settings;

struct Engine {
	std::unique_ptr<Application> app;
	std::unique_ptr<IAbstractProduct> product;
	Engine(const std::string &home, const std::string &algorithms, const Settings &extra) {
		Application::extraOverrides = extra;
		app.reset(new Application(home, PRODUCTION, algorithms));
		product.reset(app->makeSpellChecker());
		Application::extraOverrides.clear();
	}
	std::string run(const std::vector<std::string> &words) {
		std::ostringstream os;
		for (size_t i = 0; i < words.size(); ++i) {
			std::vector<ds_pair> s;
			std::string w = words[i];
			app->resetContainerPtr();
			static_cast<ISpellChecker *>(product.get())->spell_word(w, s);
			os << words[i] << ":";
			for (size_t k = 0; k < s.size(); ++k) os << " " << s[k].second << "(" << s[k].first << ")";
			os << "\n";
		}
		return os.str();
	}
};

struct Config { std::string name, algorithms; Settings settings; };

static std::string fmt(double v) { char b[32]; snprintf(b, sizeof(b), "%.6g", v); return b; }

int main(int argc, char **argv)
{
	if (argc < 2) { std::cerr << "usage: live_settings_test DATA_DIR [WORDS [PART PARTS]]\n"; return 2; }
	const std::string home = argv[1];
	const size_t nWords = argc > 2 ? (size_t)atoi(argv[2]) : 40;

	std::vector<std::string> words;
	for (const char *f : {"/tests/dev_pairs.txt", "/tests/norvig1_pairs.txt"}) {
		std::ifstream in(home + f);
		std::string a, b;
		for (size_t n = 0; n < nWords / 2 && (in >> a >> b); ++n) words.push_back(a);
	}

	std::vector<Config> configs;
	Engine live(home, "", Settings());
	// every setting in parameters.ini, at several values
	Settings base;
	{
		IniFile ini(home + "/ini/parameters.ini");
		for (auto &s : ini.items()) for (auto &k : s.second.items()) base[s.first][k.first] = k.second;
	}
	int refusedOk = 0, refusedBad = 0;
	for (auto &s : base) for (auto &k : s.second) {
		if (s.first == CONTAINER_TO_COMPARISON_MAP_SECTION) continue;
		const std::string &v = k.second;
		char *end = 0; double x = strtod(v.c_str(), &end);
		if (v.empty() || *end) continue;                       // not a number
		std::set<std::string> values = { fmt(x * 0.5), fmt(x * 2), fmt(x + 1), "0" };
		values.erase(fmt(x)); values.erase(v);
		for (auto &val : values) {
			Config c; c.name = s.first + "." + k.first + "=" + val; c.settings[s.first][k.first] = val;
			if (Application::settingKind(s.first, k.first) == Application::SETTING_REBUILD) {
				(live.app->applySettings(c.settings) == Application::SETTINGS_NEED_REBUILD ? refusedOk : refusedBad)++;
				continue;
			}
			configs.push_back(c);
		}
	}
	// algorithm sequences: each algorithm alone (as FixAnalyzer's solo runs), switched, reordered
	const char *containers[] = { "DictionaryIndex", "KeyboardRulesList", "LetterSetIntersectionList",
		"LettersMappingRulesList", "NGramIndex", "WordsMappingRulesList" };
	const char *comparisons[] = { "LinearSimilarity", "SyntacticSimilarity" };
	for (auto c : containers) for (auto f : comparisons) {
		Config k; k.name = std::string("alone ") + c + ":" + f; k.algorithms = std::string(c) + ":" + f + ";";
		k.settings[SEMANTICSPELLERCONSTANTS_SECTION][SAFE_FALL] = "0";
		configs.push_back(k);
	}
	for (std::string seq : {
		"WordsMappingRulesList:SyntacticSimilarity;LettersMappingRulesList:SyntacticSimilarity;DictionaryIndex:LinearSimilarity;",
		"KeyboardRulesList:LinearSimilarity;LettersMappingRulesList:SyntacticSimilarity;DictionaryIndex:SyntacticSimilarity;",
		"LettersMappingRulesList:SyntacticSimilarity;KeyboardRulesList:LinearSimilarity;DictionaryIndex:SyntacticSimilarity;",
		"NGramIndex:LinearSimilarity;LetterSetIntersectionList:SyntacticSimilarity;DictionaryIndex:SyntacticSimilarity;",
		"DictionaryIndex:SyntacticSimilarity;LetterSetIntersectionList:LinearSimilarity;" }) {
		Config k; k.name = "sequence " + seq; k.settings[USER_PROFILE_APP_DATA_SECTION][USERDEFINEDALGORITHMSSEQUENCE] = seq;
		configs.push_back(k);
	}
	for (std::string group : { "General", "SpeedTypers", "LanguageLearners", "General;Dyslectics" }) {
		Config k; k.name = "TargetGroup=" + group; k.settings[USER_PROFILE_APP_DATA_SECTION][TARGETGROUP] = group;
		configs.push_back(k);
	}
	for (auto c : containers) for (auto f : comparisons) {
		Config k; k.name = std::string("map ") + c + "=" + f; k.settings[CONTAINER_TO_COMPARISON_MAP_SECTION][c] = f;
		configs.push_back(k);
	}
	{	// several at once, then back to the start
		Config k; k.name = "combined";
		k.settings["DictionaryIndexConstants"]["DictFreqWeight"] = "16";
		k.settings["SyntacticSimilarityConstants"]["ending_bonus"] = "2";
		k.settings[USER_PROFILE_APP_DATA_SECTION][USERDEFINEDALGORITHMSSEQUENCE] =
			"KeyboardRulesList:LinearSimilarity;LettersMappingRulesList:SyntacticSimilarity;DictionaryIndex:SyntacticSimilarity;";
		configs.push_back(k);
		Config b; b.name = "back to the start";
		configs.push_back(b);
	}

	if (argc > 4) {	// one part of the configurations; the last one goes back to the start in every part
		const size_t part = atoi(argv[3]), parts = atoi(argv[4]), n = configs.size();
		std::vector<Config> mine(configs.begin() + n * part / parts, configs.begin() + n * (part + 1) / parts);
		if (part + 1 < parts) mine.push_back(configs.back());
		configs.swap(mine);
	}
	int same = 0, differ = 0, errors = 0;
	for (size_t i = 0; i < configs.size(); ++i) {
		const Config &c = configs[i];
		std::string fresh, now;
		bool freshFailed = false;
		try { Engine e(home, c.algorithms, c.settings); fresh = e.run(words); }
		catch (...) { freshFailed = true; }
		try {
			int r = live.app->applySettings(c.settings, c.algorithms);
			if (r == Application::SETTINGS_NEED_REBUILD) { std::cout << "REFUSED " << c.name << "\n"; ++errors; continue; }
			if (freshFailed) { std::cout << "FRESH FAILED, LIVE ACCEPTED " << c.name << "\n"; ++errors; continue; }
			now = live.run(words);
		}
		catch (...) {
			if (freshFailed) { ++same; continue; }               // both refuse this combination
			std::cout << "LIVE FAILED " << c.name << "\n"; ++errors; continue;
		}
		if (now == fresh) { ++same; continue; }
		++differ;
		std::cout << "DIFFERS " << c.name << "\n";
		std::istringstream a(fresh), b(now);
		std::string la, lb;
		for (int shown = 0; std::getline(a, la) && std::getline(b, lb) && shown < 2;)
			if (la != lb) { std::cout << "  fresh: " << la.substr(0, 160) << "\n  live:  " << lb.substr(0, 160) << "\n"; ++shown; }
	}
	// the user's settings file changes on disk (a typed fix was tuned): reloadSettings picks it up
	{
		live.app->applySettings(Settings(), "");
		const std::string dir = live.app->userDir(), file = dir + "parameters.ini";
		mkdir(dir.c_str(), 0755);
		for (int step = 0; step < 2; ++step) {
			if (step == 0) {
				std::ofstream out(file.c_str());
				out << "[DictionaryIndexConstants]\nDiffLastLetter = 0.3\nDictFreqWeight = 16\n\n[UserConfiguration]\n"
				    << "UserDefinedAlgorithmsSequence = KeyboardRulesList:LinearSimilarity;LettersMappingRulesList:SyntacticSimilarity;DictionaryIndex:SyntacticSimilarity;\n";
			}
			else remove(file.c_str());                     // and back
			int r = live.app->reloadSettings();
			std::string now = live.run(words), fresh = Engine(home, "", Settings()).run(words);
			const char *name = step == 0 ? "settings file written" : "settings file removed";
			if (r < 0) { std::cout << "RELOAD FAILED " << name << "\n"; ++errors; }
			else if (now == fresh) ++same;
			else { std::cout << "DIFFERS " << name << "\n"; ++differ; }
		}
		rmdir(dir.c_str());
	}
	std::cout << configs.size() + 2 << " configurations, " << words.size() << " words each: " << same << " identical, "
	          << differ << " different, " << errors << " errors; rebuild settings refused " << refusedOk
	          << (refusedBad ? ", NOT refused " + std::to_string(refusedBad) : std::string()) << "\n";
	return (differ || errors || refusedBad) ? 1 : 0;
}
