#pragma once

#include <xsimd/xsimd.hpp>

#include <cstdint>

namespace mclo::detail
{
	using char_batch = xsimd::batch<std::int8_t>;

	template <bool Upper>
	[[nodiscard]] inline char_batch convert_case_simd( const char* const ptr ) noexcept
	{
		// SSE has no unsigned byte comparisons, so operate on signed int8_t and shift the target range
		// into [-128, -128 + ('z' - 'a')].
		static constexpr std::int8_t start_char = Upper ? 'a' : 'A';
		static constexpr std::int8_t end_char = Upper ? 'z' : 'Z';

		const char_batch value = char_batch::load_unaligned( reinterpret_cast<const std::int8_t*>( ptr ) );
		const char_batch shifted = value - char_batch( static_cast<std::int8_t>( start_char - 128 ) );

		// 0 = target case letter, -1 = anything else
		const char_batch nomodify =
			xsimd::bitwise_cast( shifted > char_batch( static_cast<std::int8_t>( -128 + end_char - start_char ) ) );

		const char_batch flip = xsimd::bitwise_andnot( char_batch( 0x20 ), nomodify );

		// Mask the XOR-mask so non-matching elements are XORed with 0 instead of 0x20
		return xsimd::bitwise_xor( value, flip );
	}

	[[nodiscard]] inline char_batch to_upper_simd( const char* const ptr ) noexcept
	{
		return convert_case_simd<true>( ptr );
	}

	[[nodiscard]] inline char_batch to_lower_simd( const char* const ptr ) noexcept
	{
		return convert_case_simd<false>( ptr );
	}
}
