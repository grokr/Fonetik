#include "WordNetAPIHandler.h"

int WordNetApiHandler::findWord(char *token)
{
#ifdef SPELLR_WITH_WORDNET
	return (in_wn(token, ALL_POS));
#else
	return 0;
#endif// || in_wn(token, VERB) || in_wn(token, ADJECTIVE)|| in_wn(token, ADVERB));

}