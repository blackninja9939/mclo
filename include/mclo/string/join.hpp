#pragma once

#include "mclo/string/concatenate.hpp"
#include "mclo/string/string_view_type.hpp"

#include <concepts>
#include <iterator>
#include <ranges>
#include <string>

namespace mclo
{
	/// @brief Joins the elements of the range [@p first, @p last) into a string separated by @p delimiter.
	/// @details Each element is converted as by @ref append_string, so non-string elements such as numbers are
	/// formatted automatically. The result is pre-sized when the iterators form a forward range of string-like values.
	/// @tparam String The string type to build.
	/// @param first Iterator to the first element.
	/// @param last Sentinel marking the end of the range.
	/// @param delimiter The separator inserted between consecutive elements.
	/// @return A @p String containing the joined elements.
	template <typename String = std::string, std::input_iterator It, std::sentinel_for<It> Sentinel>
	[[nodiscard]] constexpr String join_string( It first, Sentinel last, const string_view_t<String> delimiter )
	{
		using view_type = string_view_t<String>;
		String result;

		// Forward range of things directly convertible to view_type can pre-size the result accurately
		if constexpr ( std::forward_iterator<It> && std::convertible_to<std::iter_reference_t<It>, view_type> )
		{
			auto it = first;
			if ( it != last )
			{
				using size_type = typename String::size_type;
				size_type size = view_type( *it++ ).size();
				while ( it != last )
				{
					size += delimiter.size() + view_type( *it++ ).size();
				}

				result.reserve( size );
			}
		}

		if ( first != last )
		{
			append_string( result, *first++ );
			while ( first != last )
			{
				result.append( delimiter );
				append_string( result, *first++ );
			}
		}
		return result;
	}

	/// @brief Joins the elements of @p range into a string separated by @p delimiter.
	/// @details Each element is converted as by @ref append_string, so non-string elements such as numbers are
	/// formatted automatically.
	/// @tparam String The string type to build.
	/// @param range The range of elements to join.
	/// @param delimiter The separator inserted between consecutive elements.
	/// @return A @p String containing the joined elements.
	template <typename String = std::string, std::ranges::input_range Range>
	[[nodiscard]] constexpr String join_string( Range&& range, const string_view_t<String> delimiter )
	{
		return join_string<String>( std::ranges::begin( range ), std::ranges::end( range ), delimiter );
	}
}
