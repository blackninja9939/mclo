#pragma once

#include "mclo/random/splitmix64.hpp"

#include <array>
#include <bit>
#include <cstdint>
#include <limits>

namespace mclo
{
	/// @brief A fast 64-bit pseudo-random number generator based on the xoshiro256++ algorithm.
	/// @details xoshiro256++ maintains 256 bits of state and combines bit shifts, rotations and XORs to produce
	/// high-quality 64-bit output with a period of 2^256 - 1. It satisfies the standard @c UniformRandomBitGenerator
	/// requirements and so can be used with the @c <random> distribution utilities. It is well suited as a general
	/// purpose generator where speed and statistical quality matter but cryptographic security does not.
	/// @note The state is seeded by expanding the given 64-bit seed with @c splitmix64 to ensure good distribution.
	/// @see splitmix64
	/// @warning Not cryptographically secure; do not use for security-sensitive purposes.
	class xoshiro256plusplus
	{
		static constexpr std::uint64_t default_seed = 1;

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
		/// @param seed The seed used to initialise the 256-bit state.
		constexpr xoshiro256plusplus( const std::uint64_t seed = default_seed ) noexcept
		{
			this->seed( seed );
		}

		/// @brief Reseeds the generator, resetting its state.
		/// @param seed The seed used to re-initialise the 256-bit state.
		constexpr void seed( const std::uint64_t seed = default_seed ) noexcept
		{
			splitmix64 splitmix( seed );
			for ( std::uint64_t& value : m_state )
			{
				value = splitmix();
			}
		}

		/// @brief Advances the state and returns the next pseudo-random value.
		/// @return The next 64-bit pseudo-random value in the sequence.
		constexpr result_type operator()() noexcept
		{
			const result_type result = std::rotl( m_state[ 0 ] + m_state[ 3 ], 23 ) + m_state[ 0 ];

			const result_type t = m_state[ 1 ] << 17;

			m_state[ 2 ] ^= m_state[ 0 ];
			m_state[ 3 ] ^= m_state[ 1 ];
			m_state[ 1 ] ^= m_state[ 2 ];
			m_state[ 0 ] ^= m_state[ 3 ];

			m_state[ 2 ] ^= t;

			m_state[ 3 ] = std::rotl( m_state[ 3 ], 45 );

			return result;
		}

		/// @brief Advances the generator past the next @p count values.
		/// @param count The number of values to skip.
		constexpr void discard( unsigned long long count ) noexcept
		{
			while ( count-- )
			{
				( void )operator()();
			}
		}

		/// @brief Advances the state by 2^128 calls to @c operator().
		/// @details Equivalent to 2^128 calls to @c operator(); it can be used to generate 2^128 non-overlapping
		/// subsequences for parallel computations.
		constexpr void jump() noexcept
		{
			apply_jump( jump_table );
		}

		/// @brief Advances the state by 2^192 calls to @c operator().
		/// @details Equivalent to 2^192 calls to @c operator(); it can be used to generate 2^64 starting points,
		/// from each of which @c jump() will generate 2^64 non-overlapping subsequences for parallel distributed
		/// computations.
		constexpr void long_jump() noexcept
		{
			apply_jump( long_jump_table );
		}

		/// @brief Compares two generators for equality.
		/// @param other The generator to compare against.
		/// @return @c true if both generators have identical state and will produce the same sequence.
		[[nodiscard]] constexpr bool operator==( const xoshiro256plusplus& other ) const noexcept = default;

	private:
		static constexpr std::array<std::uint64_t, 4> jump_table = {
			UINT64_C( 0x180ec6d33cfd0aba ),
			UINT64_C( 0xd5a61266f0c9392c ),
			UINT64_C( 0xa9582618e03fc9aa ),
			UINT64_C( 0x39abdc4529b1661c ),
		};

		static constexpr std::array<std::uint64_t, 4> long_jump_table = {
			UINT64_C( 0x76e15d3efefdcbbf ),
			UINT64_C( 0xc5004e441c522fb3 ),
			UINT64_C( 0x77710069854ee241 ),
			UINT64_C( 0x39109bb02acbe635 ),
		};

		constexpr void apply_jump( const std::array<std::uint64_t, 4>& table ) noexcept
		{
			std::array<std::uint64_t, 4> next{};
			for ( const std::uint64_t jump_word : table )
			{
				for ( int bit = 0; bit < 64; ++bit )
				{
					if ( ( jump_word & ( UINT64_C( 1 ) << bit ) ) != 0 )
					{
						next[ 0 ] ^= m_state[ 0 ];
						next[ 1 ] ^= m_state[ 1 ];
						next[ 2 ] ^= m_state[ 2 ];
						next[ 3 ] ^= m_state[ 3 ];
					}
					( void )operator()();
				}
			}
			m_state = next;
		}

		std::array<std::uint64_t, 4> m_state{};
	};
}
