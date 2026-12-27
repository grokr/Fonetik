#ifndef __SENTENCENGRAMBUILDER_H__
#define __SENTENCENGRAMBUILDER_H__

#include "IDictionaryBuilder.h"
#include "Application.h"
#include <map>

#pragma warning(push)
#pragma warning(disable:4251)

namespace SpellChecker
{



class TYPODLL_API SentenceNGramBuilder : public IDictionaryBuilder{

	
private:
	Application *_pSimplePipeBuilder; 
	SentenceNGram _sssi_NGram; 
	typo_string _infile, _outfile;

public:
//
	SentenceNGramBuilder( const typo_string &infile, const typo_string &outfile, 
		AbstractApplicationInterface *pipeBuilder): _infile(infile), _outfile(outfile), 
		_pSimplePipeBuilder(static_cast<Application *>(pipeBuilder)){}
	virtual ~SentenceNGramBuilder(){ 
		_sssi_NGram.erase(_sssi_NGram.begin(), _sssi_NGram.end());
	}
	
	virtual int build();


private:	
	
};

#pragma warning(pop)

};
#endif //__SENTENCENGRAMBUILDER_H__