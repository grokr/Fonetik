#ifndef __KEYBOARDRULESLISTALG_H__
#define __KEYBOARDRULESLISTALG_H__

#include "IDictionary.h"
#include "IOManipulators.h"
#include "Application.h"
#include "DictionaryIndex.h"

namespace SpellChecker
{


class KeysSwappingRules: public IRulesList{

	Application *_pSimplePipeBuilder; 
public:
	

	KeysSwappingRules(Application *mf, const typo_string &d);

	virtual ~KeysSwappingRules(){
		if (!_keys_map.empty())
		_keys_map.erase(_keys_map.begin(), _keys_map.end());
	}
	virtual typo_string getID(){return _GUID;}
	virtual int getSuggestions(const typo_string &to_fix, vector<ds_pair> &res, Filter &filter);
	virtual int add_correction(const typo_string &w, const typo_string &f){return RET_FFAILURE;};
	virtual void reloadParameters();

private:

	int _only_exact_match_counts;


	DictionaryIndex *_pDict;
	int load_KeysSwappingRules();

	typo_string _kmpath;
	typo_string _GUID;
	map<typo_char, typo_string> _keys_map;
	typo_string name;
	typo_string description;
	typo_string domain;
	int _MaxDictSize;
};
};





#endif //__KEYBOARDRULESLISTALG_H__
