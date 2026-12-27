// AutoFix.cpp - see AutoFix.h
#include "AutoFix.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>

namespace SpellChecker
{
	namespace {
		const int HASHES = 7;                                   // the same in tools/build_autofix.py
		bool endingLetter(char c) { return c == 's' || c == 'd' || c == 'n' || c == 'r' || c == 'y'; }
	}

	uint32_t crc32(const std::string &s)
	{
		static std::vector<uint32_t> table;
		if (table.empty())
			for (uint32_t i = 0; i < 256; ++i) {
				uint32_t c = i;
				for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
				table.push_back(c);
			}
		uint32_t crc = 0xFFFFFFFFu;
		for (unsigned char c : s) crc = table[(crc ^ c) & 255] ^ (crc >> 8);
		return ~crc;
	}

	bool differByEnding(const std::string &x, const std::string &y)
	{
		const std::string &a = x.size() <= y.size() ? x : y, &b = x.size() <= y.size() ? y : x;
		if (a.empty()) return false;
		if (a.size() < b.size()) return b.size() == a.size() + 1 && b.compare(0, a.size(), a) == 0 && endingLetter(b.back());
		return a.size() > 3 && a.compare(0, a.size() - 1, b, 0, b.size() - 1) == 0 && endingLetter(a.back()) && endingLetter(b.back());
	}

	bool AutoFix::load(const std::string &never, const std::string &always, const std::string &dictionary, const std::string &editCosts)
	{
		_loaded = false;
		_frequency.clear();
		std::ifstream data(never.c_str(), std::ios::binary);
		char mark[4]; unsigned char size[4];
		if (!data.read(mark, 4) || std::string(mark, 4) != "FAF1" || !data.read((char *)size, 4)) return false;
		_bits = size[0] | size[1] << 8 | size[2] << 16 | (uint32_t)size[3] << 24;
		if (_bits == 0 || _bits > 400000000u) return false;
		_table.assign(_bits / 8 + 1, 0);
		if (!data.read((char *)_table.data(), _table.size())) return false;
		std::ifstream words(dictionary.c_str());
		for (std::string line; std::getline(words, line); ) {
			const size_t semicolon = line.find(';');
			if (semicolon != std::string::npos) _frequency[line.substr(0, semicolon)] = (float)atof(line.c_str() + semicolon + 1);
		}
		_always.clear();
		std::ifstream list(always.c_str());
		for (std::string line; std::getline(list, line); ) {
			const size_t space = line.find(' ');
			if (!line.empty() && line[0] != '#' && space != std::string::npos) _always[line.substr(0, space)] = line.substr(space + 1);
		}
		return _loaded = !_frequency.empty() && _slips.load(editCosts);
	}

	std::string AutoFix::always(const std::string &word) const
	{
		const auto it = _always.find(word);
		return it == _always.end() ? std::string() : it->second;
	}

	bool AutoFix::inUse(const std::string &word) const
	{
		const uint32_t a = crc32(word), b = crc32("#" + word) | 1;
		for (int k = 0; k < HASHES; ++k) {
			const uint32_t p = (a + (uint32_t)k * b) % _bits;
			if (!(_table[p >> 3] >> (p & 7) & 1)) return false;
		}
		return true;
	}

	bool AutoFix::certain(const std::string &word, const std::vector<ds_pair> &suggestions, const Limits &limits) const
	{
		if (!_loaded || suggestions.empty() || word.size() < 3) return false;
		auto plain = [](const std::string &s) { return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return c >= 'a' && c <= 'z'; }); };
		const std::string &fix = suggestions[0].second;
		if (!plain(word) || !plain(fix) || differByEnding(word, fix)) return false;
		if (suggestions.size() > 1 && !(suggestions[1].first < limits.secondScore * suggestions[0].first / 100)) return false;
		const auto frequency = _frequency.find(fix);
		if (frequency == _frequency.end() || !(frequency->second > limits.frequency)) return false;
		// three letters: only a swap ("teh"), too many short names and abbreviations look like something else
		if (word.size() == 3 && !(fix.size() == 3 && std::is_permutation(word.begin(), word.end(), fix.begin()))) return false;
		return _slips.editCost(fix, word) < limits.slipCost && !inUse(word);
	}
}
