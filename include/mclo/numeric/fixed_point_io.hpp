#pragma once

#include "mclo/numeric/fixed_point.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <format>
#include <istream>
#include <limits>
#include <ostream>
#include <string>
#include <string_view>
#include <type_traits>

namespace mclo
{
	namespace detail
	{
		/// @brief Base of the decimal representation produced and consumed by the textual conversions
		inline constexpr int decimal_radix = 10;

		/// @brief Space for a sign, integer digits, a decimal point and the exact fraction, excluding output padding
		template <standard_integral Rep, int Fraction>
		constexpr std::size_t fixed_point_max_chars =
			1 + ( std::numeric_limits<std::make_unsigned_t<Rep>>::digits10 + 1 ) + 1
			+ static_cast<std::size_t>( Fraction );

		/// @brief Return the magnitude of a possibly negative value as its unsigned counterpart
		///
		/// @details Negating through the unsigned type is well defined even for the most negative value, which has no
		/// positive counterpart in the signed type.
		template <standard_integral Rep>
		[[nodiscard]] constexpr std::make_unsigned_t<Rep> fixed_point_magnitude( const Rep value ) noexcept
		{
			using unsigned_rep = std::make_unsigned_t<Rep>;
			const unsigned_rep bits = static_cast<unsigned_rep>( value );
			return value < 0 ? static_cast<unsigned_rep>( unsigned_rep{ 0 } - bits ) : bits;
		}

		/// @brief Add one to the decimal digit string digits[0, count), carrying through any trailing nines
		///
		/// @return true if the carry propagated past the most significant digit, so the integer part must be
		/// incremented
		[[nodiscard]] constexpr bool fixed_point_carry_increment( char* const digits, int count ) noexcept
		{
			while ( count > 0 )
			{
				char& digit = digits[ --count ];
				if ( digit != '9' )
				{
					++digit;
					return false;
				}
				digit = '0';
			}
			return true;
		}

		/// @brief Fill digits[0, Fraction) with the exact zero padded decimal digits of the fractional part of value
		///
		/// @details The fractional part of any fixed_point terminates within Fraction decimal digits (a binary scale of
		/// 2^F equals 5^F / 10^F and a decimal scale is already a power of ten), so long division by the scaling factor
		/// reproduces those digits exactly for either base while only ever holding remainder * 10 in the wider type.
		template <standard_integral Rep, int Fraction, fixed_point_base Base>
		void fixed_point_fill_fraction(
			std::array<char, static_cast<std::size_t>( Fraction )>& digits, const fixed_point<Rep, Fraction, Base> value
		) noexcept
		{
			using wide = fixed_point_wider_t<Rep>;
			constexpr wide scale = static_cast<wide>( fixed_point<Rep, Fraction, Base>::scale );

			wide remainder = fixed_point_magnitude( value.fractional_part() );
			for ( int i = 0; i < Fraction; ++i )
			{
				remainder *= decimal_radix;
				digits[ i ] = static_cast<char>( '0' + static_cast<int>( remainder / scale ) );
				remainder %= scale;
			}
		}

		/// @brief Render a fixed_point value into buffer as a decimal string, returning the character count
		///
		/// @details A negative precision emits the exact value with trailing zeros trimmed. A non-negative precision
		/// rounds halves away from zero, leaving any padding beyond Fraction digits to the caller.
		template <standard_integral Rep, int Fraction, fixed_point_base Base>
		[[nodiscard]] std::size_t fixed_point_to_chars(
			std::array<char, fixed_point_max_chars<Rep, Fraction>>& buffer,
			const fixed_point<Rep, Fraction, Base> value,
			const int precision
		) noexcept
		{
			char* const last = buffer.data() + buffer.size();
			char* out = buffer.data();
			auto whole = fixed_point_magnitude( value.integer_part() );

			if constexpr ( Fraction == 0 )
			{
				if constexpr ( std::is_signed_v<Rep> )
				{
					if ( value.underlying() < 0 )
					{
						*out++ = '-';
					}
				}
				out = std::to_chars( out, last, whole ).ptr;
				if ( precision > 0 )
				{
					*out++ = '.';
				}
				return static_cast<std::size_t>( out - buffer.data() );
			}
			else
			{
				std::array<char, static_cast<std::size_t>( Fraction )> digits;
				fixed_point_fill_fraction( digits, value );

				// Choose how many fractional digits to emit and round the kept digits half away from zero
				int emit = Fraction;
				if ( precision < 0 )
				{
					while ( emit > 0 && digits[ emit - 1 ] == '0' )
					{
						--emit;
					}
				}
				else if ( precision < Fraction )
				{
					emit = precision;
					if ( digits[ precision ] >= '5' && fixed_point_carry_increment( digits.data(), precision ) )
					{
						++whole;
					}
				}

				if constexpr ( std::is_signed_v<Rep> )
				{
					const bool rounds_to_zero = whole == 0
						&& std::all_of( digits.data(), digits.data() + emit, []( const char c ) { return c == '0'; } );
					if ( value.underlying() < 0 && !rounds_to_zero )
					{
						*out++ = '-';
					}
				}

				out = std::to_chars( out, last, whole ).ptr;

				if ( emit > 0 )
				{
					*out++ = '.';
					out = std::copy_n( digits.data(), emit, out );
				}
				return static_cast<std::size_t>( out - buffer.data() );
			}
		}

		/// @brief Parse a decimal string into a fixed_point value, returning false on malformed or out-of-range input
		///
		/// @details The fractional digits are scaled by decimal long multiplication, rounding halves away from zero.
		template <standard_integral Rep, int Fraction, fixed_point_base Base>
		[[nodiscard]] bool fixed_point_from_chars(
			const std::string_view text, fixed_point<Rep, Fraction, Base>& out
		) noexcept
		{
			using unsigned_rep = std::make_unsigned_t<Rep>;
			constexpr uint128_t scale = static_cast<uint128_t>( fixed_point<Rep, Fraction, Base>::scale );

			const char* cursor = text.data();
			const char* const last = cursor + text.size();
			if ( cursor == last )
			{
				return false;
			}

			bool negative = false;
			if ( *cursor == '+' || *cursor == '-' )
			{
				negative = *cursor == '-';
				if constexpr ( !std::is_signed_v<Rep> )
				{
					if ( negative )
					{
						return false;
					}
				}
				++cursor;
			}

			std::uint64_t integer_value = 0;
			const std::from_chars_result parsed = std::from_chars( cursor, last, integer_value );
			if ( parsed.ec == std::errc::result_out_of_range )
			{
				return false;
			}
			bool any_digit = parsed.ec == std::errc{};
			cursor = parsed.ptr;

			uint128_t fraction = 0;
			if ( cursor != last && *cursor == '.' )
			{
				++cursor;
				const char* const fraction_begin = cursor;
				while ( cursor != last && *cursor >= '0' && *cursor <= '9' )
				{
					++cursor;
				}
				if ( cursor != fraction_begin )
				{
					any_digit = true;
					// Every half-step is a multiple of 1 / (2 * scale), which terminates within Fraction + 1 digits.
					const auto kept = std::min<std::ptrdiff_t>( cursor - fraction_begin, Fraction + 1 );
					for ( const char* it = fraction_begin + kept; it != fraction_begin; )
					{
						const uint128_t digit = static_cast<uint128_t>( *--it - '0' );
						fraction = ( digit * scale + fraction + ( it == fraction_begin ? 5 : 0 ) ) / decimal_radix;
					}
				}
			}

			if ( !any_digit || cursor != last )
			{
				return false;
			}

			const uint128_t combined = static_cast<uint128_t>( integer_value ) * scale + fraction;
			const uint128_t max_magnitude = negative
				? static_cast<uint128_t>( fixed_point_magnitude( std::numeric_limits<Rep>::min() ) )
				: static_cast<uint128_t>( std::numeric_limits<Rep>::max() );
			if ( combined > max_magnitude )
			{
				return false;
			}

			const unsigned_rep magnitude = static_cast<unsigned_rep>( combined );
			const unsigned_rep stored =
				negative ? static_cast<unsigned_rep>( unsigned_rep{ 0 } - magnitude ) : magnitude;
			out = fixed_point<Rep, Fraction, Base>( from_underlying, static_cast<Rep>( stored ) );
			return true;
		}
	}

	/// @brief Write a fixed_point value to a stream as its exact decimal value, honouring field width and fill
	template <typename CharT, typename Traits, standard_integral Rep, int Fraction, fixed_point_base Base>
	std::basic_ostream<CharT, Traits>& operator<<(
		std::basic_ostream<CharT, Traits>& os, const fixed_point<Rep, Fraction, Base> value
	)
	{
		std::array<char, detail::fixed_point_max_chars<Rep, Fraction>> buffer;
		const std::size_t length = detail::fixed_point_to_chars( buffer, value, -1 );
		if constexpr ( std::is_same_v<CharT, char> )
		{
			return os << std::basic_string_view<CharT, Traits>( buffer.data(), length );
		}
		else
		{
			CharT wide_buffer[ detail::fixed_point_max_chars<Rep, Fraction> ];
			for ( std::size_t i = 0; i < length; ++i )
			{
				wide_buffer[ i ] = static_cast<CharT>( buffer[ i ] );
			}
			return os << std::basic_string_view<CharT, Traits>( wide_buffer, length );
		}
	}

	/// @brief Read a fixed_point value from a stream, parsing the decimal text exactly into the representation
	template <typename CharT, typename Traits, standard_integral Rep, int Fraction, fixed_point_base Base>
	std::basic_istream<CharT, Traits>& operator>>(
		std::basic_istream<CharT, Traits>& is, fixed_point<Rep, Fraction, Base>& value
	)
	{
		std::basic_string<CharT, Traits> token;
		if ( is >> token )
		{
			std::string narrow;
			narrow.reserve( token.size() );
			bool valid_ascii = true;
			for ( const CharT character : token )
			{
				if constexpr ( !std::is_same_v<CharT, char> )
				{
					if ( character < CharT( 0 ) || character > CharT( 127 ) )
					{
						valid_ascii = false;
						break;
					}
				}
				narrow.push_back( static_cast<char>( character ) );
			}

			fixed_point<Rep, Fraction, Base> parsed;
			if ( valid_ascii && detail::fixed_point_from_chars<Rep, Fraction, Base>( narrow, parsed ) )
			{
				value = parsed;
			}
			else
			{
				is.setstate( std::ios_base::failbit );
			}
		}
		return is;
	}
}

/// @brief Format a fixed_point value as its exact decimal value
///
/// @details With no specification the exact value is emitted with trailing zeros trimmed. An optional precision emits
/// that many fractional digits, rounding halves away from zero and padding with zeros as needed.
template <mclo::standard_integral Rep, int Fraction, mclo::fixed_point_base Base, typename CharT>
struct std::formatter<mclo::fixed_point<Rep, Fraction, Base>, CharT>
{
	constexpr typename std::basic_format_parse_context<CharT>::iterator parse(
		std::basic_format_parse_context<CharT>& ctx
	)
	{
		m_precision = -1;
		auto it = ctx.begin();
		const auto end = ctx.end();
		if ( it != end && *it == CharT( '.' ) )
		{
			++it;
			int value = 0;
			bool any = false;
			while ( it != end && *it >= CharT( '0' ) && *it <= CharT( '9' ) )
			{
				const int digit = static_cast<int>( *it - CharT( '0' ) );
				if ( value > ( std::numeric_limits<int>::max() - digit ) / 10 )
				{
					throw std::format_error( "fixed_point format precision is too large" );
				}
				value = value * 10 + digit;
				any = true;
				++it;
			}
			if ( !any )
			{
				throw std::format_error( "fixed_point format precision requires at least one digit" );
			}
			m_precision = value;
		}
		if ( it != end && *it != CharT( '}' ) )
		{
			throw std::format_error( "invalid format specification for fixed_point" );
		}
		return it;
	}

	template <typename FormatContext>
	typename FormatContext::iterator format(
		const mclo::fixed_point<Rep, Fraction, Base> value, FormatContext& ctx
	) const
	{
		std::array<char, mclo::detail::fixed_point_max_chars<Rep, Fraction>> buffer;
		const std::size_t length = mclo::detail::fixed_point_to_chars( buffer, value, m_precision );
		auto out = ctx.out();
		for ( std::size_t i = 0; i < length; ++i )
		{
			*out++ = static_cast<CharT>( buffer[ i ] );
		}
		for ( int i = Fraction; i < m_precision; ++i )
		{
			*out++ = CharT( '0' );
		}
		return out;
	}

private:
	int m_precision = -1;
};
