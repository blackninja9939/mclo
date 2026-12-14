#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace mclo
{
	/// @brief Replaces every non-overlapping occurrence of @p find in @p string with @p replace, in place.
	/// @details Does nothing if @p find is empty. Replacement text is not rescanned, so a @p replace that contains
	/// @p find will not cause further substitutions. Runs in linear time with respect to the input and output lengths.
	/// @param string The string to modify.
	/// @param find The substring to search for.
	/// @param replace The text to substitute for each occurrence of @p find.
	/// @pre Neither @p find nor @p replace may alias storage owned by @p string.
	template <typename CharT, typename Traits, typename Allocator>
	constexpr void replace_all(
		std::basic_string<CharT, Traits, Allocator>& string,
		const std::basic_string_view<std::type_identity_t<CharT>, std::type_identity_t<Traits>> find,
		const std::basic_string_view<std::type_identity_t<CharT>, std::type_identity_t<Traits>> replace
	)
	{
		using string_type = std::basic_string<CharT, Traits, Allocator>;

		const std::size_t find_size = find.size();
		if ( find_size == 0 )
		{
			return;
		}

		std::size_t index = string.find( find );
		if ( index == string_type::npos )
		{
			return;
		}

		const std::size_t replace_size = replace.size();

		if ( replace_size == find_size )
		{
			do
			{
				Traits::copy( string.data() + index, replace.data(), replace_size );
				index = string.find( find, index + find_size );
			}
			while ( index != string_type::npos );
		}
		else if ( replace_size < find_size )
		{
			std::size_t read_pos = index;
			std::size_t write_pos = index;
			for ( ;; )
			{
				if ( replace_size > 0 )
				{
					Traits::copy( string.data() + write_pos, replace.data(), replace_size );
					write_pos += replace_size;
				}
				read_pos += find_size;

				const std::size_t next = string.find( find, read_pos );
				if ( next == string_type::npos )
				{
					const std::size_t tail = string.size() - read_pos;
					if ( tail > 0 )
					{
						Traits::move( string.data() + write_pos, string.data() + read_pos, tail );
						write_pos += tail;
					}
					break;
				}

				const std::size_t chunk = next - read_pos;
				if ( chunk > 0 )
				{
					Traits::move( string.data() + write_pos, string.data() + read_pos, chunk );
					write_pos += chunk;
				}
				read_pos = next;
			}
			string.resize( write_pos );
		}
		else
		{
			std::size_t match_count = 1;
			std::size_t search_pos = index + find_size;
			while ( ( search_pos = string.find( find, search_pos ) ) != string_type::npos )
			{
				++match_count;
				search_pos += find_size;
			}

			string_type result( string.get_allocator() );
			result.reserve( string.size() + match_count * ( replace_size - find_size ) );

			std::size_t last_pos = 0;
			do
			{
				result.append( string.data() + last_pos, index - last_pos );
				result.append( replace );
				last_pos = index + find_size;
				index = string.find( find, last_pos );
			}
			while ( index != string_type::npos );

			result.append( string.data() + last_pos, string.size() - last_pos );
			string = std::move( result );
		}
	}
}
