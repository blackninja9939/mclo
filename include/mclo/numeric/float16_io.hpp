#pragma once

#include "mclo/numeric/float16.hpp"

#include <version>

#if defined( __STDCPP_FLOAT16_T__ ) && defined( __has_include )
#if __has_include( <stdfloat> )
#define MCLO_DETAIL_HAS_STD_FLOAT16 1
#endif
#endif

#ifndef MCLO_DETAIL_HAS_STD_FLOAT16

#include "mclo/numeric/128_bit_integer.hpp"
#include "mclo/numeric/detail/read_number.hpp"
#include "mclo/numeric/saturated_math.hpp"
#include "mclo/string/ascii_string_utils.hpp"

#include <array>
#include <format>
#include <istream>
#include <locale>
#include <ostream>
#include <string>

namespace mclo
{
	namespace detail
	{
		// A finite half has at most five integer digits and every midpoint has at most 25 fractional digits.
		struct float16_decimal
		{
			std::array<unsigned char, 30> digits{};
			std::size_t count = 0;
			std::int64_t point = 0;
			bool sticky = false;

			void append( const unsigned char digit, const bool fractional ) noexcept
			{
				if ( !count && !digit )
				{
					point = saturating_sub<std::int64_t>( point, fractional );
					return;
				}
				point = saturating_add<std::int64_t>( point, !fractional );
				if ( count < digits.size() )
				{
					digits[ count++ ] = digit;
				}
				else if ( digit )
				{
					sticky = true;
				}
			}

			[[nodiscard]] std::uint16_t magnitude() const noexcept
			{
				if ( !count || point < -7 )
				{
					return 0;
				}
				if ( point > 5 )
				{
					return 0x7C00u;
				}

				// Retain floor(value * 10^25) and whether any discarded decimal digit was nonzero.
				const auto keep = static_cast<std::size_t>( point + 25 );
				uint128_t scaled{};
				for ( std::size_t i = 0; i < keep; ++i )
				{
					scaled = scaled * 10 + digits[ i ];
				}
				bool discarded = sticky;
				for ( std::size_t i = keep; i < count; ++i )
				{
					discarded |= digits[ i ] != 0;
				}

				// Convert to units of 2^-26, preserving sticky information through the division.
				constexpr std::uint64_t five_to_25 = 298'023'223'876'953'125ULL;
				scaled <<= 1;
				const uint128_t units = scaled / five_to_25;
				return float16_from_units( units.low(), discarded || units.low() * five_to_25 != scaled.low() );
			}
		};

		template <typename CharT>
		[[nodiscard]] constexpr bool float16_ascii_ieq( const CharT ch, const char lower ) noexcept
		{
			const auto uch = static_cast<std::make_unsigned_t<CharT>>( ch );
			return uch <= 127u && mclo::to_lower( static_cast<char>( uch ) ) == lower;
		}

		template <typename CharT, typename Traits>
		bool float16_match_literal(
			std::istreambuf_iterator<CharT, Traits>& it,
			const std::istreambuf_iterator<CharT, Traits> end,
			const char* expected
		)
		{
			for ( ; *expected != '\0'; ++expected )
			{
				if ( it == end || !float16_ascii_ieq( *it, *expected ) )
				{
					return false;
				}
				++it;
			}
			return true;
		}

		template <typename CharT, typename Traits>
		bool parse_float16(
			std::istreambuf_iterator<CharT, Traits>& it,
			const std::istreambuf_iterator<CharT, Traits> end,
			const std::locale& locale,
			float16_t& value
		)
		{
			const auto& punct = std::use_facet<std::numpunct<CharT>>( locale );
			const CharT point = punct.decimal_point();
			const CharT separator = punct.thousands_sep();
			const std::string grouping = punct.grouping();
			const bool negative = it != end && *it == CharT( '-' );
			if ( it != end && ( negative || *it == CharT( '+' ) ) )
			{
				++it;
			}

			if ( it != end && float16_ascii_ieq( *it, 'i' ) )
			{
				if ( !float16_match_literal( it, end, "inf" ) )
				{
					return false;
				}
				if ( it != end && float16_ascii_ieq( *it, 'i' ) && !float16_match_literal( it, end, "inity" ) )
				{
					return false;
				}
				value = from_float16_bits( static_cast<std::uint16_t>( 0x7C00u | ( negative ? 0x8000u : 0u ) ) );
				return true;
			}

			if ( it != end && float16_ascii_ieq( *it, 'n' ) )
			{
				if ( !float16_match_literal( it, end, "nan" ) )
				{
					return false;
				}
				if ( it != end && *it == CharT( '(' ) )
				{
					++it;
					while ( it != end && *it != CharT( ')' ) )
					{
						const auto uch = static_cast<std::make_unsigned_t<CharT>>( *it );
						if ( uch > 127u || ( uch != '_' && !mclo::is_alphanumeric( static_cast<char>( uch ) ) ) )
						{
							return false;
						}
						++it;
					}
					if ( it == end )
					{
						return false;
					}
					++it;
				}
				value = from_float16_bits( static_cast<std::uint16_t>( 0x7E00u | ( negative ? 0x8000u : 0u ) ) );
				return true;
			}

			float16_decimal decimal;
			bool fractional = false;
			bool any_digit = false;
			std::string groups;
			char group_size = 0;
			while ( it != end )
			{
				const CharT ch = *it;
				if ( ch >= CharT( '0' ) && ch <= CharT( '9' ) )
				{
					any_digit = true;
					decimal.append( static_cast<unsigned char>( ch - CharT( '0' ) ), fractional );
					if ( !fractional && group_size < std::numeric_limits<char>::max() )
					{
						++group_size;
					}
				}
				else if ( !fractional && ch == point )
				{
					fractional = true;
				}
				else if ( !fractional && !grouping.empty() && ch == separator && group_size )
				{
					groups.push_back( group_size );
					group_size = 0;
				}
				else
				{
					break;
				}
				++it;
			}
			if ( !any_digit )
			{
				return false;
			}
			if ( !groups.empty() )
			{
				groups.push_back( group_size );
				const auto is_unlimited = []( const char g ) constexpr noexcept {
					return g <= 0 || g == std::numeric_limits<char>::max();
				};
				std::size_t index = 0;
				for ( std::size_t i = groups.size() - 1; i > 0; --i )
				{
					const char expected = grouping[ index ];
					if ( is_unlimited( expected ) || groups[ i ] != expected )
					{
						return false;
					}
					if ( index + 1 < grouping.size() )
					{
						++index;
					}
				}
				const char expected = grouping[ index ];
				if ( !is_unlimited( expected ) && groups.front() > expected )
				{
					return false;
				}
			}

			if ( it != end && ( *it == CharT( 'e' ) || *it == CharT( 'E' ) ) )
			{
				++it;
				const bool minus = it != end && *it == CharT( '-' );
				if ( it != end && ( minus || *it == CharT( '+' ) ) )
				{
					++it;
				}
				if ( it == end || *it < CharT( '0' ) || *it > CharT( '9' ) )
				{
					return false;
				}
				std::int64_t exponent = 0;
				do
				{
					exponent = saturating_add<std::int64_t>(
						saturating_mul<std::int64_t>( exponent, 10 ), *it - CharT( '0' )
					);
					++it;
				}
				while ( it != end && *it >= CharT( '0' ) && *it <= CharT( '9' ) );
				decimal.point = saturating_add( decimal.point, minus ? -exponent : exponent );
			}

			const std::uint16_t magnitude = decimal.magnitude();
			if ( magnitude == 0x7C00u )
			{
				return false;
			}
			value = from_float16_bits( static_cast<std::uint16_t>( magnitude | ( negative ? 0x8000u : 0u ) ) );
			return true;
		}
	}

	/// @brief Writes a @c float16_t to an output stream by widening to @c float.
	template <typename CharT, typename Traits>
	std::basic_ostream<CharT, Traits>& operator<<( std::basic_ostream<CharT, Traits>& os, const float16_t value )
	{
		return os << static_cast<float>( value );
	}

	/// @brief Reads a @c float16_t (decimal value, @c inf / @c infinity, or @c nan), rounding finite decimals directly
	/// to nearest with ties to even.
	/// @details Invalid input and overflow set @c failbit and leave @p value unchanged.
	template <typename CharT, typename Traits>
	std::basic_istream<CharT, Traits>& operator>>( std::basic_istream<CharT, Traits>& is, float16_t& value )
	{
		return detail::read_number( is, [ & ]( auto& it, auto end ) {
			return detail::parse_float16( it, end, is.getloc(), value );
		} );
	}
}

template <typename CharT>
struct std::formatter<mclo::float16_t, CharT> : std::formatter<float, CharT>
{
	template <typename FormatContext>
	typename FormatContext::iterator format( const mclo::float16_t value, FormatContext& ctx ) const
	{
		return std::formatter<float, CharT>::format( static_cast<float>( value ), ctx );
	}
};

#endif

#undef MCLO_DETAIL_HAS_STD_FLOAT16
