#pragma once

#include "mclo/debug/assert.hpp"
#include "mclo/numeric/128_bit_integer.hpp"
#include "mclo/numeric/standard_integer_type.hpp"
#include "mclo/platform/warnings.hpp"
#include "mclo/string/hex_convert.hpp"
#include "mclo/utility/from_underlying.hpp"

#include <climits>
#include <compare>
#include <concepts>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <string_view>
#include <type_traits>

namespace mclo
{
	/// @brief Selects the radix of a fixed_point type's fractional scale, determining both its performance and which
	/// values it can represent exactly
	enum class fixed_point_base : std::uint8_t
	{
		/// @brief Scale is a power of two so the Fraction parameter counts fractional bits. Scaling is a bit shift,
		/// making arithmetic fast and bit-for-bit reproducible across platforms, but base ten fractions such as 0.1
		/// cannot be represented exactly. Prefer for performance sensitive or deterministic code such as simulation,
		/// physics and lockstep networking, where exact decimal values are not required.
		binary,

		/// @brief Scale is a power of ten so the Fraction parameter counts fractional decimal digits. Scaling needs a
		/// multiply or divide by a power of ten rather than a shift, but base ten fractions are represented exactly.
		/// Prefer for human facing or accounting values such as currency, percentages and displayed statistics, where
		/// exact decimal representation matters more than raw speed.
		decimal,
	};

	namespace detail
	{
		/// @brief Compute base raised to exp at compile time using only integer arithmetic
		template <typename T>
		[[nodiscard]] constexpr T fixed_point_int_pow( const T base, const int exp ) noexcept
		{
			T result = 1;
			for ( int i = 0; i < exp; ++i )
			{
				result *= base;
			}
			return result;
		}

		/// @brief Returns true if base^exp fits within Rep without overflowing during computation
		template <standard_integral Rep>
		[[nodiscard]] consteval bool fixed_point_scale_fits( const int base, const int exp ) noexcept
		{
			if ( exp < 0 )
			{
				return false;
			}
			using unsigned_rep = std::make_unsigned_t<Rep>;
			constexpr unsigned_rep max_value = static_cast<unsigned_rep>( std::numeric_limits<Rep>::max() );
			const unsigned_rep ubase = static_cast<unsigned_rep>( base );
			unsigned_rep result = 1;
			for ( int i = 0; i < exp; ++i )
			{
				if ( result > max_value / ubase )
				{
					return false;
				}
				result *= ubase;
			}
			return true;
		}

		/// @brief Selects an integer type at least twice as wide as Rep, preserving signedness, used to hold the
		/// intermediary result of a multiplication or division without losing magnitude
		template <standard_integral Rep>
		struct fixed_point_wider
		{
			static constexpr std::size_t bits = sizeof( Rep ) * CHAR_BIT * 2;
			using unsigned_type = std::conditional_t<( bits <= 64 ), uint_least_t<bits>, uint128_t>;
			using signed_type = std::conditional_t<( bits <= 64 ), int_least_t<bits>, int128_t>;
			using type = std::conditional_t<std::is_signed_v<Rep>, signed_type, unsigned_type>;
		};

		template <standard_integral Rep>
		using fixed_point_wider_t = typename fixed_point_wider<Rep>::type;
	}

	/// @brief A fixed point arithmetic type storing a real number as an integer scaled by a power of the chosen base
	///
	/// @details The stored integer equals @c real_value * scale where @c scale is @c base^Fraction and @c base is 2 for
	/// fixed_point_base::binary or 10 for fixed_point_base::decimal. See @ref fixed_point_base for guidance on choosing
	/// a base. Arithmetic wraps on overflow to match built in integer behaviour and truncates toward zero when
	/// precision is lost, matching integer division. Conversions to and from a real value are explicit because scaling
	/// into the representation is lossy and, for a binary base, implicitly converting out to a floating point would
	/// forfeit the determinism the type exists to provide.
	///
	/// @tparam Rep Unqualified standard integer type used to store the scaled representation, signed or unsigned
	/// @tparam Fraction Number of fractional bits (binary) or fractional digits (decimal) reserved within Rep
	/// @tparam Base Radix of the fractional scale, see @ref fixed_point_base
	template <standard_integral Rep, int Fraction, fixed_point_base Base = fixed_point_base::binary>
		requires std::same_as<Rep, std::remove_cv_t<Rep>>
	class fixed_point
	{
		static_assert( Fraction >= 0, "Fraction must be non-negative" );

		static constexpr int radix = Base == fixed_point_base::binary ? 2 : 10;

		using intermediary_type = detail::fixed_point_wider_t<Rep>;
		using unsigned_type = std::make_unsigned_t<Rep>;

		template <standard_integral Int>
		using scalar_wider = detail::fixed_point_wider<std::conditional_t<( sizeof( Int ) > sizeof( Rep ) ), Int, Rep>>;

		template <standard_integral Int>
		using scalar_intermediary_type = std::conditional_t<
			std::is_signed_v<Rep> || std::is_signed_v<Int>,
			typename scalar_wider<Int>::signed_type,
			typename scalar_wider<Int>::unsigned_type>;

		static_assert(
			detail::fixed_point_scale_fits<Rep>( radix, Fraction ),
			"The scale base^Fraction overflows the representation type Rep"
		);

	public:
		using underlying_type = Rep;

		/// @brief The factor base^Fraction by which a real value is multiplied to form the stored representation
		/// @details Computed in intermediary_type, which is at least twice as wide as Rep, so the running product never
		/// overflows while building up base^Fraction; the result is asserted to fit Rep above.
		static constexpr underlying_type scale =
			static_cast<underlying_type>( detail::fixed_point_int_pow<intermediary_type>( radix, Fraction ) );

		constexpr fixed_point() noexcept = default;

		/// @brief Construct directly from a raw scaled representation without applying any scaling
		constexpr fixed_point( from_underlying_t, const underlying_type value ) noexcept
			: m_value( value )
		{
		}

		/// @brief Construct from a whole integer value, scaling it into the representation
		template <standard_integral Int>
		constexpr explicit fixed_point( const Int value ) noexcept
			: m_value(
				  static_cast<Rep>(
					  static_cast<unsigned_type>( static_cast<Rep>( value ) ) * static_cast<unsigned_type>( scale )
				  )
			  )
		{
		}

		/// @brief Construct from a floating point value, scaling in at least double precision and truncating toward
		/// zero.
		/// @pre The scaled value must be finite and in the range [Rep's lowest value, Rep's maximum value + 1).
		template <std::floating_point Float>
		constexpr explicit fixed_point( const Float value ) noexcept
		{
			using wide = std::common_type_t<Float, double>;
			constexpr wide lower = static_cast<wide>( std::numeric_limits<Rep>::lowest() );
			// The exclusive power-of-two bound is exact even when Rep's maximum rounds up in wide.
			constexpr wide upper = detail::fixed_point_int_pow<wide>( 2, std::numeric_limits<Rep>::digits );
			const wide input = static_cast<wide>( value );
			if constexpr ( scale != 1 )
			{
				// Reject extreme inputs before the multiplication itself can overflow.
				MCLO_ASSERT( input >= lower && input < upper, "Fixed point input is out of range" );
			}
			const wide scaled = input * static_cast<wide>( scale );
			MCLO_ASSERT( scaled >= lower && scaled < upper, "Scaled fixed point value is out of range" );
			m_value = static_cast<Rep>( scaled );
		}

		/// @brief Convert from another fixed_point configuration, rescaling the stored value into this type
		///
		/// @details Rescales using exact integer arithmetic (a bit shift when both bases are binary, or a 128-bit
		/// intermediary otherwise) so no precision is lost beyond the unavoidable truncation toward zero when this
		/// type has fewer fractional positions. Explicit because the conversion is generally lossy; prefer it over
		/// routing through a floating point value so binary conversions stay exact and deterministic.
		template <standard_integral Rep2, int Fraction2, fixed_point_base Base2>
		constexpr explicit fixed_point( const fixed_point<Rep2, Fraction2, Base2> other ) noexcept
		{
			if constexpr ( Base == fixed_point_base::binary && Base2 == fixed_point_base::binary )
			{
				if constexpr ( Fraction == Fraction2 )
				{
					m_value = static_cast<Rep>( other.underlying() );
				}
				else if constexpr ( Fraction > Fraction2 )
				{
					constexpr int shift = Fraction - Fraction2;
					if constexpr ( shift >= std::numeric_limits<unsigned_type>::digits )
					{
						m_value = 0;
					}
					else
					{
						m_value = static_cast<Rep>( static_cast<unsigned_type>( other.underlying() ) << shift );
					}
				}
				else
				{
					constexpr int shift = Fraction2 - Fraction;
					if constexpr ( shift >= std::numeric_limits<std::make_unsigned_t<Rep2>>::digits )
					{
						m_value = 0;
					}
					else if constexpr ( std::is_signed_v<Rep2> )
					{
						// Divide by compile-time power of 2 so negative values truncate toward zero (not floor).
						m_value = static_cast<Rep>( other.underlying() / ( Rep2{ 1 } << shift ) );
					}
					else
					{
						m_value = static_cast<Rep>( other.underlying() >> shift );
					}
				}
			}
			else
			{
				using wide = std::conditional_t<std::is_signed_v<Rep> || std::is_signed_v<Rep2>, int128_t, uint128_t>;
				const wide scaled = static_cast<wide>( other.underlying() ) * static_cast<wide>( scale );
				m_value = static_cast<Rep>( scaled / static_cast<wide>( decltype( other )::scale ) );
			}
		}

		/// @brief Convert back to a real floating point value
		template <std::floating_point Float>
		[[nodiscard]] constexpr explicit operator Float() const noexcept
		{
			return static_cast<Float>( m_value ) / static_cast<Float>( scale );
		}

		/// @brief Access the raw scaled representation
		[[nodiscard]] constexpr underlying_type underlying() const noexcept
		{
			return m_value;
		}

		/// @brief The whole number portion, truncated toward zero
		[[nodiscard]] constexpr underlying_type integer_part() const noexcept
		{
			return static_cast<Rep>( m_value / scale );
		}

		/// @brief The fractional portion as a raw scaled representation, keeping the sign of the value
		///
		/// @details For a decimal base this is directly the fractional digits, while for a binary base it is the
		/// remainder measured in units of one over the scaling factor.
		[[nodiscard]] constexpr underlying_type fractional_part() const noexcept
		{
			return static_cast<Rep>( m_value % scale );
		}

		[[nodiscard]] constexpr auto operator<=>( const fixed_point& other ) const noexcept = default;
		[[nodiscard]] constexpr bool operator==( const fixed_point& other ) const noexcept = default;

		[[nodiscard]] constexpr fixed_point operator-() const noexcept
			requires( std::is_signed_v<Rep> )
		{
			return { from_underlying, static_cast<Rep>( unsigned_type( 0 ) - static_cast<unsigned_type>( m_value ) ) };
		}

		[[nodiscard]] constexpr friend fixed_point operator+( const fixed_point lhs, const fixed_point rhs ) noexcept
		{
			return {
				from_underlying,
				static_cast<Rep>(
					static_cast<unsigned_type>( lhs.m_value ) + static_cast<unsigned_type>( rhs.m_value )
				)
			};
		}

		[[nodiscard]] constexpr friend fixed_point operator-( const fixed_point lhs, const fixed_point rhs ) noexcept
		{
			return {
				from_underlying,
				static_cast<Rep>(
					static_cast<unsigned_type>( lhs.m_value ) - static_cast<unsigned_type>( rhs.m_value )
				)
			};
		}

		[[nodiscard]] constexpr friend fixed_point operator*( const fixed_point lhs, const fixed_point rhs ) noexcept
		{
			const intermediary_type full =
				static_cast<intermediary_type>( lhs.m_value ) * static_cast<intermediary_type>( rhs.m_value );
			return { from_underlying, static_cast<Rep>( full / scale ) };
		}

		[[nodiscard]] constexpr friend fixed_point operator/( const fixed_point lhs, const fixed_point rhs ) noexcept
		{
			MCLO_DEBUG_ASSERT( rhs.m_value != 0, "Division by zero" );
			const intermediary_type full =
				static_cast<intermediary_type>( lhs.m_value ) * static_cast<intermediary_type>( scale );
			return { from_underlying, static_cast<Rep>( full / static_cast<intermediary_type>( rhs.m_value ) ) };
		}

		template <standard_integral Int>
		[[nodiscard]] constexpr friend fixed_point operator*( const fixed_point lhs, const Int rhs ) noexcept
		{
			using wide = scalar_intermediary_type<Int>;
			return { from_underlying, static_cast<Rep>( static_cast<wide>( lhs.m_value ) * static_cast<wide>( rhs ) ) };
		}

		template <standard_integral Int>
		[[nodiscard]] constexpr friend fixed_point operator*( const Int lhs, const fixed_point rhs ) noexcept
		{
			return rhs * lhs;
		}

		template <standard_integral Int>
		[[nodiscard]] constexpr friend fixed_point operator/( const fixed_point lhs, const Int rhs ) noexcept
		{
			MCLO_DEBUG_ASSERT( rhs != 0, "Division by zero" );
			using wide = scalar_intermediary_type<Int>;
			return { from_underlying, static_cast<Rep>( static_cast<wide>( lhs.m_value ) / static_cast<wide>( rhs ) ) };
		}

		constexpr fixed_point& operator+=( const fixed_point other ) noexcept
		{
			*this = *this + other;
			return *this;
		}

		constexpr fixed_point& operator-=( const fixed_point other ) noexcept
		{
			*this = *this - other;
			return *this;
		}

		constexpr fixed_point& operator*=( const fixed_point other ) noexcept
		{
			*this = *this * other;
			return *this;
		}

		template <standard_integral Int>
		constexpr fixed_point& operator*=( const Int other ) noexcept
		{
			*this = *this * other;
			return *this;
		}

		constexpr fixed_point& operator/=( const fixed_point other ) noexcept
		{
			*this = *this / other;
			return *this;
		}

		template <standard_integral Int>
		constexpr fixed_point& operator/=( const Int other ) noexcept
		{
			*this = *this / other;
			return *this;
		}

		/// @brief Increment by one whole unit
		constexpr fixed_point& operator++() noexcept
		{
			m_value = static_cast<Rep>( static_cast<unsigned_type>( m_value ) + static_cast<unsigned_type>( scale ) );
			return *this;
		}

		/// @brief Increment by one whole unit, returning the value before the change
		constexpr fixed_point operator++( int ) noexcept
		{
			const fixed_point old = *this;
			++*this;
			return old;
		}

		/// @brief Decrement by one whole unit
		constexpr fixed_point& operator--() noexcept
		{
			m_value = static_cast<Rep>( static_cast<unsigned_type>( m_value ) - static_cast<unsigned_type>( scale ) );
			return *this;
		}

		/// @brief Decrement by one whole unit, returning the value before the change
		constexpr fixed_point operator--( int ) noexcept
		{
			const fixed_point old = *this;
			--*this;
			return old;
		}

		/// @brief Absolute value, found by ADL to act as a customization point for std::abs style usage
		[[nodiscard]] constexpr friend fixed_point abs( const fixed_point value ) noexcept
			requires( std::is_signed_v<Rep> )
		{
			return value.m_value < 0 ? -value : value;
		}

		/// @brief Largest whole value not greater than value, rounding toward negative infinity
		[[nodiscard]] constexpr friend fixed_point floor( const fixed_point value ) noexcept
		{
			unsigned_type whole = static_cast<unsigned_type>( value.m_value / scale );
			if constexpr ( std::is_signed_v<Rep> )
			{
				if ( value.m_value % scale != 0 && value.m_value < 0 )
				{
					--whole;
				}
			}
			return { from_underlying, static_cast<Rep>( whole * static_cast<unsigned_type>( scale ) ) };
		}

		/// @brief Smallest whole value not less than value, rounding toward positive infinity
		[[nodiscard]] constexpr friend fixed_point ceil( const fixed_point value ) noexcept
		{
			unsigned_type whole = static_cast<unsigned_type>( value.m_value / scale );
			if ( value.m_value % scale != 0 && value.m_value > 0 )
			{
				++whole;
			}
			return { from_underlying, static_cast<Rep>( whole * static_cast<unsigned_type>( scale ) ) };
		}

		/// @brief Whole value with the fractional part discarded, rounding toward zero
		[[nodiscard]] constexpr friend fixed_point trunc( const fixed_point value ) noexcept
		{
			const unsigned_type whole = static_cast<unsigned_type>( value.m_value / scale );
			return { from_underlying, static_cast<Rep>( whole * static_cast<unsigned_type>( scale ) ) };
		}

		/// @brief Nearest whole value, rounding halves away from zero
		[[nodiscard]] constexpr friend fixed_point round( const fixed_point value ) noexcept
		{
			constexpr intermediary_type wide_scale = static_cast<intermediary_type>( scale );
			constexpr intermediary_type half = wide_scale / 2;
			const intermediary_type wide_val = static_cast<intermediary_type>( value.m_value );
			const intermediary_type biased =
				( std::is_signed_v<Rep> && wide_val < 0 ) ? ( wide_val - half ) : ( wide_val + half );
			const unsigned_type whole = static_cast<unsigned_type>( biased / wide_scale );
			return { from_underlying, static_cast<Rep>( whole * static_cast<unsigned_type>( scale ) ) };
		}

		/// @brief Fractional part, equal to value - trunc( value ), keeping the sign of value
		[[nodiscard]] constexpr friend fixed_point frac( const fixed_point value ) noexcept
		{
			return { from_underlying, static_cast<Rep>( value.m_value % scale ) };
		}

		/// @brief Linear interpolation, a + ( b - a ) * t, with t typically in the range zero to one
		[[nodiscard]] constexpr friend fixed_point lerp(
			const fixed_point a, const fixed_point b, const fixed_point t
		) noexcept
		{
			const intermediary_type start = a.m_value;
			const intermediary_type end = b.m_value;
			const intermediary_type distance = start > end ? start - end : end - start;
			const intermediary_type offset = distance * static_cast<intermediary_type>( t.m_value ) / scale;
			return { from_underlying, static_cast<Rep>( start > end ? start - offset : start + offset ) };
		}

		/// @brief Clamp value into the inclusive range [ low, high ]
		[[nodiscard]] constexpr friend fixed_point clamp(
			const fixed_point value, const fixed_point low, const fixed_point high
		) noexcept
		{
			MCLO_DEBUG_ASSERT( !( high < low ), "clamp: low must not be greater than high" );
			return value < low ? low : high < value ? high : value;
		}

	private:
		Rep m_value = 0;
	};

	/// @brief Binary fixed point with 8 fractional bits stored in 16 bits (Q8.8)
	using fixed_b16 = fixed_point<std::int16_t, 8>;
	/// @brief Binary fixed point with 16 fractional bits stored in 32 bits (Q16.16)
	using fixed_b32 = fixed_point<std::int32_t, 16>;
	/// @brief Binary fixed point with 32 fractional bits stored in 64 bits (Q32.32)
	using fixed_b64 = fixed_point<std::int64_t, 32>;

	/// @brief Decimal fixed point with 3 fractional digits stored in 32 bits, leaving an integer range of about +/- 2.1
	/// million
	using fixed_d32 = fixed_point<std::int32_t, 3, fixed_point_base::decimal>;
	/// @brief Decimal fixed point with 9 fractional digits stored in 64 bits
	using fixed_d64 = fixed_point<std::int64_t, 9, fixed_point_base::decimal>;

	namespace detail
	{
		template <typename Fixed, std::size_t N>
		[[nodiscard]] consteval std::optional<typename Fixed::underlying_type> parse_fixed_point_literal(
			const char ( &literal )[ N ]
		) noexcept
		{
			using rep = typename Fixed::underlying_type;
			constexpr bool binary_target = std::numeric_limits<Fixed>::radix == 2;
			const std::string_view text( literal, N - 1 );
			const bool hex = text.starts_with( "0x" ) || text.starts_with( "0X" );
			const bool binary = text.starts_with( "0b" ) || text.starts_with( "0B" );
			const bool octal = text.front() == '0' && text.find_first_of( ".eE" ) == std::string_view::npos;
			const unsigned radix = hex ? 16 : binary ? 2 : octal ? 8 : 10;

			std::uint8_t digits[ N ]{};
			std::size_t count = 0;
			std::int64_t exponent = 0;
			bool after_point = false;
			std::size_t i = hex || binary ? 2 : 0;
			for ( ; i < text.size(); ++i )
			{
				const char c = text[ i ];
				if ( hex ? ( c == 'p' || c == 'P' ) : ( c == 'e' || c == 'E' ) )
				{
					break;
				}
				if ( c == '.' )
				{
					after_point = true;
				}
				else if ( c != '\'' )
				{
					const auto digit = from_hex( c );
					if ( count != 0 || digit != 0 )
					{
						digits[ count++ ] = digit;
					}
					if ( after_point )
					{
						exponent -= hex ? 4 : 1;
					}
				}
			}
			if ( count == 0 )
			{
				return rep{ 0 };
			}
			if ( i < text.size() )
			{
				++i;
				const bool negative = text[ i ] == '-';
				if ( negative || text[ i ] == '+' )
				{
					++i;
				}
				std::int64_t power = 0;
				for ( ; i < text.size(); ++i )
				{
					if ( text[ i ] != '\'' )
					{
						power = power * 10 + ( text[ i ] - '0' );
						if ( power > std::numeric_limits<int>::max() )
						{
							if ( negative && binary_target )
							{
								return rep{ 0 };
							}
							return std::nullopt;
						}
					}
				}
				exponent += negative ? -power : power;
			}

			std::uint64_t scale = Fixed::scale;
			if ( hex )
			{
				// Express the binary exponent in whole hexadecimal digits, folding the leftover bits into scale.
				const auto bits = ( exponent % 4 + 4 ) % 4;
				scale <<= bits;
				exponent = ( exponent - bits ) / 4;
			}

			// Multiply from the least significant digit, tracking precision lost below the raw unit.
			std::uint64_t fraction = 0;
			bool inexact = false;
			for ( ; exponent < 0; ++exponent )
			{
				const auto digit = count != 0 ? digits[ --count ] : 0u;
				fraction += digit * scale;
				if ( fraction % radix != 0 )
				{
					if constexpr ( !binary_target )
					{
						return std::nullopt;
					}
					inexact = true;
				}
				fraction /= radix;
				if ( count == 0 && fraction == 0 )
				{
					return rep{ 0 };
				}
			}

			// Truncation must not hide a magnitude just above the largest representable value.
			const std::uint64_t max_raw = std::numeric_limits<rep>::max() - ( inexact ? 1 : 0 );
			const std::uint64_t max_whole = ( max_raw - fraction ) / scale;
			std::uint64_t whole = 0;
			const auto length = count + static_cast<std::size_t>( exponent );
			for ( std::size_t j = 0; j < length; ++j )
			{
				whole = whole * radix + ( j < count ? digits[ j ] : 0u );
				if ( whole > max_whole )
				{
					return std::nullopt;
				}
			}
			return static_cast<rep>( whole * scale + fraction );
		}

		template <typename Fixed, char... Chars>
		[[nodiscard]] consteval Fixed fixed_point_literal() noexcept
		{
			constexpr char literal[] = { Chars..., '\0' };
			constexpr auto raw = parse_fixed_point_literal<Fixed>( literal );
			static_assert( raw.has_value(), "Fixed point literal is out of range or loses decimal precision" );
			return Fixed( from_underlying, *raw );
		}
	}

	inline namespace literals
	{
		/// @brief Binary literals truncate toward zero, while decimal literals must be exact.
		/// @details Out-of-range magnitudes are rejected at compile time before truncation.
		/// @note The sign is applied after literal conversion. Use std::numeric_limits<T>::lowest() for the minimum.
		inline namespace fixed_point_literals
		{
			/// @brief Create a fixed_b16 literal, truncating toward zero.
			template <char... Chars>
			[[nodiscard]] consteval fixed_b16 operator""_fb16() noexcept
			{
				return detail::fixed_point_literal<fixed_b16, Chars...>();
			}

			/// @brief Create a fixed_b32 literal, truncating toward zero.
			template <char... Chars>
			[[nodiscard]] consteval fixed_b32 operator""_fb32() noexcept
			{
				return detail::fixed_point_literal<fixed_b32, Chars...>();
			}

			/// @brief Create a fixed_b64 literal, truncating toward zero.
			template <char... Chars>
			[[nodiscard]] consteval fixed_b64 operator""_fb64() noexcept
			{
				return detail::fixed_point_literal<fixed_b64, Chars...>();
			}

			/// @brief Create an exactly representable fixed_d32 literal.
			template <char... Chars>
			[[nodiscard]] consteval fixed_d32 operator""_fd32() noexcept
			{
				return detail::fixed_point_literal<fixed_d32, Chars...>();
			}

			/// @brief Create an exactly representable fixed_d64 literal.
			template <char... Chars>
			[[nodiscard]] consteval fixed_d64 operator""_fd64() noexcept
			{
				return detail::fixed_point_literal<fixed_d64, Chars...>();
			}
		}
	}
}

template <mclo::standard_integral Rep, int Fraction, mclo::fixed_point_base Base>
class std::numeric_limits<mclo::fixed_point<Rep, Fraction, Base>>
{
	using type = mclo::fixed_point<Rep, Fraction, Base>;
	using underlying_limits = std::numeric_limits<Rep>;

public:
	static constexpr bool is_specialized = true;
	static constexpr bool is_signed = underlying_limits::is_signed;
	static constexpr bool is_integer = false;
	static constexpr bool is_exact = true;
	static constexpr bool has_infinity = false;
	static constexpr bool has_quiet_NaN = false;
	static constexpr bool has_signaling_NaN = false;
	MCLO_DISABLE_WARNINGS( MCLO_WARNING_DEPRECATED )
	static constexpr std::float_denorm_style has_denorm = std::denorm_absent;
	static constexpr bool has_denorm_loss = false;
	MCLO_RESTORE_WARNINGS
	static constexpr std::float_round_style round_style = std::round_toward_zero;
	static constexpr bool is_iec559 = false;
	static constexpr bool is_bounded = true;
	static constexpr bool is_modulo = true;
	static constexpr int digits =
		Base == mclo::fixed_point_base::binary ? underlying_limits::digits : underlying_limits::digits10;
	static constexpr int digits10 = underlying_limits::digits10;
	static constexpr int max_digits10 = underlying_limits::max_digits10;
	static constexpr int radix = Base == mclo::fixed_point_base::binary ? 2 : 10;
	static constexpr int min_exponent = 0;
	static constexpr int min_exponent10 = 0;
	static constexpr int max_exponent = 0;
	static constexpr int max_exponent10 = 0;
	static constexpr bool traps = underlying_limits::traps;
	static constexpr bool tinyness_before = false;

	static constexpr type min() noexcept
	{
		return lowest();
	}

	static constexpr type lowest() noexcept
	{
		return type( mclo::from_underlying, underlying_limits::lowest() );
	}

	static constexpr type max() noexcept
	{
		return type( mclo::from_underlying, underlying_limits::max() );
	}

	static constexpr type epsilon() noexcept
	{
		return type( mclo::from_underlying, Rep( 1 ) );
	}

	static constexpr type round_error() noexcept
	{
		return type( mclo::from_underlying, Rep( 0 ) );
	}

	static constexpr type infinity() noexcept
	{
		return {};
	}

	static constexpr type quiet_NaN() noexcept
	{
		return {};
	}

	static constexpr type signaling_NaN() noexcept
	{
		return {};
	}

	static constexpr type denorm_min() noexcept
	{
		return {};
	}
};

template <mclo::standard_integral Rep, int Fraction, mclo::fixed_point_base Base>
struct std::hash<mclo::fixed_point<Rep, Fraction, Base>>
{
	[[nodiscard]] std::size_t operator()( const mclo::fixed_point<Rep, Fraction, Base> value ) const noexcept
	{
		return std::hash<Rep>{}( value.underlying() );
	}
};
