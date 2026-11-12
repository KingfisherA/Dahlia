#include<string>
#include<vector>

#include "Dahlia/Tools/Strings.h"

//
//

namespace DH::Strings
{
	bool Replace(std::string &str, const std::string_view from, const std::string_view to)
	{
		size_t start_pos = str.find(from);
		if (start_pos == std::string::npos)
			return false;
		str.replace(start_pos, from.length(), to);
		return true;
	}

	std::vector<std::string> Split(const std::string_view s,
								   const char seperator)
	{
		std::vector<std::string> output;
		std::string_view::size_type prev_pos = 0, pos = 0;

		while ((pos = s.find(seperator, pos)) != std::string::npos)
		{
			std::string substring(s.substr(prev_pos, pos - prev_pos));

			if (substring != "")
				output.push_back(substring);

			prev_pos = ++pos;
		}

		output.push_back(s.substr(prev_pos, pos - prev_pos).data()); // Last word
		return output;
	}

	std::vector<std::string> Split(const std::string_view s,
								   const std::string_view seperator)
	{
		std::vector<std::string> output;
		std::string_view::size_type prev_pos = 0, pos = 0;

		while ((pos = s.find(seperator, pos)) != std::string::npos)
		{
			std::string substring(s.substr(prev_pos, pos - prev_pos));

			if (substring != "")
				output.push_back(substring);

			prev_pos = ++pos;
		}

		output.push_back(s.substr(prev_pos, pos - prev_pos).data()); // Last word
		return output;
	}

	void FindAll(const std::string_view str, const std::string_view searchPhrase, std::vector<size_t> &results)
	{
		size_t offset = 0;
		while ((offset = str.find(searchPhrase, offset)) != str.npos)
		{
			results.push_back(offset);
		}
	}

	std::u32string DecodeUTF8(const std::string_view utf8)
	{
		constexpr char32_t REPLACEMENT = 0xFFFD;
		std::u32string out;
		out.reserve(utf8.size());

		size_t i = 0;
		while (i < utf8.size())
		{
			const auto lead = (unsigned char)utf8[i];
			size_t length;
			char32_t cp;
			char32_t min;
			if (lead < 0x80) { out.push_back(lead); i++; continue; }
			else if ((lead & 0xE0) == 0xC0) { length = 2; cp = lead & 0x1F; min = 0x80; }
			else if ((lead & 0xF0) == 0xE0) { length = 3; cp = lead & 0x0F; min = 0x800; }
			else if ((lead & 0xF8) == 0xF0) { length = 4; cp = lead & 0x07; min = 0x10000; }
			else { out.push_back(REPLACEMENT); i++; continue; }

			size_t j = 1;
			for (; j < length && i + j < utf8.size(); j++)
			{
				const auto next = (unsigned char)utf8[i + j];
				if ((next & 0xC0) != 0x80)
					break;
				cp = (cp << 6) | (next & 0x3F);
			}

			if (j != length)
			{
				// Truncated: skip only the bytes that were part of the sequence
				out.push_back(REPLACEMENT);
				i += j;
				continue;
			}
			if (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
				cp = REPLACEMENT;
			out.push_back(cp);
			i += length;
		}
		return out;
	}
}
