/*! \class ErrorReport
 *  \brief Error reporting and logging: Console, File (NT event log on Windows only).
 *  Reconstructed in the 2026 port from Log.cpp (the original header was missing).
 */
#ifndef __LOG_H__
#define __LOG_H__

#include "Constants.h"
#include "IniFileHandler.h"

#include <fstream>

namespace SpellChecker
{
	class TYPODLL_API ErrorReport
	{
	public:
		ErrorReport(const typo_string &install_dir, const IniFileNamespace::IniFile *messagesIniFile);
		virtual ~ErrorReport(){}
		virtual int report(const typo_string &id, const typo_string &err_message = S_EMPTY) = 0;

	protected:
		int composeReportString(const typo_string &id, typo_string &reportStr);

		typo_string _install_dir;
		const IniFileNamespace::IniFile *_messagesIniFile;
		bool _enabled;
		typo_string _fileName;
		typo_string DETAILED_DESCRIPTION;
	};

	class TYPODLL_API ConsoleReport : public ErrorReport
	{
	public:
		ConsoleReport(const typo_string &install_dir, const IniFileNamespace::IniFile *messagesIniFile)
			: ErrorReport(install_dir, messagesIniFile){}
		virtual int report(const typo_string &id, const typo_string &err_message = S_EMPTY);
	};

	class TYPODLL_API LogReport : public ErrorReport
	{
	public:
		LogReport(const typo_string &install_dir, const IniFileNamespace::IniFile *messagesIniFile)
			: ErrorReport(install_dir, messagesIniFile){}
		virtual int report(const typo_string &id, const typo_string &err_message = S_EMPTY);
	private:
		int renewStream(std::ofstream &rs);
	};
};

#endif //__LOG_H__
