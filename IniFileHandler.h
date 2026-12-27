// IniFileHandler.h - reads .ini files: [section] lines followed by "key = value" lines.
#ifndef __INIFILEHANDLER_H__
#define __INIFILEHANDLER_H__

#include "Constants.h"
#include "IniFileConstants.h"
#include "LogConstants.h"
#include "data_types.h"

#include <map>

namespace IniFileNamespace {

	// Names with their contents, sorted by name. Reading a name that is not there gives an empty value.
	template <typename Value>
	class Named {
	public:
		typedef std::map<typo_string, Value> storage_t;

		Value &operator[](const typo_string &name) { return _items[name]; }
		const Value &operator[](const typo_string &name) const {
			static const Value nothing = Value();
			const auto found = _items.find(name);
			return found == _items.end() ? nothing : found->second;
		}
		const storage_t &items() const { return _items; }

	private:
		storage_t _items;
	};

	typedef Named<typo_string> INISection;
	typedef Named<INISection> INIBase;

	class IniFile : public INIBase {
	public:
		IniFile() {}
		// throws MSG_00031 (a string) if there is no such file, runtime_error(MSG_00032..36) for a line it can't read
		explicit IniFile(const typo_string &path);
	};
}
#endif //__INIFILEHANDLER_H__
