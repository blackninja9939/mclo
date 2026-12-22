#pragma once

#include "mclo/numeric/128_bit_integer.hpp"
#include "mclo/numeric/detail/read_number.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <format>
#include <istream>
#include <limits>
#include <ostream>
#include <type_traits>

namespace mclo
{
	namespace detail
	{
		template <typename CharT>
		struct int128_format_spec
		{
			CharT fill = CharT( ' ' );
			CharT align = CharT( 0 );
			CharT sign = CharT( '-' );
			CharT type = CharT( 'd' );
			bool alternate = false;
			bool zero_pad = false;
			int width = 0;
		};

		// Formats the magnitude of a 128-bit integer into buf in reverse order and returns the starting index.
		[[nodiscard]] inline std::size_t format_u128_digits(
			std::array<char, 128>& buf, uint128_t value, const int base, const bool uppercase
		) noexcept
		{
			std::size_t pos = buf.size();
			if ( !value )
			{
				buf[ --pos ] = '0';
				return pos;
			}

			const char* const alphabet = uppercase ? "0123456789ABCDEF" : "0123456789abcdef";

			if ( base != 10 )
			{
				const unsigned int shift = base == 16 ? 4u : base == 8 ? 3u : 1u;
				const auto mask = static_cast<std::uint64_t>( base - 1 );
				while ( value )
				{
					buf[ --pos ] = alphabet[ value.low() & mask ];
					value >>= shift;
				}
			}
			else
			{
				// The remainder fits in one word, so only the low word of the product is needed.
				constexpr std::uint64_t chunk_base = 10'000'000'000'000'000'000ULL;
				while ( value.high() )
				{
					const uint128_t q = value / chunk_base;
					std::uint64_t rem = value.low() - q.low() * chunk_base;
					for ( int i = 0; i < 19; ++i )
					{
						buf[ --pos ] = static_cast<char>( '0' + ( rem % 10ULL ) );
						rem /= 10ULL;
					}
					value = q;
				}
				std::uint64_t rem = value.low();
				while ( rem != 0ULL )
				{
					buf[ --pos ] = static_cast<char>( '0' + ( rem % 10ULL ) );
					rem /= 10ULL;
				}
			}

			return pos;
		}

		template <typename CharT, typename OutputIt>
		OutputIt write_formatted_int128(
			OutputIt out, const uint128_t magnitude, const bool negative, const int128_format_spec<CharT>& spec
		)
		{
			int base = 10;
			bool uppercase = false;
			switch ( spec.type )
			{
				case CharT( 'b' ):
					base = 2;
					break;
				case CharT( 'B' ):
					base = 2;
					uppercase = true;
					break;
				case CharT( 'o' ):
					base = 8;
					break;
				case CharT( 'x' ):
					base = 16;
					break;
				case CharT( 'X' ):
					base = 16;
					uppercase = true;
					break;
				default:
					base = 10;
					break;
			}

			std::array<char, 128> digit_buf;
			const std::size_t digit_start = format_u128_digits( digit_buf, magnitude, base, uppercase );
			const std::size_t digit_len = digit_buf.size() - digit_start;

			std::array<CharT, 3> prefix{};
			std::size_t prefix_len = 0;

			if ( negative )
			{
				prefix[ prefix_len++ ] = CharT( '-' );
			}
			else if ( spec.sign == CharT( '+' ) )
			{
				prefix[ prefix_len++ ] = CharT( '+' );
			}
			else if ( spec.sign == CharT( ' ' ) )
			{
				prefix[ prefix_len++ ] = CharT( ' ' );
			}

			if ( spec.alternate )
			{
				if ( base == 16 )
				{
					prefix[ prefix_len++ ] = CharT( '0' );
					prefix[ prefix_len++ ] = uppercase ? CharT( 'X' ) : CharT( 'x' );
				}
				else if ( base == 2 )
				{
					prefix[ prefix_len++ ] = CharT( '0' );
					prefix[ prefix_len++ ] = uppercase ? CharT( 'B' ) : CharT( 'b' );
				}
				else if ( base == 8 && digit_buf[ digit_start ] != '0' )
				{
					prefix[ prefix_len++ ] = CharT( '0' );
				}
			}

			const std::size_t content_len = prefix_len + digit_len;
			const std::size_t target_width = spec.width > 0 ? static_cast<std::size_t>( spec.width ) : 0u;
			const std::size_t pad = target_width > content_len ? target_width - content_len : 0u;

			const auto emit_prefix = [ & ]() {
				for ( std::size_t i = 0; i < prefix_len; ++i )
				{
					*out++ = prefix[ i ];
				}
			};
			const auto emit_digits = [ & ]() {
				for ( std::size_t i = digit_start; i < digit_buf.size(); ++i )
				{
					*out++ = static_cast<CharT>( digit_buf[ i ] );
				}
			};
			const auto emit_fill = [ & ]( const std::size_t count, const CharT ch ) {
				for ( std::size_t i = 0; i < count; ++i )
				{
					*out++ = ch;
				}
			};

			if ( spec.align == CharT( '<' ) )
			{
				emit_prefix();
				emit_digits();
				emit_fill( pad, spec.fill );
			}
			else if ( spec.align == CharT( '^' ) )
			{
				const std::size_t left_pad = pad / 2u;
				const std::size_t right_pad = pad - left_pad;
				emit_fill( left_pad, spec.fill );
				emit_prefix();
				emit_digits();
				emit_fill( right_pad, spec.fill );
			}
			else if ( spec.zero_pad && spec.align == CharT( 0 ) )
			{
				emit_prefix();
				emit_fill( pad, CharT( '0' ) );
				emit_digits();
			}
			else
			{
				emit_fill( pad, spec.fill );
				emit_prefix();
				emit_digits();
			}

			return out;
		}

		template <typename CharT>
		constexpr typename std::basic_format_parse_context<CharT>::iterator parse_int128_format_spec(
			std::basic_format_parse_context<CharT>& ctx, int128_format_spec<CharT>& spec
		)
		{
			auto it = ctx.begin();
			const auto end = ctx.end();

			const auto is_align = []( const CharT ch ) constexpr noexcept {
				return ch == CharT( '<' ) || ch == CharT( '>' ) || ch == CharT( '^' );
			};

			if ( it == end || *it == CharT( '}' ) )
			{
				return it;
			}

			{
				auto next = it;
				++next;
				if ( next != end && is_align( *next ) )
				{
					if ( *it == CharT( '{' ) )
					{
						throw std::format_error( "invalid fill character in 128-bit integer format spec" );
					}
					spec.fill = *it;
					spec.align = *next;
					it = next;
					++it;
				}
				else if ( is_align( *it ) )
				{
					spec.align = *it;
					++it;
				}
			}

			if ( it != end && ( *it == CharT( '+' ) || *it == CharT( '-' ) || *it == CharT( ' ' ) ) )
			{
				spec.sign = *it;
				++it;
			}

			if ( it != end && *it == CharT( '#' ) )
			{
				spec.alternate = true;
				++it;
			}

			if ( it != end && *it == CharT( '0' ) )
			{
				spec.zero_pad = true;
				++it;
			}

			if ( it != end && *it >= CharT( '1' ) && *it <= CharT( '9' ) )
			{
				int width = 0;
				while ( it != end && *it >= CharT( '0' ) && *it <= CharT( '9' ) )
				{
					const int digit = static_cast<int>( *it - CharT( '0' ) );
					if ( width > ( std::numeric_limits<int>::max() - digit ) / 10 )
					{
						throw std::format_error( "width is too large in 128-bit integer format spec" );
					}
					width = width * 10 + digit;
					++it;
				}
				spec.width = width;
			}

			if ( it != end && *it != CharT( '}' ) )
			{
				switch ( *it )
				{
					case CharT( 'd' ):
					case CharT( 'b' ):
					case CharT( 'B' ):
					case CharT( 'o' ):
					case CharT( 'x' ):
					case CharT( 'X' ):
						spec.type = *it;
						++it;
						break;
					default:
						throw std::format_error( "invalid presentation type for 128-bit integer" );
				}
			}

			if ( it != end && *it != CharT( '}' ) )
			{
				throw std::format_error( "invalid format specification for 128-bit integer" );
			}

			return it;
		}

		template <typename CharT, typename Traits, typename Integer>
		std::basic_ostream<CharT, Traits>& stream_write_int128(
			std::basic_ostream<CharT, Traits>& os, const Integer value
		)
		{
			const typename std::basic_ostream<CharT, Traits>::sentry ok( os );
			if ( !ok )
			{
				return os;
			}

			const auto flags = os.flags();
			const auto basefield = flags & std::ios_base::basefield;
			const bool uppercase = ( flags & std::ios_base::uppercase ) != 0;
			int128_format_spec<CharT> spec{};
			spec.alternate = ( flags & std::ios_base::showbase ) != 0 && value;
			bool negative = false;
			if ( basefield == std::ios_base::hex )
			{
				spec.type = uppercase ? CharT( 'X' ) : CharT( 'x' );
			}
			else if ( basefield == std::ios_base::oct )
			{
				spec.type = CharT( 'o' );
			}
			else if constexpr ( std::same_as<Integer, int128_t> )
			{
				negative = value.high() < 0;
				if ( ( flags & std::ios_base::showpos ) != 0 )
				{
					spec.sign = CharT( '+' );
				}
			}

			// Octal needs at most 43 digits plus a leading zero.
			CharT buffer[ 44 ];
			const uint128_t raw( value );
			const auto end = write_formatted_int128( buffer, negative ? -raw : raw, negative, spec );
			const auto len = static_cast<std::streamsize>( end - buffer );
			const std::streamsize width = os.width( 0 );
			const std::streamsize pad = width > len ? width - len : 0;

			auto state = std::ios_base::goodbit;
			std::exception_ptr error;
			try
			{
				auto* const buf = os.rdbuf();
				const auto put_chars = [ buf ]( const CharT* data, const std::streamsize count ) {
					return count == 0 || buf->sputn( data, count ) == count;
				};
				const auto put_fill = [ buf, fill = os.fill() ]( const std::streamsize count ) {
					for ( std::streamsize i = 0; i < count; ++i )
					{
						if ( Traits::eq_int_type( buf->sputc( fill ), Traits::eof() ) )
						{
							return false;
						}
					}
					return true;
				};

				const auto adjust = flags & std::ios_base::adjustfield;
				bool wrote = true;
				if ( adjust == std::ios_base::left )
				{
					wrote = put_chars( buffer, len ) && put_fill( pad );
				}
				else if ( adjust == std::ios_base::internal )
				{
					// Only a sign or 0x/0X precedes internal padding, never the octal zero.
					const std::streamsize prefix = basefield == std::ios_base::hex && spec.alternate ? 2
						: ( negative || spec.sign == CharT( '+' ) )                                  ? 1
																									 : 0;
					wrote =
						put_chars( buffer, prefix ) && put_fill( pad ) && put_chars( buffer + prefix, len - prefix );
				}
				else
				{
					wrote = put_fill( pad ) && put_chars( buffer, len );
				}
				if ( !wrote )
				{
					state |= std::ios_base::badbit;
				}
			}
			catch ( ... )
			{
				error = std::current_exception();
			}
			if ( error )
			{
				return handle_stream_exception( os, error );
			}

			if ( state != std::ios_base::goodbit )
			{
				os.setstate( state );
			}
			return os;
		}

		template <typename CharT, typename Traits, typename Integer>
		bool parse_int128(
			std::istreambuf_iterator<CharT, Traits>& it,
			const std::istreambuf_iterator<CharT, Traits> end,
			const std::ios_base::fmtflags flags,
			Integer& value
		)
		{
			if ( it == end )
			{
				return false;
			}

			const bool negative = *it == CharT( '-' );
			if ( negative && std::same_as<Integer, uint128_t> )
			{
				return false;
			}
			if ( negative || *it == CharT( '+' ) )
			{
				++it;
			}

			const auto basefield = flags & std::ios_base::basefield;
			int base = 10;
			if ( basefield == std::ios_base::hex )
			{
				base = 16;
			}
			else if ( basefield == std::ios_base::oct )
			{
				base = 8;
			}
			else if ( basefield == 0 )
			{
				base = 0; // auto-detect
			}

			bool any_digit = false;
			if ( it != end && *it == CharT( '0' ) )
			{
				any_digit = true;
				++it;
				if ( ( base == 16 || base == 0 ) && it != end && ( *it == CharT( 'x' ) || *it == CharT( 'X' ) ) )
				{
					base = 16;
					any_digit = false;
					++it;
				}
				else if ( base == 0 )
				{
					base = 8;
				}
			}
			else if ( base == 0 )
			{
				base = 10;
			}

			uint128_t limit = std::numeric_limits<uint128_t>::max();
			if constexpr ( std::same_as<Integer, int128_t> )
			{
				if ( negative || base == 10 )
				{
					limit = uint128_t( std::numeric_limits<int128_t>::max() ) + negative;
				}
			}
			const uint128_t max_before_mul = limit / base;
			const std::uint64_t max_last_digit =
				limit.low() - max_before_mul.low() * static_cast<std::uint64_t>( base );
			uint128_t acc{};
			bool overflowed = false;

			while ( it != end )
			{
				const auto uch = static_cast<std::make_unsigned_t<CharT>>( *it );
				const int digit = uch <= 127u ? char_to_digit( static_cast<int>( uch ) ) : -1;
				if ( digit < 0 || digit >= base )
				{
					break;
				}
				any_digit = true;
				if ( !overflowed )
				{
					if ( acc > max_before_mul
						 || ( acc == max_before_mul && static_cast<std::uint64_t>( digit ) > max_last_digit ) )
					{
						overflowed = true;
					}
					else
					{
						acc = acc * base + digit;
					}
				}
				++it;
			}

			if ( !any_digit || overflowed )
			{
				return false;
			}

			value = Integer( negative ? -acc : acc );
			return true;
		}
	}

	/// @brief Writes a @c uint128_t to an output stream, honouring base, showbase, uppercase, width, and fill.
	template <typename CharT, typename Traits>
	std::basic_ostream<CharT, Traits>& operator<<( std::basic_ostream<CharT, Traits>& os, const uint128_t value )
	{
		return detail::stream_write_int128( os, value );
	}

	/// @brief Writes an @c int128_t to an output stream, honouring base, showbase, showpos, uppercase, width, and fill.
	/// @details Matches standard @c std::ostream semantics: @c std::hex and @c std::oct format the unsigned
	/// two's-complement bit pattern, while decimal prints a leading @c '-' for negative values.
	template <typename CharT, typename Traits>
	std::basic_ostream<CharT, Traits>& operator<<( std::basic_ostream<CharT, Traits>& os, const int128_t value )
	{
		return detail::stream_write_int128( os, value );
	}

	/// @brief Reads an unsigned @c uint128_t from an input stream, setting @c failbit on invalid input, negative sign,
	/// or overflow.
	template <typename CharT, typename Traits>
	std::basic_istream<CharT, Traits>& operator>>( std::basic_istream<CharT, Traits>& is, uint128_t& value )
	{
		return detail::read_number( is, [ & ]( auto& it, auto end ) {
			return detail::parse_int128( it, end, is.flags(), value );
		} );
	}

	/// @brief Reads a signed @c int128_t from an input stream, setting @c failbit on invalid input or overflow.
	/// @details Hexadecimal and octal input without a minus sign accepts the full two's-complement bit pattern.
	template <typename CharT, typename Traits>
	std::basic_istream<CharT, Traits>& operator>>( std::basic_istream<CharT, Traits>& is, int128_t& value )
	{
		return detail::read_number( is, [ & ]( auto& it, auto end ) {
			return detail::parse_int128( it, end, is.flags(), value );
		} );
	}
}

template <typename CharT>
struct std::formatter<mclo::uint128_t, CharT>
{
	constexpr typename std::basic_format_parse_context<CharT>::iterator parse(
		std::basic_format_parse_context<CharT>& ctx
	)
	{
		m_spec = {};
		return mclo::detail::parse_int128_format_spec( ctx, m_spec );
	}

	template <typename FormatContext>
	typename FormatContext::iterator format( const mclo::uint128_t value, FormatContext& ctx ) const
	{
		return mclo::detail::write_formatted_int128( ctx.out(), value, false, m_spec );
	}

private:
	mclo::detail::int128_format_spec<CharT> m_spec;
};

template <typename CharT>
struct std::formatter<mclo::int128_t, CharT>
{
	constexpr typename std::basic_format_parse_context<CharT>::iterator parse(
		std::basic_format_parse_context<CharT>& ctx
	)
	{
		m_spec = {};
		return mclo::detail::parse_int128_format_spec( ctx, m_spec );
	}

	template <typename FormatContext>
	typename FormatContext::iterator format( const mclo::int128_t value, FormatContext& ctx ) const
	{
		const bool negative = value.high() < 0;
		const mclo::uint128_t raw( value );
		return mclo::detail::write_formatted_int128( ctx.out(), negative ? -raw : raw, negative, m_spec );
	}

private:
	mclo::detail::int128_format_spec<CharT> m_spec;
};
