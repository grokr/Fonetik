#include "IOManipulators.h"
#include "StringManipulators.h"
#include "IniFileHandler.h"
#include "LogConstants.h"
#include "Application.h"
#include "Log.h"
#include "ContainersManipulators.h"

#include <iterator>
#include <sstream>
#include <fstream>
#include <algorithm>
#include <vector>

using namespace IniFileNamespace;

IOManipulators::IOManipulators()
{}

void IOManipulators::trim(typo_string& str)
{
	typo_string str_copy = str;
	typo_string letters_set = UC_ALPHABET_EN_LOWER; 
	int lstrip = str_copy.find_first_of(letters_set);
	int rstrip = str_copy.find_last_of(letters_set);
	if ((lstrip > 0) && (rstrip > 0) && (rstrip != str_copy.size()+1))
		str = str.substr(lstrip, rstrip-lstrip+1);
}


int IOManipulators::io_read(const typo_string &filename, map<typo_string, typo_long_num> &m)
{
	ifstream is;
	is.open(filename.c_str());
	if (false == is.good())	{ 
		throw runtime_error(MSG_00006);
	}

	while (!is.eof()){ //add as parameter && ((int)m.size() < MaxNGramSize)){
		typo_string what; typo_long_num attr;
		is >> what; is >> attr;
		m.insert(m.begin(), pair<typo_string, typo_long_num>(what, attr));
	}
	is.close();
	return RET_FSUCCESS;
}
int IOManipulators::io_read(const typo_string &filename, map<sss_pair, typo_long_num> &m)
{
	ifstream is;
	is.open(filename.c_str());
	if (false == is.good())	{ 
		throw runtime_error(MSG_00006);
	}

	while (!is.eof()){ //add as parameter && ((int)m.size() < MaxNGramSize)){
		sss_pair next; typo_long_num freq;
		is >> next.first.first; is >> next.first.second; is >> next.second; is >> freq;
		m.insert(m.begin(), pair<sss_pair, typo_long_num>(next, freq));
	}
	is.close();
	return RET_FSUCCESS;
}

//synonymsMap expected format:  
//a1; a2; a3
//b1; b2; b3
int IOManipulators::io_read_synonymsMap(const typo_string &filename, synonymsDict &m) //map<typo_string,  int(index)>
{
	ifstream is;
	is.open(filename.c_str());
	if (false == is.good())	{ 
		throw runtime_error(MSG_00006);
	}
	
	int index=0;
	typo_string synonym;  
	si_pair synonym_pair; 
	is >> synonym; 
	trim(synonym); //remove BOM
	synonym_pair.first = synonym;
	synonym_pair.second = index;
	m.insert(synonym_pair);
	
	while (!is.eof())
	{ 
		char line[1024];
		is.getline(line, 1024);
		typo_string ending=S_SEMICOLON, new_word= S_EMPTY;
		stringstream ll(line);
		synonym = S_EMPTY;
		while (1){
			ll >> new_word;
			if (new_word == S_EMPTY)
				break;
			ending = new_word.substr(new_word.size()-1, 1);
			if (ending == S_SEMICOLON){
				if (synonym == S_EMPTY)
					m.insert(si_pair(new_word.substr(0, new_word.size()-1), index));
				else {
					synonym += C_SPACE;
					m.insert(si_pair(synonym + new_word.substr(0, new_word.size()-1), index));
					synonym = S_EMPTY;
				}
			}
			else {
				if (synonym.size()>0)
					synonym += C_SPACE;
				synonym+= new_word;
			}
			new_word= S_EMPTY;
		}
		m.insert(si_pair(synonym, index));
		index++;
	}

	is.close();
	return RET_FSUCCESS;
}

int IOManipulators::io_read(const typo_string &filename,  vector<typo_string> &vs)
{
	ifstream is;
	is.open(filename.c_str());
	if (false == is.good())	{ 
		throw runtime_error(MSG_00006);
	}

	while (!is.eof()){ //TODO add MaxDictSize parameter:  && ((int)(vs.size()) < MaxDictSize)){
		typo_string word; is >> word;
		vs.insert(vs.begin(), word);
	}
	is.close();
	return RET_FSUCCESS;
}

int IOManipulators::io_read(const typo_string &filename, typo_string &content )
{
	ifstream is;
	is.open(filename.c_str());
	if (false == is.good())	{ 
		throw runtime_error(MSG_00006);
	}

	typo_string s((istreambuf_iterator<typo_char>(is)), istreambuf_iterator<typo_char>());
	content = s;
	is.close();
	return RET_FSUCCESS;
}

int IOManipulators::io_read(const typo_string &_lmpath, map<typo_string, vector<typo_string>> &vs)
{
	ifstream is;
	is.open(_lmpath.c_str());
	if (false == is.good())	{ 
		throw runtime_error(MSG_00006);
	}

	typo_char buffer[LINE_SIZE];
	typo_string to_fix, sfixes, line;
	typo_long_num freq = D_ZERO;
	StringManipulators sm;

	while (!is.eof()){////TODO add MaxDictSize parameter: && ((int)vs.size() < MaxDictSize)){
		to_fix = S_EMPTY; sfixes=S_EMPTY;
		vector<typo_string> fixes;
		is.getline (buffer, LINE_SIZE);
		line = buffer;
		sm.getLeft(to_fix, line);
		sm.getRight(sfixes, line);
		if ((to_fix == S_EMPTY) || (sfixes == S_EMPTY))
			continue;
		sm.parseStringAppendToVector(sfixes, C_COMA, fixes);
		vs.insert(svs_pair(to_fix, fixes));	
	}
	is.close();
	return RET_FSUCCESS;
}

int IOManipulators::io_read(const typo_string &_lmpath,  map<typo_string, vector<si_pair>> &vs)
{
	ifstream is;
	is.open(_lmpath.c_str());
	if (false == is.good())	{ 
		throw runtime_error(MSG_00006);
	}

	typo_char buffer[LINE_SIZE];
	typo_string to_fix, sfixes, line;
	typo_long_num freq = D_ZERO;
	StringManipulators sm;

	while (!is.eof()){////TODO add MaxDictSize parameter: && ((int)vs.size() < MaxDictSize)){
		to_fix = S_EMPTY; sfixes=S_EMPTY;
		vector<si_pair> fixes;
		is.getline (buffer, LINE_SIZE);
		line = buffer;
		sm.getLeft(to_fix, line);
		sm.getRight(sfixes, line);
		if ((to_fix == S_EMPTY) || (sfixes == S_EMPTY))
			continue;
		sm.parseStringAppendToVector(sfixes, C_COMA, fixes);
		vs.insert(svpsi_pair(to_fix, fixes));	
	}
	is.close();
	return RET_FSUCCESS;
}

int IOManipulators::saveLettersMappings(const typo_string &filename,  
		map<typo_string, vector<si_pair>> &m, const typo_string &delim, bool erase)
	{
		ofstream os;

		if (erase)
			os.open(filename.c_str(), ios::out);
		else 
			os.open(filename.c_str(), ios::app);

		if (!os.good()){	
		
			return RET_FFAILURE;	
		}
		map<typo_string, vector<si_pair>>::iterator it = m.begin();  
		for (it = m.begin(); it != m.end(); it++){
			os << (*it).first;  
			os << S_SPACE;
			vector<si_pair> vv = (*it).second;
			vector<si_pair>::iterator it = vv.begin();
			for (; it != vv.end(); it++)
				os << (*it).first << C_COMA << (*it).second << C_SEMICOLON;
			os << delim; 
		}
		os.close();
		return RET_FSUCCESS;
	}

bool ReadFile::get_next(typo_string& next)
{
	return true;
}

/*
input: ecspresif proces litereche aksplorertin filosofi aspasheli welyiu akspireans artikol ebaut
output format: o="offset" l="word's length" s="suggestions"
<c o="0" l="9" s="1">ekspresif expressive express expressing expires expressed</c>

<?xml version="1.0" encoding="UTF-8"?>
<spellresult error="0" clipped="0" charschecked="91">
<c o="0" l="9" s="1">ekspresif expressive express expressing expires expressed</c>
<c o="10" l="6" s="0">prices process proses Price's price's</c>
<c o="17" l="9" s="0">literacy literate litterer loiterer litre</c>
<c o="27" l="12" s="0">exploration exploring accelerating exploiting explored</c>
<c o="40" l="8" s="0">Flossi falsify falsifier Folsom Flossie</c>
<c o="49" l="9" s="0">Aspell apishly waspishly Ispell spacial</c>
<c o="59" l="6" s="0">Weylin Vilyui wellie Welbie welly</c>
<c o="66" l="10" s="0">aspirins aspirin's Shakespeareans expires Esperanza</c>
<c o="77" l="7" s="1">article atrial articular atoll Utrillo</c>
<c o="85" l="5" s="1">about abut beaut Ebert beauty</c>
</spellresult>
*/
void XmlOutput::update(const typo_string &to_fix, const vector <ds_pair> &cand_list)
{
	ofs << "<c o=\"" << _offset << "\" l=\"" << to_fix.size() << "\" s=\"0\">";
	_offset += to_fix.size() + 1;

	vector<ds_pair>::const_iterator it=cand_list.begin(); 	
	for(it=cand_list.begin(); it != cand_list.end(); ++it){
		ofs << (*it).second << " " ;		
	}

	ofs << "</c>";

}
		

