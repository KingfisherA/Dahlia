#pragma once

#include "Dahlia/Tools/Tools-API.h"
#include <vector>
#include <string>
#include <string_view>

namespace DH::Strings
{
	DH_TOOLS_API bool Replace(std::string &str, const std::string_view from, const std::string_view to);

	DH_TOOLS_API std::vector<std::string> Split(const std::string_view s,
								   const char seperator);

	DH_TOOLS_API std::vector<std::string> Split(const std::string_view s,
								   const std::string_view seperator);

	DH_TOOLS_API void FindAll(const std::string_view str, const std::string_view searchPhrase, std::vector<size_t> &results);

	// Decodes UTF-8 into code points. Malformed or truncated sequences, overlong encodings,
	// surrogates and values above U+10FFFF each decode to U+FFFD (the replacement character).
	DH_TOOLS_API std::u32string DecodeUTF8(const std::string_view utf8);
}