#pragma once

#include "mclo/container/span.hpp"
#include "mclo/debug/assert.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace mclo
{
	/// @brief Checks if a character is a valid hexadecimal digit (0-9, a-f, A-F).
	/// @param c The character to check.
	/// @return @c true if the character is a hexadecimal digit, @c false otherwise.
	[[nodiscard]] constexpr bool is_hex( const char c ) noexcept
	{
		const std::uint32_t x = static_cast<std::uint32_t>( c );
		const std::uint32_t a = ( x - '0' ) <= 9;
		const std::uint32_t b = ( ( x | 32 ) - 'a' ) <= 5;
		return ( a | b ) != 0;
	}

	/// @brief Converts a hexadecimal character to its corresponding 4-bit integer value.
	/// @param c The hexadecimal character to convert (0-9, a-f, A-F).
	/// @return The integer value of the hexadecimal character (0-15).
	/// @pre @p c must be a valid hexadecimal digit. The behavior is undefined for invalid input.
	[[nodiscard]] constexpr std::uint8_t from_hex( const char c ) noexcept
	{
		MCLO_DEBUG_ASSERT( is_hex( c ), "Character is not a valid hexadecimal digit" );
		return static_cast<std::uint8_t>( ( c & 0xf ) + ( c >> 6 ) * 9 );
	}

	/// @brief Converts the low 4 bits of @p value to their corresponding lowercase hexadecimal character.
	/// @param value The byte whose low nibble (@c value & 0x0F) is converted.
	/// @return The hexadecimal character corresponding to the low nibble ('0'-'9', 'a'-'f').
	[[nodiscard]] constexpr char to_hex( const std::uint8_t value ) noexcept
	{
		return "0123456789abcdef"[ value & 0x0F ];
	}

	/// @brief Converts the low 4 bits of @p value to their corresponding uppercase hexadecimal character.
	/// @param value The byte whose low nibble (@c value & 0x0F) is converted.
	/// @return The uppercase hexadecimal character corresponding to the low nibble ('0'-'9', 'A'-'F').
	[[nodiscard]] constexpr char to_hex_upper( const std::uint8_t value ) noexcept
	{
		return "0123456789ABCDEF"[ value & 0x0F ];
	}

	/// @brief Decodes a hex string into bytes.
	/// @param input The hex string to decode. Each pair of characters is decoded into one byte.
	/// @param output The destination buffer for the decoded bytes.
	/// @pre @p input must contain only valid hexadecimal characters and have an even length.
	/// @pre @p output must have a size of at least @p input size / 2.
	constexpr void from_hex( const std::string_view input, const mclo::span<std::uint8_t> output ) noexcept
	{
		MCLO_DEBUG_ASSERT( input.size() % 2 == 0, "Hex string must have an even length" );
		MCLO_DEBUG_ASSERT( output.size() >= input.size() / 2, "Output buffer too small for hex decoding" );
		for ( std::size_t i = 0; i < input.size(); i += 2 )
		{
			output[ i / 2 ] = static_cast<std::uint8_t>( ( from_hex( input[ i ] ) << 4 ) | from_hex( input[ i + 1 ] ) );
		}
	}

	/// @brief Converts a span of bytes to their lowercase hexadecimal representation.
	/// @param input The bytes to convert.
	/// @param output The destination buffer for the hexadecimal characters.
	/// @pre @p output must have a size of at least @p input size * 2.
	constexpr void to_hex( const mclo::span<const std::uint8_t> input, const mclo::span<char> output ) noexcept
	{
		MCLO_DEBUG_ASSERT( output.size() >= input.size() * 2, "Output buffer too small for hex conversion" );
		for ( std::size_t i = 0; i < input.size(); ++i )
		{
			output[ i * 2 ] = to_hex( input[ i ] >> 4 );
			output[ i * 2 + 1 ] = to_hex( input[ i ] );
		}
	}

	/// @brief Converts a span of bytes to their uppercase hexadecimal representation.
	/// @param input The bytes to convert.
	/// @param output The destination buffer for the hexadecimal characters.
	/// @pre @p output must have a size of at least @p input size * 2.
	constexpr void to_hex_upper( const mclo::span<const std::uint8_t> input, const mclo::span<char> output ) noexcept
	{
		MCLO_DEBUG_ASSERT( output.size() >= input.size() * 2, "Output buffer too small for hex conversion" );
		for ( std::size_t i = 0; i < input.size(); ++i )
		{
			output[ i * 2 ] = to_hex_upper( input[ i ] >> 4 );
			output[ i * 2 + 1 ] = to_hex_upper( input[ i ] );
		}
	}

	/// @brief Converts a span of bytes to a lowercase hexadecimal string.
	/// @param input The bytes to convert.
	/// @return A string containing the lowercase hexadecimal representation of the input bytes.
	[[nodiscard]] constexpr std::string to_hex( const mclo::span<const std::uint8_t> input )
	{
		std::string result( input.size() * 2, '\0' );
		to_hex( input, result );
		return result;
	}

	/// @brief Converts a span of bytes to an uppercase hexadecimal string.
	/// @param input The bytes to convert.
	/// @return A string containing the uppercase hexadecimal representation of the input bytes.
	[[nodiscard]] constexpr std::string to_hex_upper( const mclo::span<const std::uint8_t> input )
	{
		std::string result( input.size() * 2, '\0' );
		to_hex_upper( input, result );
		return result;
	}
}
