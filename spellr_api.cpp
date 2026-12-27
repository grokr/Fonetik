// spellr_api.cpp — a small C interface to the engine, used by the WebAssembly build
// (Polisher Gmail extension) and usable from any other language.
//
//   spellr_init(home)          load ini files, dictionary and rules from folder `home`; 0 = ok
//   spellr_check(word, max)    JSON: {"word":"..","correct":true} or
//                              {"word":"..","correct":false,"suggestions":[{"w":"..","s":93.0},...]}
//                              and "certain":true when the first suggestion is nearly certain (see AutoFix.h)
//   spellr_check_context(words)
//                              real words used wrongly, found from their neighbours (see ContextChecker.h).
//                              `words`: the text's words in order, separated by spaces, with "." for a break
//                              and "*" for anything that is not a plain word. JSON:
//                              {"issues":[{"i":4,"word":"form","suggestions":[{"w":"from","s":4.8},...]},...]}
//                              i = position in `words`; s = log-odds that this word was meant
//   spellr_context_doubts(words, lowest)
//                              the same, but reports every word whose best fix has log-odds above `lowest`: for a
//                              second opinion (Chrome's Proofreader), not to be shown as it is
//   spellr_learn(miss, fix)    learn from one correction (the user picked `fix` for `miss`); 0 = ok.
//                              From then on `fix` is the first suggestion for `miss`.
//   spellr_analyze_fix(home, miss, fix, budget_ms)
//                              JSON report on a fix the user typed in themself: which algorithm could
//                              have suggested it, the per-user tuning kept, or the NewAlgoDataFeed.txt
//                              entry (see FixAnalyzer.h). Runs its own engines; call it with no engine
//                              initialized in this module (Polisher runs it in a separate worker).
//   spellr_reload_settings()   re-read this user's settings files (users/<user>/parameters.ini, ...)
//                              and apply them to the running engine without reloading it, so learned
//                              corrections are kept. >= 0: number of settings changed; -1: a setting
//                              that shapes the loaded data changed, call spellr_init again; -2: error
//   spellr_shutdown()          free everything (learned rules are written back to `home`)

#include "Application.h"
#include "ContextChecker.h"
#include "AutoFix.h"
#include "ISpellChecker.h"
#include "FixAnalyzer.h"
#include "Constants.h"

#include <algorithm>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace SpellChecker;

namespace {
	std::unique_ptr<Application> g_app;
	std::unique_ptr<IAbstractProduct> g_speller;
	std::unique_ptr<ContextChecker> g_context;	// loaded at the first use
	std::unique_ptr<AutoFix> g_autofix;
	std::string g_home, g_result;
	// The pipeline's final re-weighting can rank a learned correction below similar-looking words
	// ("importent": imported 100, important 99.8). A correction this user chose is put first.
	std::map<std::string, std::string> g_learned;

	ISpellChecker *speller() { return static_cast<ISpellChecker *>(g_speller.get()); }

	std::string jsonString(const std::string &s)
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

	// lowest: report from these log-odds on; null = the trained threshold and the user's caution
	const char *checkContext(const char *words, const double *lowest)
	{
		std::ostringstream os;
		os << "{\"issues\":[";
		try {
			IniFileNamespace::IniFile *ini = g_app ? g_app->paramSet_inifile : nullptr;
			if (ini && words && atoi((*ini)["ContextConstants"]["Enabled"].c_str())) {
				if (!g_context) {
					const std::string end = "en" + std::string(TXT_EXT);
					g_context.reset(new ContextChecker);
					g_context->load(g_home + contextCountsFileName + "en.bin", g_home + contextModelFileName + end,
					                g_home + curentDictionaryFileName + end, g_home + editCostsFileName + end);
				}
				std::istringstream is(words);
				std::vector<std::string> list;
				for (std::string w; is >> w; ) list.push_back(w);
				const double caution = lowest ? *lowest - g_context->threshold() : atof((*ini)["ContextConstants"]["Caution"].c_str());
				const char *comma = "";
				for (const ContextChecker::Issue &issue : g_context->check(list, caution)) {
					os << comma << "{\"i\":" << issue.position << ",\"word\":" << jsonString(list[issue.position]) << ",\"suggestions\":[";
					for (size_t k = 0; k < issue.fixes.size(); ++k)
						os << (k ? "," : "") << "{\"w\":" << jsonString(issue.fixes[k].word) << ",\"s\":" << issue.fixes[k].score << "}";
					os << "]}";
					comma = ",";
				}
			}
			os << "]}";
		}
		catch (...) { g_result = "{\"error\":\"exception\"}"; return g_result.c_str(); }
		g_result = os.str();
		return g_result.c_str();
	}
}

extern "C" {

int spellr_init(const char *home)
{
	try {
		g_speller.reset();
		g_app.reset(new Application(home, PRODUCTION));
		g_speller.reset(g_app->makeSpellChecker());
		g_context.reset();
		g_home = home;
		g_autofix.reset(new AutoFix);
		const std::string end = "en" + std::string(TXT_EXT);
		g_autofix->load(g_home + autofixNeverFileName + "en.bin", g_home + autofixAlwaysFileName + end,
		                g_home + curentDictionaryFileName + end, g_home + editCostsFileName + end);
		return g_speller ? 0 : 1;
	}
	catch (...) {
		g_speller.reset();
		g_app.reset();
		return 1;
	}
}

const char *spellr_check(const char *word, int maxSuggestions)
{
	std::ostringstream os;
	os << "{\"word\":" << jsonString(word ? word : "");
	if (!speller() || !word) { os << ",\"error\":\"not initialized\"}"; g_result = os.str(); return g_result.c_str(); }
	try {
		std::string w(word);
		std::vector<ds_pair> suggestions;
		g_app->resetContainerPtr();
		int rc = speller()->spell_word(w, suggestions);
		bool certain = false;
		if (rc != RET_FFAILURE2 && w == word) {
			IniFileNamespace::IniFile &ini = *g_app->paramSet_inifile;
			AutoFix::Limits limits;
			limits.secondScore = atof(ini["AutoFixConstants"]["MaxSecondScore"].c_str());
			limits.slipCost = atof(ini["AutoFixConstants"]["MaxSlipCost"].c_str());
			limits.frequency = atof(ini["AutoFixConstants"]["MinFrequency"].c_str());
			const std::string listed = g_autofix ? g_autofix->always(w) : std::string();
			if (!listed.empty()) {
				suggestions.erase(std::remove_if(suggestions.begin(), suggestions.end(),
					[&](const ds_pair &p) { return p.second == listed; }), suggestions.end());
				suggestions.insert(suggestions.begin(), ds_pair(D_HUNDRED, listed));
				certain = true;
			}
			else certain = g_autofix && g_autofix->certain(w, suggestions, limits);
		}
		auto learned = g_learned.find(w);
		if (rc != RET_FFAILURE2 && learned != g_learned.end()) {
			certain = certain && suggestions[0].second == learned->second;
			auto same = [&](const ds_pair &p) { return p.second == learned->second; };
			suggestions.erase(std::remove_if(suggestions.begin(), suggestions.end(), same), suggestions.end());
			suggestions.insert(suggestions.begin(), ds_pair(D_HUNDRED, learned->second));
		}
		if (rc == RET_FFAILURE2) os << ",\"correct\":true}";
		else {
			os << ",\"correct\":false," << (certain ? "\"certain\":true," : "") << "\"suggestions\":[";
			for (size_t i = 0; i < suggestions.size() && (int)i < maxSuggestions; ++i)
				os << (i ? "," : "") << "{\"w\":" << jsonString(suggestions[i].second) << ",\"s\":" << suggestions[i].first << "}";
			os << "]}";
		}
	}
	catch (...) { os << ",\"error\":\"exception\"}"; }
	g_result = os.str();
	return g_result.c_str();
}

const char *spellr_check_context(const char *words) { return checkContext(words, nullptr); }

const char *spellr_context_doubts(const char *words, double lowest) { return checkContext(words, &lowest); }

int spellr_learn(const char *misspelled, const char *fixed)
{
	if (!speller() || !misspelled || !fixed) return 1;
	g_learned[misspelled] = fixed;
	try { return speller()->add_correction(misspelled, fixed) == RET_FSUCCESS ? 0 : 1; }
	catch (...) { return 1; }
}

const char *spellr_analyze_fix(const char *home, const char *misspelling, const char *fixed, int budgetMs)
{
	g_result = analyzeFix(home ? home : "", misspelling ? misspelling : "", fixed ? fixed : "", budgetMs > 0 ? budgetMs : 60000);
	return g_result.c_str();
}

int spellr_reload_settings()
{
	if (!g_app) return -2;
	try { return g_app->reloadSettings(); }
	catch (...) { return -2; }
}

void spellr_shutdown()
{
	g_learned.clear();
	g_context.reset();
	g_autofix.reset();
	g_speller.reset();
	g_app.reset();
}

}
