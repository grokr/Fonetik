// AutoFix.h - decides whether a suggestion is certain enough to replace the word without asking.
// Common misspellings with one meaning ("teh") are listed in config/autofixAlways_<lang>.txt and are always certain.
// For other words all of these must hold ([AutoFixConstants] in parameters.ini):
//   - the second suggestion scores far lower than the first (MaxSecondScore, first = 100)
//   - the slip is a likely one (MaxSlipCost, see NoisyChannel.h) and the word meant is not rare (MinFrequency, 1-10)
//   - the two words differ by more than an ending ("hunters" may be right even if only "hunter" is known)
//   - the word is not in config/autofixNever_<lang>.bin: words in use that the dictionary does not have
//     ("neighbours", names). Without that file nothing is certain. Made by tools/build_autofix.py.
#ifndef __AUTO_FIX_H__
#define __AUTO_FIX_H__

#include "NoisyChannel.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace SpellChecker
{
	class AutoFix
	{
	public:
		struct Limits { double secondScore = 0, slipCost = 0, frequency = 0; };

		AutoFix() : _loaded(false), _bits(0) {}
		bool load(const std::string &never, const std::string &always, const std::string &dictionary, const std::string &editCosts);
		// `suggestions` best first, as the engine ranked them
		bool certain(const std::string &word, const std::vector<ds_pair> &suggestions, const Limits &limits) const;

		// the word meant by a listed misspelling, or an empty string
		std::string always(const std::string &word) const;

	private:
		bool inUse(const std::string &word) const;

		bool _loaded;
		uint32_t _bits;
		std::vector<unsigned char> _table;                      // Bloom filter
		std::unordered_map<std::string, float> _frequency;
		std::unordered_map<std::string, std::string> _always;
		NoisyChannel _slips;
	};

	uint32_t crc32(const std::string &s);                       // the same as Python's zlib.crc32
	bool differByEnding(const std::string &a, const std::string &b);	// exist/exists, formated/formats
}
#endif
