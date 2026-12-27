#ifndef __DLLCOMMUNICATION_H__
#define __DLLCOMMUNICATION_H__

#include <iostream>
#include "Platform.h"

#ifdef __cplusplus
extern "C" {
#endif


// MYDATACOLLECTION is a kind of a "opaque handle"
// to a data collection instance.
// An handle uniquely identifies the collection instance.
class MyData
{
public:
	MyData(){}
	MyData(const MyData& data)
	{
		*this = data;
	} 
	MyData& operator=(const MyData& data)
	{
		installDir = data.installDir;
		runningMode = data.runningMode;
		compFuncName = data.compFuncName;
		perfReport = data.perfReport;
		outputType = data.outputType;
		listSize = data.listSize;
	}
	// I would prefer exposing Get/Set methods
	// instead of "raw" data members here...
	std::string installDir;
	const _TCHAR *runningMode;
	std::string compFuncName;
	std::string perfReport;
	std::string outputType;
	int listSize;
};


typedef class  MyData* MYDATA;
// Creates an instance of the collection; returns its handle
 MYDATA MyData_Create( );

// Cleanups an instance of data collection, given its handle
 void MyData_Destroy(MYDATA x);

//....
//.... other "methods" (MyDataCollection_Xxxxxx) prototypes here
//....


#ifdef __cplusplus
}; // extern "C"
#endif

#endif //__DLLCOMMUNICATION_H__