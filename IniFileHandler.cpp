#include "IniFileHandler.h"

#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace IniFileNamespace {

	static typo_string withoutSpaces(const typo_string &text)
	{
		const char *const spaces = " \t\r\n\v\f";
		const size_t from = text.find_first_not_of(spaces);
		return from == typo_string::npos ? typo_string() : text.substr(from, text.find_last_not_of(spaces) - from + 1);
	}

	IniFile::IniFile(const typo_string &path)
	{
		std::ifstream file(path.c_str());
		if (!file) {
			std::cerr << "ini not found: " << path << std::endl;
			throw MSG_00031;
		}
		INISection *section = nullptr;
		typo_string raw;
		for (bool first = true; std::getline(file, raw); first = false) {
			if (first && raw.compare(0, 3, "\xEF\xBB\xBF") == 0) raw.erase(0, 3);	// mark that some Windows editors write
			const typo_string line = withoutSpaces(raw);
			if (line.empty()) continue;
			if (line.front() == '[' && line.back() == ']') {
				const typo_string name = line.substr(1, line.size() - 2);
				if (name.find_first_of("[]") != typo_string::npos) throw std::runtime_error(MSG_00032);
				if (withoutSpaces(name).empty()) throw std::runtime_error(MSG_00033);
				section = &(*this)[withoutSpaces(name)];
				continue;
			}
			if (!section) throw std::runtime_error(MSG_00034);
			const long equalSigns = std::count(line.begin(), line.end(), '=');
			if (equalSigns != 1) throw std::runtime_error(equalSigns ? MSG_00036 : MSG_00035);
			const size_t at = line.find('=');
			(*section)[withoutSpaces(line.substr(0, at))] = withoutSpaces(line.substr(at + 1));
		}
	}
}
