/*! \class StringManipulators
 *  \brief String parsing helpers used by ini/rule-file loaders and the spell pipeline.
 *  Reconstructed in the 2026 port from StringManipulators.cpp (the original header was missing).
 */
#ifndef __STRINGMANIPULATORS_H__
#define __STRINGMANIPULATORS_H__

#include "Constants.h"
#include <vector>

namespace SpellChecker
{
	class TYPODLL_API StringManipulators
	{
	public:
		int getLeft(typo_string& left, const typo_string& line);
		typo_string getLeft(const typo_string& line, const typo_char& DELIMITER);
		int getRight(typo_string& right, const typo_string& line);
		typo_string getRight(const typo_string& line, const typo_char& DELIMITER);
		int format(typo_string& date);
		int trim(typo_string& to_trim);
		int trim(typo_string& to_trim, const typo_string& trimOf);
		int removeSpecialCharacters(typo_string& to_trim, const typo_string& trimOf);
		int parseStringAppendToVector(const typo_string &algList, const typo_char& DELIMITER, vector<typo_string> &seq);
		int parseStringAppendToVector(const typo_string &in, const typo_char& delimiter, vector<si_pair> &seq);
		int parseMappings(const typo_string &in, const typo_char& delimiter, typo_string &str1, typo_string &str2);
		int getNext(const typo_string &algList, const typo_char& DELIMITER, int& off, typo_string& next);
		int extract_sentence_ending(typo_string& str, typo_string& ending);
		void trim_SpellerImpTestAllAlgorithms(typo_string& str, const typo_string& in_out);
		int has_punctuation(typo_string& str);
		int extract_punctuation(typo_string& str, typo_string& ending);
	};
};

#endif //__STRINGMANIPULATORS_H__
