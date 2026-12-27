// FixAnalyzer.h - tuned: learns from a fix the user typed in themself (Polisher's free-edit box).
//
// analyzeFix(home, misspelling, fix) finds out which algorithm, run on its own, could have
// suggested `fix`. If one could, it tries small changes to that algorithm's parameters (and to the
// shared DictionaryIndex re-weighting and filter) and keeps the first change that moves `fix` up
// without hurting this user's earlier fixes. Kept changes go to the per-user parameters.ini.
// If no algorithm suggests `fix`, or tuning cannot make it the first suggestion, the fix goes to
// the per-user NewAlgoDataFeed.txt: the material for designing new algorithms later.
//
// Per-user files, in <home>/users/<profile>/ (users/default/ for users/default.ini):
//   parameters.ini       this user's tuned values; override ini/parameters.ini
//   fixes.txt            "misspelling<TAB>fix" for every fix typed in; tuning must not hurt these
//   NewAlgoDataFeed.txt  fixes no current algorithm handles well (see the header in the file)
//
// Returns a JSON report (see FixAnalyzer.cpp). Runs the engine many times: seconds, not milliseconds.
#ifndef __FIXANALYZER_H__
#define __FIXANALYZER_H__

#include <string>

namespace SpellChecker {
	std::string analyzeFix(const std::string &home, const std::string &misspelling, const std::string &fix,
	                       int timeBudgetMs = 60000);
}

#endif
