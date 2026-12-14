#pragma once

#include "mclo/debug/assert.hpp"
#include "mclo/numeric/saturated_math.hpp"
#include "mclo/platform/warnings.hpp"
#include "mclo/utility/from_underlying.hpp"

#include <compare>
#include <concepts>
#include <cstdint>
#include <functional>
#include <limits>

namespace mclo
{
	/// @brief Represents a Float object as normalized between 0.0 and 1.0 using an Underlying unsigned integer,
	/// saturates input value and arithmetic to maintain normalization invariant
	/// @tparam Float floating_point type to be normalized, only digits that can fit into the Underlying are preserved
	/// in instances of 1 / Underlying::max
	/// @tparam Underlying unsigned_integral type used to store the representation of the normalized value
	/// @tparam Intermediary unsigned_integral type used for multiplication and division to prevent overflow, must be
	/// at least twice as wide as Underlying
	template <std::floating_point Float, standard_unsigned_integral Underlying, standard_unsigned_integral Intermediary>
	class normalized_float
	{
		static_assert(
			sizeof( Intermediary ) >= 2 * sizeof( Underlying ),
			"Intermediary must be at least twice as wide as underlying to fit a multiplication result"
		);

		static constexpr Underlying scale = std::numeric_limits<Underlying>::max();

		[[nodiscard]] static constexpr Float clamp( const Float value ) noexcept
		{
			// Ordered so NaN (which fails > 0.0) cleanly maps to 0.0 instead of triggering UB on integer cast.
			return value > Float( 0.0 ) ? ( value < Float( 1.0 ) ? value : Float( 1.0 ) ) : Float( 0.0 );
		}

	public:
		using underlying_type = Underlying;

		constexpr normalized_float() noexcept = default;

		constexpr normalized_float( from_underlying_t, const underlying_type value ) noexcept
			: m_value( value )
		{
		}

		constexpr normalized_float( const Float value ) noexcept
			: m_value( static_cast<underlying_type>( clamp( value ) * scale ) )
		{
		}

		constexpr normalized_float& operator=( const Float value ) noexcept
		{
			m_value = static_cast<underlying_type>( clamp( value ) * scale );
			return *this;
		}

		constexpr normalized_float& operator=( const normalized_float& other ) noexcept = default;
		constexpr normalized_float( const normalized_float& other ) noexcept = default;

		[[nodiscard]] constexpr operator Float() const noexcept
		{
			return static_cast<Float>( m_value ) / scale;
		}

		[[nodiscard]] constexpr underlying_type underlying() const noexcept
		{
			return m_value;
		}

		[[nodiscard]] constexpr auto operator<=>( const normalized_float& other ) const noexcept = default;

		[[nodiscard]] constexpr friend normalized_float operator+(
			const normalized_float lhs, const normalized_float rhs
		) noexcept
		{
			return { from_underlying, mclo::saturating_add( lhs.m_value, rhs.m_value ) };
		}

		[[nodiscard]] constexpr friend normalized_float operator-(
			const normalized_float lhs, const normalized_float rhs
		) noexcept
		{
			return { from_underlying, mclo::saturating_sub( lhs.m_value, rhs.m_value ) };
		}

		[[nodiscard]] constexpr friend normalized_float operator*(
			const normalized_float lhs, const normalized_float rhs
		) noexcept
		{
			const auto full = static_cast<Intermediary>( lhs.m_value ) * static_cast<Intermediary>( rhs.m_value );
			return { from_underlying, static_cast<Underlying>( full / scale ) };
		}

		[[nodiscard]] constexpr friend normalized_float operator*(
			const normalized_float lhs, const Underlying rhs
		) noexcept
		{
			return { from_underlying, mclo::saturating_mul( lhs.m_value, rhs ) };
		}

		[[nodiscard]] constexpr friend normalized_float operator*(
			const Underlying lhs, const normalized_float rhs
		) noexcept
		{
			return { from_underlying, mclo::saturating_mul( lhs, rhs.m_value ) };
		}

		[[nodiscard]] constexpr friend normalized_float operator/(
			const normalized_float lhs, const normalized_float rhs
		) noexcept
		{
			MCLO_DEBUG_ASSERT( rhs.m_value != 0, "Division by zero" );
			// If lhs > rhs then division will result in a value > 1.0 so we must saturate back
			const auto full =
				static_cast<Intermediary>( lhs.m_value ) * scale / static_cast<Intermediary>( rhs.m_value );
			return { from_underlying, mclo::saturating_cast<Underlying>( full ) };
		}

		[[nodiscard]] constexpr friend normalized_float operator/(
			const normalized_float lhs, const Underlying rhs
		) noexcept
		{
			MCLO_DEBUG_ASSERT( rhs != 0, "Division by zero" );
			// Integer division truncates to zero and always results in a smaller value when rhs is an integer
			// so we do not need to handle any saturation manually
			// Cast is because of integer promotion rules
			return { from_underlying, static_cast<Underlying>( lhs.m_value / rhs ) };
		}

		constexpr normalized_float& operator+=( const normalized_float other ) noexcept
		{
			*this = *this + other;
			return *this;
		}

		constexpr normalized_float& operator-=( const normalized_float other ) noexcept
		{
			*this = *this - other;
			return *this;
		}

		constexpr normalized_float& operator*=( const normalized_float other ) noexcept
		{
			*this = *this * other;
			return *this;
		}

		constexpr normalized_float& operator*=( const Underlying other ) noexcept
		{
			*this = *this * other;
			return *this;
		}

		constexpr normalized_float& operator/=( const normalized_float other ) noexcept
		{
			*this = *this / other;
			return *this;
		}

		constexpr normalized_float& operator/=( const Underlying other ) noexcept
		{
			*this = *this / other;
			return *this;
		}

	private:
		underlying_type m_value = 0;
	};

	using normalized_float8 = normalized_float<float, std::uint8_t, std::uint16_t>;
	using normalized_float16 = normalized_float<double, std::uint16_t, std::uint32_t>;

	inline namespace literals
	{
		inline namespace normalized_float_literals
		{
			[[nodiscard]] constexpr normalized_float8 operator""_nf8( const long double value ) noexcept
			{
				return static_cast<float>( value );
			}

			[[nodiscard]] constexpr normalized_float8 operator""_nf8( const unsigned long long value ) noexcept
			{
				return static_cast<float>( value );
			}

			[[nodiscard]] constexpr normalized_float16 operator""_nf16( const long double value ) noexcept
			{
				return static_cast<double>( value );
			}

			[[nodiscard]] constexpr normalized_float16 operator""_nf16( const unsigned long long value ) noexcept
			{
				return static_cast<double>( value );
			}
		}
	}
}

template <
	std::floating_point Float,
	mclo::standard_unsigned_integral Underlying,
	mclo::standard_unsigned_integral Intermediary>
class std::numeric_limits<mclo::normalized_float<Float, Underlying, Intermediary>>
{
	using type = mclo::normalized_float<Float, Underlying, Intermediary>;
	using underlying_limits = std::numeric_limits<Underlying>;

public:
	static constexpr bool is_specialized = true;
	static constexpr bool is_signed = false;
	static constexpr bool is_integer = false;
	static constexpr bool is_exact = false;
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
	static constexpr bool is_modulo = false;
	static constexpr int digits = underlying_limits::digits;
	static constexpr int digits10 = underlying_limits::digits10;
	static constexpr int max_digits10 = underlying_limits::max_digits10;
	static constexpr int radix = underlying_limits::radix;
	static constexpr int min_exponent = 0;
	static constexpr int min_exponent10 = 0;
	static constexpr int max_exponent = 0;
	static constexpr int max_exponent10 = 0;
	static constexpr bool traps = false;
	static constexpr bool tinyness_before = false;

	static constexpr type min() noexcept
	{
		// Smallest positive value, a single step above zero
		return type( mclo::from_underlying, Underlying( 1 ) );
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
		return type( mclo::from_underlying, Underlying( 1 ) );
	}

	static constexpr type round_error() noexcept
	{
		// Truncation toward zero loses up to one unit in the last place
		return type( mclo::from_underlying, Underlying( 1 ) );
	}

	static constexpr type infinity() noexcept
	{
		return type();
	}

	static constexpr type quiet_NaN() noexcept
	{
		return type();
	}

	static constexpr type signaling_NaN() noexcept
	{
		return type();
	}

	static constexpr type denorm_min() noexcept
	{
		// Subnormals are not supported, so this equals the minimum positive value
		return min();
	}
};

template <
	std::floating_point Float,
	mclo::standard_unsigned_integral Underlying,
	mclo::standard_unsigned_integral Intermediary>
struct std::hash<mclo::normalized_float<Float, Underlying, Intermediary>>
{
	[[nodiscard]] std::size_t operator()(
		const mclo::normalized_float<Float, Underlying, Intermediary> value
	) const noexcept
	{
		return std::hash<Underlying>{}( value.underlying() );
	}
};
