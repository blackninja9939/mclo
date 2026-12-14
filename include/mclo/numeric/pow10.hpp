#pragma once

#include "mclo/debug/assert.hpp"

#include <cstddef>
#include <cstdint>

namespace mclo
{
	namespace detail
	{
		// More than this overflows std::size_t max
		inline constexpr std::size_t pow10s[] = {
			1u,
			10u,
			100u,
			1000u,
			10000u,
			100000u,
			1000000u,
			10000000u,
			100000000u,
			1000000000u,
#if SIZE_MAX > UINT32_MAX
			10000000000ull,
			100000000000ull,
			1000000000000ull,
			10000000000000ull,
			100000000000000ull,
			1000000000000000ull,
			10000000000000000ull,
			100000000000000000ull,
			1000000000000000000ull,
			10000000000000000000ull,
#endif
		};

		// To avoid including it via iterator and other large headers
		template <typename T, std::size_t N>
		[[nodiscard]] constexpr std::size_t size( const T ( & )[ N ] ) noexcept
		{
			return N;
		}
	}

	/// @brief Computes ten raised to the given exponent.
	/// @param exponent The exponent to raise ten to.
	/// @return The value @c 10^exponent.
	/// @pre @p exponent must be small enough that @c 10^exponent fits in a @c std::size_t.
	[[nodiscard]] constexpr std::size_t pow10( const std::uint8_t exponent ) noexcept
	{
		MCLO_DEBUG_ASSERT( exponent < detail::size( detail::pow10s ), "Result would overflow std::size_t" );
		return detail::pow10s[ exponent ];
	}
}
