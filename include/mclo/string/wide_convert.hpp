#pragma once

#include <string>
#include <string_view>

namespace mclo
{
	/// @brief Converts a UTF-8 narrow string to a wide string.
	/// @param str The UTF-8 narrow string to convert.
	/// @return The converted wide string.
	/// @throws std::length_error on Windows if @p str exceeds @c INT_MAX bytes.
	/// @throws std::system_error if @p str contains invalid UTF-8 sequences.
	[[nodiscard]] std::wstring to_wstring( const std::string_view str );

	/// @brief Converts a wide string to a UTF-8 narrow string.
	/// @param str The wide string to convert.
	/// @return The converted UTF-8 narrow string.
	/// @throws std::length_error on Windows if @p str exceeds @c INT_MAX code units.
	/// @throws std::system_error if @p str contains invalid wide character sequences (such as unpaired surrogates).
	[[nodiscard]] std::string from_wstring( const std::wstring_view str );
}
