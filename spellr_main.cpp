// spellr_main.cpp — command-line front end added in the 2026 port.
//
// The original project was built as Typo.dll and driven by a separate test
// executable that is not in the repository. This file plays that role.
//
//   fonetik [--home DIR] [--algorithms SEQ] word...    print suggestions for each word
//   fonetik [--home DIR] --benchmark                   run the benchmark from ini/testing.ini
//   fonetik [--home DIR] --learn PAIRS_FILE            learn from "misspelled,fixed" lines
//   fonetik [--home DIR] --fix MISSPELLING FIX         analyze a fix the user typed in (tuned; see FixAnalyzer.h)
//
// SEQ overrides the user profile's algorithm pipeline, e.g.
//   "LettersMappingRulesList:SyntacticSimilarity;DictionaryIndex:SyntacticSimilarity"

#include "ContextChecker.h"
#include <fstream>
#include "Application.h"
#include "FixAnalyzer.h"
#include "ISpellChecker.h"
#include "DictionaryIniConstants.h"

#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

using namespace SpellChecker;

static void usage()
{
	std::cerr <<
		"usage: fonetik [--home DIR] [--algorithms SEQ] [--top N] word...\n"
		"       fonetik [--home DIR] --benchmark\n"
		"       fonetik [--home DIR] --learn PAIRS_FILE\n"
		"       fonetik [--home DIR] --fix MISSPELLING FIX\n"
		"       fonetik [--home DIR] --context \"TEXT\"              real words used wrongly, from their neighbours\n"
		"       fonetik [--home DIR] --context-file FILE           the same for a file, one text per line, words already split\n"
		"       fonetik [--home DIR] --autofix-file FILE           for each word the fix that is nearly certain, or -\n"
		"DIR defaults to $SPELLR_HOME, then ./data\n";
}

extern "C" { int spellr_init(const char *); const char *spellr_check(const char *, int); const char *spellr_check_context(const char *); void spellr_shutdown(); }

int main(int argc, char **argv)
{
	std::string home = getenv("SPELLR_HOME") ? getenv("SPELLR_HOME") : "data";
	std::string algorithms, learnFile;
	std::string context, contextFile, autofixFile;
	bool benchmark = false;
	size_t top = 10;
	std::vector<std::string> words;

	for (int i = 1; i < argc; ++i) {
		std::string a = argv[i];
		if (a == "--home" && i + 1 < argc) home = argv[++i];
		else if (a == "--algorithms" && i + 1 < argc) algorithms = argv[++i];
		else if (a == "--learn" && i + 1 < argc) learnFile = argv[++i];
		else if (a == "--fix" && i + 2 < argc) { std::string miss = argv[++i]; std::string fix = argv[++i];
			std::cout << SpellChecker::analyzeFix(home, miss, fix) << "\n"; return 0; }
		else if (a == "--context" && i + 1 < argc) context = argv[++i];
		else if (a == "--context-file" && i + 1 < argc) contextFile = argv[++i];
		else if (a == "--autofix-file" && i + 1 < argc) autofixFile = argv[++i];
		else if (a == "--top" && i + 1 < argc) top = (size_t)atoi(argv[++i]);
		else if (a == "--benchmark") benchmark = true;
		else if (a == "-h" || a == "--help") { usage(); return 0; }
		else words.push_back(a);
	}
	if (!autofixFile.empty()) {
		if (spellr_init(home.c_str()) != 0) { std::cerr << "fonetik: cannot load " << home << "\n"; return 1; }
		std::ifstream lines(autofixFile.c_str());
		for (std::string word; lines >> word; ) {
			const std::string reply = spellr_check(word.c_str(), 1), first = "\"w\":\"";
			const size_t at = reply.find(first) + first.size();
			const bool certain = reply.find("\"certain\":true") != std::string::npos;
			std::cout << word << " " << (certain ? reply.substr(at, reply.find('"', at) - at) : "-") << "\n";
		}
		spellr_shutdown();
		return 0;
	}
	if (!context.empty() || !contextFile.empty()) {
		if (spellr_init(home.c_str()) != 0) { std::cerr << "fonetik: cannot load " << home << "\n"; return 1; }
		if (!context.empty()) {
			std::string words;
			for (const std::string &w : SpellChecker::ContextChecker::split(context)) words += w + " ";
			std::cout << spellr_check_context(words.c_str()) << "\n";
		}
		std::ifstream lines(contextFile.c_str());
		for (std::string line; std::getline(lines, line); ) std::cout << spellr_check_context(line.c_str()) << "\n";
		spellr_shutdown();
		return 0;
	}
	if (!benchmark && learnFile.empty() && words.empty()) { usage(); return 2; }

	try {
		// STD_OUT makes the speller write its output and benchmark files; plain lookups skip that.
		Application app(home, PRODUCTION, algorithms, S_EMPTY, benchmark ? STD_OUT : S_EMPTY);
		std::unique_ptr<IAbstractProduct> product(app.makeSpellChecker());
		ISpellChecker *speller = static_cast<ISpellChecker *>(product.get());
		if (!speller) throw std::runtime_error("no spell checker configured (check SpellCheckerType)");

		if (!learnFile.empty())
			return speller->add_correction(learnFile) == RET_FSUCCESS ? 0 : 1;

		if (benchmark) {
			IniFileNamespace::IniFile testing(home + SPELLR_PATH("\\ini\\testing.ini"));
			std::string in  = home + testing["BenchmarkTests"]["inPath"];
			std::string out = home + testing["BenchmarkTests"]["outPath"];
			return speller->spell_file(in, out) == RET_FSUCCESS ? 0 : 1;
		}

		for (size_t w = 0; w < words.size(); ++w) {
			std::string word = words[w];
			std::vector<ds_pair> suggestions;
			int rc = speller->spell_word(word, suggestions);
			std::cout << words[w] << ":";
			if (rc == RET_FFAILURE2) { std::cout << " (correct)\n"; continue; }
			for (size_t k = 0; k < suggestions.size() && k < top; ++k)
				std::cout << " " << suggestions[k].second << "(" << std::fixed << std::setprecision(0)
				          << suggestions[k].first << ")";
			std::cout << "\n";
		}
		return 0;
	}
	catch (const std::exception &e) { std::cerr << "fonetik: " << e.what() << "\n"; }
	catch (const std::string &s)    { std::cerr << "fonetik: " << s << "\n"; }
	catch (...)                     { std::cerr << "fonetik: unknown error\n"; }
	return 1;
}
