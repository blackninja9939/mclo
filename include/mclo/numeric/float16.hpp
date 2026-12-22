#pragma once

#include <version>

#if defined( __STDCPP_FLOAT16_T__ ) && defined( __has_include )
#if __has_include( <stdfloat> )
#define MCLO_DETAIL_HAS_STD_FLOAT16 1
#endif
#endif

#ifdef MCLO_DETAIL_HAS_STD_FLOAT16

#include <cmath>
#include <stdfloat>

namespace mclo
{
	/// @brief IEEE 754 binary16 half-precision floating-point type.
	using std::float16_t;

	/// @brief Computes the absolute value of a @c float16_t.
	[[nodiscard]] constexpr float16_t abs( const float16_t value ) noexcept
	{
		return std::abs( value );
	}

	/// @brief Returns @c true if @p value is NaN.
	[[nodiscard]] constexpr bool isnan( const float16_t value ) noexcept
	{
		return std::isnan( value );
	}

	/// @brief Returns @c true if @p value is positive or negative infinity.
	[[nodiscard]] constexpr bool isinf( const float16_t value ) noexcept
	{
		return std::isinf( value );
	}

	/// @brief Returns @c true if @p value is finite (neither infinity nor NaN).
	[[nodiscard]] constexpr bool isfinite( const float16_t value ) noexcept
	{
		return std::isfinite( value );
	}

	/// @brief Returns @c true if the sign bit of @p value is set.
	[[nodiscard]] constexpr bool signbit( const float16_t value ) noexcept
	{
		return std::signbit( value );
	}

	/// @brief Returns a value with the magnitude of @p mag and the sign bit of @p sgn.
	[[nodiscard]] constexpr float16_t copysign( const float16_t mag, const float16_t sgn ) noexcept
	{
		return std::copysign( mag, sgn );
	}

	/// @brief Computes the largest integer value not greater than @p value.
	[[nodiscard]] constexpr float16_t floor( const float16_t value ) noexcept
	{
		return std::floor( value );
	}

	/// @brief Computes the smallest integer value not less than @p value.
	[[nodiscard]] constexpr float16_t ceil( const float16_t value ) noexcept
	{
		return std::ceil( value );
	}

	/// @brief Truncates @p value toward zero to the nearest integer value.
	[[nodiscard]] constexpr float16_t trunc( const float16_t value ) noexcept
	{
		return std::trunc( value );
	}

	/// @brief Rounds @p value to the nearest integer value, rounding halfway cases away from zero.
	[[nodiscard]] constexpr float16_t round( const float16_t value ) noexcept
	{
		return std::round( value );
	}

	/// @brief Computes the square root of @p value.
	[[nodiscard]] inline float16_t sqrt( const float16_t value ) noexcept
	{
		return std::sqrt( value );
	}

	/// @brief Computes the fused multiply-add @c a * b + c rounded once to @c float16_t.
	[[nodiscard]] inline float16_t fma( const float16_t a, const float16_t b, const float16_t c ) noexcept
	{
		return std::fma( a, b, c );
	}

	/// @brief Returns the smaller of @p a and @p b, treating NaN as missing data per IEEE 754 @c fmin.
	[[nodiscard]] constexpr float16_t fmin( const float16_t a, const float16_t b ) noexcept
	{
		return std::fmin( a, b );
	}

	/// @brief Returns the larger of @p a and @p b, treating NaN as missing data per IEEE 754 @c fmax.
	[[nodiscard]] constexpr float16_t fmax( const float16_t a, const float16_t b ) noexcept
	{
		return std::fmax( a, b );
	}

	inline namespace literals
	{
		inline namespace float16_literals
		{
			/// @brief User-defined literal producing a @c float16_t from a floating-point literal.
			[[nodiscard]] constexpr float16_t operator""_f16( const long double value ) noexcept
			{
				return static_cast<float16_t>( value );
			}

			/// @brief User-defined literal producing a @c float16_t from an integer literal.
			[[nodiscard]] constexpr float16_t operator""_f16( const unsigned long long value ) noexcept
			{
				return static_cast<float16_t>( value );
			}
		}
	}
}

#else

#include "mclo/debug/assert.hpp"
#include "mclo/platform/arch_detection.hpp"
#include "mclo/platform/compiler_detection.hpp"
#include "mclo/platform/warnings.hpp"

#include <bit>
#include <cmath>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <type_traits>

// MSVC does not define __F16C__ under /arch:AVX2, even though AVX2 implies F16C on x86-64.
#if defined( MCLO_ARCH_X86 ) && ( defined( __F16C__ ) || ( defined( MCLO_COMPILER_MSVC ) && defined( __AVX2__ ) ) )
#define MCLO_DETAIL_HAS_F16C 1
#include <immintrin.h>
#else
#define MCLO_DETAIL_HAS_F16C 0
#endif

namespace mclo
{
	namespace detail
	{
		[[nodiscard]] constexpr float float16_to_float_soft( const std::uint16_t bits ) noexcept
		{
			const std::uint32_t sign = static_cast<std::uint32_t>( bits & 0x8000u ) << 16;
			const std::uint32_t exp = static_cast<std::uint32_t>( ( bits >> 10 ) & 0x1Fu );
			const std::uint32_t mant = static_cast<std::uint32_t>( bits & 0x03FFu );

			if ( exp == 0u )
			{
				if ( mant == 0u )
				{
					return std::bit_cast<float>( sign );
				}

				// Subnormal binary16: value = (-1)^sign * mant * 2^-24.
				// Shift mant left so its leading 1 reaches bit 10 (implicit bit), then map into binary32.
				const std::uint32_t lz = static_cast<std::uint32_t>( std::countl_zero( mant ) );
				const std::uint32_t shift = lz - 21u;
				const std::uint32_t norm_mant = ( mant << shift ) & 0x03FFu;
				const std::uint32_t f_exp = 113u - shift;
				return std::bit_cast<float>( sign | ( f_exp << 23 ) | ( norm_mant << 13 ) );
			}

			if ( exp == 0x1Fu )
			{
				if ( mant == 0u )
				{
					return std::bit_cast<float>( sign | 0x7F800000u );
				}
				// Quietize NaN and preserve sign and payload bits.
				return std::bit_cast<float>( sign | 0x7FC00000u | ( mant << 13 ) );
			}

			return std::bit_cast<float>( sign | ( ( exp + 112u ) << 23 ) | ( mant << 13 ) );
		}

		[[nodiscard]] constexpr std::uint16_t float_to_float16_soft( const float value ) noexcept
		{
			const std::uint32_t bits = std::bit_cast<std::uint32_t>( value );
			const std::uint16_t sign = static_cast<std::uint16_t>( ( bits >> 16 ) & 0x8000u );
			const std::int32_t exp = static_cast<std::int32_t>( ( bits >> 23 ) & 0xFFu );
			const std::uint32_t mant = bits & 0x007FFFFFu;

			if ( exp == 0xFF )
			{
				if ( mant == 0u )
				{
					return static_cast<std::uint16_t>( sign | 0x7C00u );
				}
				// Preserve top payload bits and force the quiet NaN bit so non-zero payloads never become inf.
				return static_cast<std::uint16_t>( sign | 0x7E00u | static_cast<std::uint16_t>( mant >> 13 ) );
			}

			const std::int32_t half_exp = exp - 112;

			if ( half_exp >= 31 )
			{
				return static_cast<std::uint16_t>( sign | 0x7C00u );
			}

			if ( half_exp <= 0 )
			{
				// Values strictly below 2^-25 always round to signed zero.
				if ( half_exp < -10 )
				{
					return sign;
				}

				const std::uint32_t sig = mant | 0x00800000u;
				const std::uint32_t shift = static_cast<std::uint32_t>( 14 - half_exp );
				const std::uint32_t sub = sig >> shift;
				const std::uint32_t halfway = std::uint32_t{ 1 } << ( shift - 1u );
				const std::uint32_t rem = sig & ( ( std::uint32_t{ 1 } << shift ) - 1u );
				const std::uint32_t round_up = ( rem > halfway || ( rem == halfway && ( sub & 1u ) != 0u ) ) ? 1u : 0u;
				return static_cast<std::uint16_t>( sign | ( sub + round_up ) );
			}

			const std::uint32_t half_mant = mant >> 13;
			const std::uint32_t round_bits = mant & 0x1FFFu;
			const std::uint32_t round_up = ( ( round_bits + ( half_mant & 1u ) ) > 0x1000u ) ? 1u : 0u;
			const std::uint32_t rounded = ( ( static_cast<std::uint32_t>( half_exp ) << 10 ) | half_mant ) + round_up;
			return static_cast<std::uint16_t>( sign | rounded );
		}

		[[nodiscard]] constexpr std::uint16_t double_to_float16_soft( const double value ) noexcept
		{
			const std::uint64_t bits = std::bit_cast<std::uint64_t>( value );
			const std::uint16_t sign = static_cast<std::uint16_t>( ( bits >> 48 ) & 0x8000u );
			const std::int32_t exp = static_cast<std::int32_t>( ( bits >> 52 ) & 0x7FFu );
			const std::uint64_t mant = bits & 0x000FFFFFFFFFFFFFULL;

			if ( exp == 0x7FF )
			{
				if ( mant == 0u )
				{
					return static_cast<std::uint16_t>( sign | 0x7C00u );
				}
				return static_cast<std::uint16_t>( sign | 0x7E00u | static_cast<std::uint16_t>( mant >> 42 ) );
			}

			const std::int32_t half_exp = exp - 1008;

			if ( half_exp >= 31 )
			{
				return static_cast<std::uint16_t>( sign | 0x7C00u );
			}

			if ( half_exp <= 0 )
			{
				if ( half_exp < -10 )
				{
					return sign;
				}

				const std::uint64_t sig = mant | 0x0010000000000000ULL;
				const std::uint32_t shift = static_cast<std::uint32_t>( 43 - half_exp );
				const std::uint64_t sub = sig >> shift;
				const std::uint64_t halfway = std::uint64_t{ 1 } << ( shift - 1u );
				const std::uint64_t rem = sig & ( ( std::uint64_t{ 1 } << shift ) - 1u );
				const std::uint64_t round_up = ( rem > halfway || ( rem == halfway && ( sub & 1u ) != 0u ) ) ? 1u : 0u;
				return static_cast<std::uint16_t>( sign | static_cast<std::uint16_t>( sub + round_up ) );
			}

			const std::uint64_t half_mant = mant >> 42;
			const std::uint64_t round_bits = mant & ( ( std::uint64_t{ 1 } << 42 ) - 1u );
			constexpr std::uint64_t halfway = std::uint64_t{ 1 } << 41;
			const std::uint32_t round_up =
				( round_bits > halfway || ( round_bits == halfway && ( half_mant & 1u ) != 0u ) ) ? 1u : 0u;
			const std::uint32_t rounded =
				( ( static_cast<std::uint32_t>( half_exp ) << 10 ) | static_cast<std::uint32_t>( half_mant ) )
				+ round_up;
			return static_cast<std::uint16_t>( sign | rounded );
		}

		// Every binary16 midpoint is a multiple of 2^-25. Keep one extra bit and jam all
		// remaining bits into it so narrowing to double cannot create a spurious tie.
		[[nodiscard]] constexpr std::uint16_t float16_from_units(
			const std::uint64_t units, const bool sticky
		) noexcept
		{
			// Both callers scale magnitudes below 100000 by 2^26, so a signed conversion is exact.
			MCLO_ASSUME( units < ( std::uint64_t{ 1 } << 43 ), "Scaled binary16 magnitude exceeds 43 bits" );
			const auto significand = static_cast<std::int64_t>( units | static_cast<std::uint64_t>( sticky ) );
			return double_to_float16_soft( static_cast<double>( significand ) * 0x1p-26 );
		}

		[[nodiscard]] constexpr std::uint16_t long_double_to_float16( const long double value ) noexcept
		{
			if constexpr ( std::numeric_limits<long double>::digits > std::numeric_limits<double>::digits )
			{
				if ( value != 0 && value == value )
				{
					const std::uint16_t sign = value < 0 ? 0x8000u : 0u;
					const long double magnitude = value < 0 ? -value : value;
					if ( magnitude >= 65520 )
					{
						return static_cast<std::uint16_t>( sign | 0x7C00u );
					}
					const long double scaled = magnitude * 0x1p26L;
					const auto units = static_cast<std::uint64_t>( scaled );
					return static_cast<std::uint16_t>(
						sign | float16_from_units( units, scaled != static_cast<long double>( units ) )
					);
				}
			}
			return double_to_float16_soft( static_cast<double>( value ) );
		}

		[[nodiscard]] constexpr float float16_to_float( const std::uint16_t bits ) noexcept
		{
			if ( !std::is_constant_evaluated() )
			{
#if MCLO_DETAIL_HAS_F16C
				return _mm_cvtss_f32( _mm_cvtph_ps( _mm_cvtsi32_si128( static_cast<int>( bits ) ) ) );
#elif defined( MCLO_ARCH_ARM ) && defined( __ARM_FP16_FORMAT_IEEE ) && defined( __FLT16_MANT_DIG__ )
				return static_cast<float>( std::bit_cast<_Float16>( bits ) );
#endif
			}
			return float16_to_float_soft( bits );
		}

		[[nodiscard]] constexpr std::uint16_t float_to_float16( const float value ) noexcept
		{
			if ( !std::is_constant_evaluated() )
			{
#if MCLO_DETAIL_HAS_F16C
				return static_cast<std::uint16_t>(
					_mm_cvtsi128_si32( _mm_cvtps_ph( _mm_set_ss( value ), _MM_FROUND_TO_NEAREST_INT ) )
				);
#elif defined( MCLO_ARCH_ARM ) && defined( __ARM_FP16_FORMAT_IEEE ) && defined( __FLT16_MANT_DIG__ )
				return std::bit_cast<std::uint16_t>( static_cast<_Float16>( value ) );
#endif
			}
			return float_to_float16_soft( value );
		}
	}

	/// @brief IEEE 754 binary16 half-precision floating-point type.
	/// @details A polyfill for C++23 @c std::float16_t, used when the compiler and standard library do not provide it.
	/// Stores an IEEE 754 binary16 bit pattern (1 sign bit, 5 exponent bits, 10 significand bits) in a
	/// @c std::uint16_t and performs arithmetic via @c float promotion, which is provably free of double-rounding for
	/// addition, subtraction, multiplication, division, and square root. Use @c std::bit_cast with @c std::uint16_t
	/// to inspect or construct raw IEEE 754 bit patterns portably across both this polyfill and @c std::float16_t.
	class float16_t
	{
	public:
		/// @brief Trivially default-constructs a @c float16_t (value-initialization yields @c +0.0).
		constexpr float16_t() noexcept = default;

		/// @brief Converts a single-precision @c float to @c float16_t using round-to-nearest-ties-to-even.
		constexpr explicit float16_t( const float value ) noexcept
			: m_bits( detail::float_to_float16( value ) )
		{
		}

		/// @brief Converts a double-precision @c double directly to @c float16_t without double-rounding.
		constexpr explicit float16_t( const double value ) noexcept
			: m_bits( detail::double_to_float16_soft( value ) )
		{
		}

		/// @brief Converts a @c long double to @c float16_t.
		constexpr explicit float16_t( const long double value ) noexcept
			: m_bits( detail::long_double_to_float16( value ) )
		{
		}

		/// @brief Converts an integral value to @c float16_t.
		/// @tparam Int Any standard or extended integral type.
		template <std::integral Int>
		constexpr explicit float16_t( const Int value ) noexcept
			: m_bits( detail::double_to_float16_soft( static_cast<double>( value ) ) )
		{
		}

		/// @brief Implicitly widens this @c float16_t to @c float without loss of precision.
		[[nodiscard]] constexpr operator float() const noexcept
		{
			return detail::float16_to_float( m_bits );
		}

		/// @brief Unary plus, returning the value unchanged.
		[[nodiscard]] constexpr float16_t operator+() const noexcept
		{
			return *this;
		}

		/// @brief Unary negation, flipping the sign bit (preserving @c -0.0 and NaN payloads).
		[[nodiscard]] constexpr float16_t operator-() const noexcept
		{
			return std::bit_cast<float16_t>( static_cast<std::uint16_t>( m_bits ^ 0x8000u ) );
		}

		/// @brief Adds @p rhs to this value.
		constexpr float16_t& operator+=( const float16_t rhs ) noexcept
		{
			*this = *this + rhs;
			return *this;
		}

		/// @brief Subtracts @p rhs from this value.
		constexpr float16_t& operator-=( const float16_t rhs ) noexcept
		{
			*this = *this - rhs;
			return *this;
		}

		/// @brief Multiplies this value by @p rhs.
		constexpr float16_t& operator*=( const float16_t rhs ) noexcept
		{
			*this = *this * rhs;
			return *this;
		}

		/// @brief Divides this value by @p rhs.
		constexpr float16_t& operator/=( const float16_t rhs ) noexcept
		{
			*this = *this / rhs;
			return *this;
		}

		/// @brief Compares two @c float16_t values for IEEE 754 equality (@c +0.0 == -0.0, NaN != NaN).
		[[nodiscard]] friend constexpr bool operator==( const float16_t lhs, const float16_t rhs ) noexcept
		{
			if ( ( lhs.m_bits & 0x7FFFu ) > 0x7C00u || ( rhs.m_bits & 0x7FFFu ) > 0x7C00u )
			{
				return false;
			}
			return lhs.m_bits == rhs.m_bits || ( ( lhs.m_bits | rhs.m_bits ) & 0x7FFFu ) == 0u;
		}

		/// @brief Three-way IEEE 754 comparison returning @c std::partial_ordering (unordered for NaN).
		[[nodiscard]] friend constexpr std::partial_ordering operator<=>(
			const float16_t lhs, const float16_t rhs
		) noexcept
		{
			if ( ( lhs.m_bits & 0x7FFFu ) > 0x7C00u || ( rhs.m_bits & 0x7FFFu ) > 0x7C00u )
			{
				return std::partial_ordering::unordered;
			}
			const auto to_key = []( const std::uint16_t bits ) constexpr noexcept -> std::int32_t {
				const auto mag = static_cast<std::int32_t>( bits & 0x7FFFu );
				return ( bits & 0x8000u ) != 0u ? -mag : mag;
			};
			return to_key( lhs.m_bits ) <=> to_key( rhs.m_bits );
		}

		/// @brief Adds two @c float16_t values, rounding once to @c float16_t.
		[[nodiscard]] friend constexpr float16_t operator+( const float16_t lhs, const float16_t rhs ) noexcept
		{
			return float16_t( static_cast<float>( lhs ) + static_cast<float>( rhs ) );
		}

		/// @brief Subtracts @p rhs from @p lhs, rounding once to @c float16_t.
		[[nodiscard]] friend constexpr float16_t operator-( const float16_t lhs, const float16_t rhs ) noexcept
		{
			return float16_t( static_cast<float>( lhs ) - static_cast<float>( rhs ) );
		}

		/// @brief Multiplies two @c float16_t values, rounding once to @c float16_t.
		[[nodiscard]] friend constexpr float16_t operator*( const float16_t lhs, const float16_t rhs ) noexcept
		{
			return float16_t( static_cast<float>( lhs ) * static_cast<float>( rhs ) );
		}

		/// @brief Divides @p lhs by @p rhs, rounding once to @c float16_t.
		[[nodiscard]] friend constexpr float16_t operator/( const float16_t lhs, const float16_t rhs ) noexcept
		{
			return float16_t( static_cast<float>( lhs ) / static_cast<float>( rhs ) );
		}

	private:
		std::uint16_t m_bits;
	};

	static_assert( sizeof( float16_t ) == sizeof( std::uint16_t ) );
	static_assert( alignof( float16_t ) == alignof( std::uint16_t ) );
	static_assert( std::is_trivially_copyable_v<float16_t> );
	static_assert( std::is_trivially_default_constructible_v<float16_t> );

	namespace detail
	{
		[[nodiscard]] constexpr std::uint16_t to_float16_bits( const float16_t value ) noexcept
		{
			return std::bit_cast<std::uint16_t>( value );
		}

		[[nodiscard]] constexpr float16_t from_float16_bits( const std::uint16_t bits ) noexcept
		{
			return std::bit_cast<float16_t>( bits );
		}
	}

	/// @brief Computes the absolute value of @p value by clearing its sign bit.
	[[nodiscard]] constexpr float16_t abs( const float16_t value ) noexcept
	{
		return detail::from_float16_bits( static_cast<std::uint16_t>( detail::to_float16_bits( value ) & 0x7FFFu ) );
	}

	/// @brief Returns @c true if @p value is NaN.
	[[nodiscard]] constexpr bool isnan( const float16_t value ) noexcept
	{
		return ( detail::to_float16_bits( value ) & 0x7FFFu ) > 0x7C00u;
	}

	/// @brief Returns @c true if @p value is positive or negative infinity.
	[[nodiscard]] constexpr bool isinf( const float16_t value ) noexcept
	{
		return ( detail::to_float16_bits( value ) & 0x7FFFu ) == 0x7C00u;
	}

	/// @brief Returns @c true if @p value is finite (neither infinity nor NaN).
	[[nodiscard]] constexpr bool isfinite( const float16_t value ) noexcept
	{
		return ( detail::to_float16_bits( value ) & 0x7C00u ) != 0x7C00u;
	}

	/// @brief Returns @c true if the sign bit of @p value is set.
	[[nodiscard]] constexpr bool signbit( const float16_t value ) noexcept
	{
		return ( detail::to_float16_bits( value ) & 0x8000u ) != 0u;
	}

	/// @brief Returns a value with the magnitude of @p mag and the sign bit of @p sgn.
	[[nodiscard]] constexpr float16_t copysign( const float16_t mag, const float16_t sgn ) noexcept
	{
		const auto bits = static_cast<std::uint16_t>(
			( detail::to_float16_bits( mag ) & 0x7FFFu ) | ( detail::to_float16_bits( sgn ) & 0x8000u )
		);
		return detail::from_float16_bits( bits );
	}

	/// @brief Computes the largest integer value not greater than @p value.
	[[nodiscard]] inline float16_t floor( const float16_t value ) noexcept
	{
		return float16_t( std::floor( static_cast<float>( value ) ) );
	}

	/// @brief Computes the smallest integer value not less than @p value.
	[[nodiscard]] inline float16_t ceil( const float16_t value ) noexcept
	{
		return float16_t( std::ceil( static_cast<float>( value ) ) );
	}

	/// @brief Truncates @p value toward zero to the nearest integer value.
	[[nodiscard]] inline float16_t trunc( const float16_t value ) noexcept
	{
		return float16_t( std::trunc( static_cast<float>( value ) ) );
	}

	/// @brief Rounds @p value to the nearest integer value, rounding halfway cases away from zero.
	[[nodiscard]] inline float16_t round( const float16_t value ) noexcept
	{
		return float16_t( std::round( static_cast<float>( value ) ) );
	}

	/// @brief Computes the square root of @p value.
	[[nodiscard]] inline float16_t sqrt( const float16_t value ) noexcept
	{
		return float16_t( std::sqrt( static_cast<float>( value ) ) );
	}

	/// @brief Computes the fused multiply-add @c a * b + c rounded once to @c float16_t.
	/// @details Computed in @c double so the intermediate product and sum are exact and avoid double-rounding.
	[[nodiscard]] inline float16_t fma( const float16_t a, const float16_t b, const float16_t c ) noexcept
	{
		return float16_t(
			std::fma(
				static_cast<double>( static_cast<float>( a ) ),
				static_cast<double>( static_cast<float>( b ) ),
				static_cast<double>( static_cast<float>( c ) )
			)
		);
	}

	/// @brief Returns the smaller of @p a and @p b, treating NaN as missing data per IEEE 754 @c fmin.
	[[nodiscard]] inline float16_t fmin( const float16_t a, const float16_t b ) noexcept
	{
		return float16_t( std::fmin( static_cast<float>( a ), static_cast<float>( b ) ) );
	}

	/// @brief Returns the larger of @p a and @p b, treating NaN as missing data per IEEE 754 @c fmax.
	[[nodiscard]] inline float16_t fmax( const float16_t a, const float16_t b ) noexcept
	{
		return float16_t( std::fmax( static_cast<float>( a ), static_cast<float>( b ) ) );
	}

	inline namespace literals
	{
		inline namespace float16_literals
		{
			/// @brief User-defined literal producing a @c float16_t from a floating-point literal.
			[[nodiscard]] constexpr float16_t operator""_f16( const long double value ) noexcept
			{
				return float16_t( value );
			}

			/// @brief User-defined literal producing a @c float16_t from an integer literal.
			[[nodiscard]] constexpr float16_t operator""_f16( const unsigned long long value ) noexcept
			{
				return float16_t( value );
			}
		}
	}
}

template <>
class std::numeric_limits<mclo::float16_t>
{
	using type = mclo::float16_t;

public:
	static constexpr bool is_specialized = true;
	static constexpr bool is_signed = true;
	static constexpr bool is_integer = false;
	static constexpr bool is_exact = false;
	static constexpr bool has_infinity = true;
	static constexpr bool has_quiet_NaN = true;
	static constexpr bool has_signaling_NaN = true;
	MCLO_DISABLE_WARNINGS( MCLO_WARNING_DEPRECATED )
	static constexpr std::float_denorm_style has_denorm = std::denorm_present;
	static constexpr bool has_denorm_loss = false;
	MCLO_RESTORE_WARNINGS
	static constexpr std::float_round_style round_style = std::round_to_nearest;
	static constexpr bool is_iec559 = true;
	static constexpr bool is_bounded = true;
	static constexpr bool is_modulo = false;
	static constexpr int digits = 11;
	static constexpr int digits10 = 3;
	static constexpr int max_digits10 = 5;
	static constexpr int radix = 2;
	static constexpr int min_exponent = -13;
	static constexpr int min_exponent10 = -4;
	static constexpr int max_exponent = 16;
	static constexpr int max_exponent10 = 4;
	static constexpr bool traps = false;
	static constexpr bool tinyness_before = false;

	[[nodiscard]] static constexpr type min() noexcept
	{
		return mclo::detail::from_float16_bits( 0x0400u );
	}

	[[nodiscard]] static constexpr type lowest() noexcept
	{
		return mclo::detail::from_float16_bits( 0xFBFFu );
	}

	[[nodiscard]] static constexpr type max() noexcept
	{
		return mclo::detail::from_float16_bits( 0x7BFFu );
	}

	[[nodiscard]] static constexpr type epsilon() noexcept
	{
		return mclo::detail::from_float16_bits( 0x1400u );
	}

	[[nodiscard]] static constexpr type round_error() noexcept
	{
		return mclo::detail::from_float16_bits( 0x3800u );
	}

	[[nodiscard]] static constexpr type infinity() noexcept
	{
		return mclo::detail::from_float16_bits( 0x7C00u );
	}

	[[nodiscard]] static constexpr type quiet_NaN() noexcept
	{
		return mclo::detail::from_float16_bits( 0x7E00u );
	}

	[[nodiscard]] static constexpr type signaling_NaN() noexcept
	{
		return mclo::detail::from_float16_bits( 0x7D00u );
	}

	[[nodiscard]] static constexpr type denorm_min() noexcept
	{
		return mclo::detail::from_float16_bits( 0x0001u );
	}
};

template <>
struct std::hash<mclo::float16_t>
{
	[[nodiscard]] std::size_t operator()( const mclo::float16_t value ) const noexcept
	{
		// +0.0 and -0.0 compare equal, so both must produce the same hash value.
		const std::uint16_t raw = mclo::detail::to_float16_bits( value );
		const std::uint16_t bits = raw == 0x8000u ? 0x0000u : raw;
		return std::hash<std::uint16_t>{}( bits );
	}
};

#undef MCLO_DETAIL_HAS_F16C

#endif

#undef MCLO_DETAIL_HAS_STD_FLOAT16
