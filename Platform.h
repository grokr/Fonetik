/*! \file Platform.h
 *  \brief Portability layer added in the 2026 port (replaces <TCHAR.H>, DllExports.h,
 *         and the MSVC-only CRT functions the original Visual Studio 2008 build relied on).
 */
#ifndef __PLATFORM_H__
#define __PLATFORM_H__

#include <cstddef>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>

// The original was built as an ANSI (non-UNICODE) Windows DLL, so _TCHAR was char.
typedef char _TCHAR;
#ifndef _T
#define _T(x) x
#endif

// DLL export macro: the port builds a static library, so it expands to nothing.
#ifndef TYPODLL_API
#define TYPODLL_API
#endif

// MSVC warning pragmas are harmless elsewhere, but silence "unknown pragma" noise.
#if !defined(_MSC_VER)
#pragma GCC diagnostic ignored "-Wunknown-pragmas"
#endif

// Paths in the original were written Windows-style ("\\config\\dict_"). SPELLR_PATH keeps
// them readable in the source and converts them to the native separator.
inline std::string SPELLR_PATH(const char *windowsPath)
{
	std::string p(windowsPath);
#if !defined(_WIN32)
	for (std::string::size_type i = 0; i < p.size(); ++i)
		if (p[i] == '\\') p[i] = '/';
#endif
	return p;
}

#endif // __PLATFORM_H__
