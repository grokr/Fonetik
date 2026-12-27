#pragma warning (disable:4018)

#ifdef _TESTING
#include "TestSpellerBenchmark.h"
#endif

#include "SpellerTrainer.h"
#include "IDictionary.h"
#include "SimplePipeBuilder.h"
#include "StringManipulators.h"

#include "LogConstants.h"

#include <istream>
#include <fstream>
#include <list>
#include <iterator> //?
#include <algorithm>  //?


SpellerTrainer::SpellerTrainer(SimplePipeBuilder *mp):_pSimplePipeBuilder(mp)
{
	_SafeFall = atoi(((*_pSimplePipeBuilder->paramSet_inifile)[ALG_CONSTANTS_SECTION][SAFE_FALL]).c_str());
	_pDict=static_cast<DictionaryIndex *>(_pSimplePipeBuilder->getContainer(DICTIONARY_INDEX, S_EMPTY));
	if (_pDict == NULL) throw runtime_error(MSG_00006);	
	txtOutFileName = output_txt_filename;
	xmlOutFileName = output_xml_filename;
}

int SpellerTrainer::do_spell_word(typo_string &to_fix, vector<ds_pair> &cand_list)
{
	list<ssi_pair>::iterator alg_it = _pSimplePipeBuilder->getContainerNamesList()->begin();
	IDictionary *pit = NULL;
	Filter f0(D_HALF);
	if (_pDict->find(to_fix) != RET_FIND_NOT_FOUND) 
	{
		return RET_FSUCCESS;
	} 
	for (alg_it = _pSimplePipeBuilder->getContainerNamesList()->begin(); 
		alg_it != _pSimplePipeBuilder->getContainerNamesList()->end(); ++alg_it)
	{	//added second argument, test it; maybe better S_EMPTY
		pit = static_cast<IDictionary *>(_pSimplePipeBuilder->getContainer((*alg_it).first.first, (*alg_it).first.second));
		if (pit->getSuggestions(to_fix, cand_list, f0) == RET_FFAILURE){ 	
		} 	
			_pDict->filterOutSuggestions(to_fix, cand_list, f0);
	}
	if (_SafeFall && cand_list.empty()){ //safe fall: none algorithm succeeded or no algorithm defined or valid
		_pDict->getSuggestions(to_fix, cand_list, f0);
	}

	return RET_FSUCCESS;
}
int SpellerTrainer::do_spell_file(const typo_string &input_file, const typo_string &outFilePath)
{
	ifstream infile;
	infile.open(input_file.c_str());
	if (false == infile.good()){
		_pSimplePipeBuilder->getLog()->report(MSG_00013, input_file);
		return RET_FFAILURE;
	}

	Output txtOutput(outFilePath + txtOutFileName);
	if (false == txtOutput._bIsGood){
		_pSimplePipeBuilder->getLog()->report(MSG_00014, outFilePath + txtOutFileName);
		return RET_FFAILURE;
	}

	while (! infile.eof())
	{
		typo_string to_fix = S_EMPTY;
		typo_string punctuation = S_EMPTY;
		recursiveFetchWord(to_fix, punctuation, infile);
		if (to_fix.size() < 2)
		{
			txtOutput.update(to_fix, punctuation);
			to_fix = S_EMPTY;
			continue;
		}
		vector<ds_pair> cand_list;
		do_spell_word(to_fix, cand_list);
		if (punctuation == S_EMPTY)	
			punctuation = S_SPACE;
		txtOutput.update(to_fix, punctuation, cand_list);
	}
	return RET_FSUCCESS;	
}

void SpellerTrainer::recursiveFetchWord(typo_string &to_fix, typo_string &punctuation, ifstream& infile)
{
	if (infile.good())
	{
		char c = infile.get();
		if (isalpha(c)){
			to_fix += c;
			recursiveFetchWord(to_fix, punctuation, infile);
		}
		else{
			if (c == 13) recursiveFetchWord(to_fix, punctuation, infile);
			else if (c == 10) punctuation += "\n";
			else if (c == -1) punctuation += S_SPACE;
			else punctuation += c;
		}
	}
}

int SpellerTrainer::run(const typo_string &to_fix, vector<ds_pair> &cand_list, typo_long_num &top_sim)
{
	list<ssi_pair>::iterator alg_it = _pSimplePipeBuilder->getContainerNamesList()->begin();
	ss_pair WinnerAlgName;
	typo_long_num WinnerSimilarity=D_ZERO;
		
	for (;
		alg_it != _pSimplePipeBuilder->getContainerNamesList()->end(); 
			++alg_it
		){
		
		//to be used by TestSpellerBenchmark::updateTimePlotHtml()
		ss_pair ss = (*alg_it).first;
		typo_string algName = ss.first + S_COLON + ss.second;

		Filter f0(top_sim);
		//added second argument, test it; maybe better S_EMPTY
		IDictionary* cont = static_cast<IDictionary *>(_pSimplePipeBuilder->getContainer(ss.first, ss.second));

		if (cont->getSuggestions(to_fix, cand_list, f0) == RET_FFAILURE){
			//TODO retrive this code
			///cannot ruun with this algorithm, try to continue with other
			continue;
		}
		top_sim = f0.sim();
		if (top_sim >= _pSimplePipeBuilder->_TopSim) {
			(*alg_it).second++;
			return RET_FSUCCESS;
		}
		if (top_sim > WinnerSimilarity)
			WinnerAlgName = ss;
	}
	_pSimplePipeBuilder->getContainerNamesListWrapper()->increaseRating(WinnerAlgName);

	return 0;
}
