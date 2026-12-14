#pragma once

#include "mclo/string/string_buffer.hpp"

#include <istream>
#include <locale>
#include <ostream>

namespace mclo
{
	/// @brief Writes the contents of @p str to the output stream @p os.
	template <typename CharT, std::size_t N>
	std::basic_ostream<CharT, std::char_traits<CharT>>& operator<<(
		std::basic_ostream<CharT, std::char_traits<CharT>>& os, const basic_string_buffer<CharT, N>& str
	)
	{
		using view = typename basic_string_buffer<CharT, N>::view_type;
		return os << view( str );
	}

	/// @brief Extracts a whitespace-delimited word from @p is into @p str.
	/// @details Mirrors @c std::string extraction: skips leading whitespace, reads until whitespace or end of input,
	/// and respects the stream's field width. Reading stops early if the buffer's capacity is reached.
	template <typename CharT, std::size_t N>
	std::basic_istream<CharT, std::char_traits<CharT>>& operator>>(
		std::basic_istream<CharT, std::char_traits<CharT>>& is, basic_string_buffer<CharT, N>& str
	)
	{
		using traits = std::char_traits<CharT>;
		using istream_type = std::basic_istream<CharT, traits>;
		using char_ctype = std::ctype<CharT>;
		using string_type = basic_string_buffer<CharT, N>;
		using size_type = typename string_type::size_type;

		typename istream_type::iostate state = istream_type::goodbit;
		bool changed = false;
		const typename istream_type::sentry ok( is );

		if ( ok )
		{
			const char_ctype& ctype_facet = std::use_facet<char_ctype>( is.getloc() );
			str.clear();

			try
			{
				size_type remaining;
				if ( 0 < is.width() && static_cast<size_type>( is.width() ) < str.max_size() )
				{
					remaining = static_cast<size_type>( is.width() );
				}
				else
				{
					remaining = str.max_size();
				}

				for ( ; remaining > 0; --remaining )
				{
					const typename traits::int_type meta = is.rdbuf()->sgetc();
					if ( traits::eq_int_type( traits::eof(), meta ) )
					{
						state |= istream_type::eofbit;
						break;
					}

					const CharT ch = traits::to_char_type( meta );
					if ( ctype_facet.is( char_ctype::space, ch ) )
					{
						break;
					}

					str.push_back( ch );
					changed = true;
					is.rdbuf()->sbumpc();
				}
			}
			catch ( ... )
			{
				try
				{
					is.setstate( istream_type::badbit );
				}
				catch ( ... )
				{
					// Swallow ios_base::failure so we rethrow the original exception only if badbit is enabled
				}
				if ( ( is.exceptions() & istream_type::badbit ) != 0 )
				{
					throw;
				}
			}

			is.width( 0 );
		}

		if ( !changed )
		{
			state |= istream_type::failbit;
		}

		is.setstate( state );
		return is;
	}
}
