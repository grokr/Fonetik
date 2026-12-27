
#ifndef __WORDNETAPIHANDLER_H__
#define __WORDNETAPIHANDLER_H__

#include <iostream>
#include <string>
#include <stdlib.h>
using namespace std;

// 2026 port: WordNet (Princeton, C library) is optional. Build with -DSPELLR_WITH_WORDNET
// and link libWN to enable it; otherwise findWord() reports "not found" and the
// dictionary's use_wordnet parameter has no effect.
#ifdef SPELLR_WITH_WORDNET
extern "C" {
#include "wn.h"
}
extern "C" int wninit();
#endif

class WordNetApiHandler
{
public : 
	WordNetApiHandler(const char* filename="")://data.noun") : 
	   _filename(filename),_fp(NULL)
	   {	
#ifdef SPELLR_WITH_WORDNET
		   int ret = wninit();
		   if (ret) {
			   cout << "WordNet could not be started" << endl;
			   exit(ret);
		   }
#endif


		   /* TO CONTINUE HERE */
	   }	

	   ~WordNetApiHandler()
	   {
		   if (NULL != _fp)
			   fclose(_fp);
	   }

	   int findWord(char *word);
	   string _filename;
	   FILE *_fp;
};


#endif //__WORDNETAPIHANDLER_H__