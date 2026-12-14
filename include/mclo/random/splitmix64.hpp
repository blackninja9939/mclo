#pragma once

#include "mclo/random/seed_mixing.hpp"

#include <cstdint>
#include <limits>

namespace mclo
{
	/// @brief A fast 64-bit pseudo-random number generator based on the SplitMix64 algorithm.
	/// @details SplitMix64 advances a single 64-bit state by a fixed additive constant and applies a finalising
	/// mixing function to each output, making it extremely fast with minimal state. It satisfies the standard
	/// @c UniformRandomBitGenerator requirements and so can be used with the @c <random> distribution utilities.
	/// @note Its primary use is seeding other generators with larger state (such as @c xoshiro256plusplus) from a
	/// single 64-bit seed, since it produces well-distributed output even from poor seeds.
	class splitmix64
	{
		static constexpr std::uint64_t default_seed = 1;
		static constexpr std::uint64_t increment = UINT64_C( 0x9e3779b97f4a7c15 );

	public:
		/// @brief The unsigned integer type produced by the generator.
		using result_type = std::uint64_t;

		/// @brief The smallest value the generator can produce.
		/// @return The minimum value of @c result_type.
		[[nodiscard]] static constexpr result_type min() noexcept
		{
			return std::numeric_limits<result_type>::min();
		}

		/// @brief The largest value the generator can produce.
		/// @return The maximum value of @c result_type.
		[[nodiscard]] static constexpr result_type max() noexcept
		{
			return std::numeric_limits<result_type>::max();
		}

		/// @brief Constructs the generator with the given seed.
		/// @param seed The initial state of the generator.
		constexpr splitmix64( const std::uint64_t seed = default_seed ) noexcept
			: m_state( seed )
		{
		}

		/// @brief Reseeds the generator, resetting its state.
		/// @param seed The new state of the generator.
		constexpr void seed( const std::uint64_t seed = default_seed ) noexcept
		{
			m_state = seed;
		}

		/// @brief Advances the state and returns the next pseudo-random value.
		/// @return The next 64-bit pseudo-random value in the sequence.
		constexpr result_type operator()() noexcept
		{
			m_state += increment;
			return mclo::avalanche_bits( m_state );
		}

		/// @brief Advances the generator past the next @p count values.
		/// @param count The number of values to skip.
		constexpr void discard( const unsigned long long count ) noexcept
		{
			m_state += static_cast<std::uint64_t>( count ) * increment;
		}

		/// @brief Compares two generators for equality.
		/// @param other The generator to compare against.
		/// @return @c true if both generators have identical state and will produce the same sequence.
		[[nodiscard]] constexpr bool operator==( const splitmix64& other ) const noexcept = default;

	private:
		std::uint64_t m_state = default_seed;
	};
}
