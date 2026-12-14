#pragma once

#include "mclo/debug/assert.hpp"
#include "mclo/string/hex_convert.hpp"
#include "mclo/utility/constexpr_hash.hpp"

#include <array>
#include <bit>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <random>
#include <string>
#include <string_view>

namespace mclo
{
	namespace detail
	{
		// Character start offset in the 36-char canonical representation for each of the 16 output bytes.
		inline constexpr std::array<std::uint8_t, 16> uuid_hex_offsets{
			0, 2, 4, 6, 9, 11, 14, 16, 19, 21, 24, 26, 28, 30, 32, 34
		};

		constexpr std::optional<std::array<std::byte, 16>> try_parse_uuid_from_string(
			const std::string_view str
		) noexcept
		{
			if ( str.size() != 36 )
			{
				return std::nullopt;
			}
			if ( str[ 8 ] != '-' || str[ 13 ] != '-' || str[ 18 ] != '-' || str[ 23 ] != '-' )
			{
				return std::nullopt;
			}

			std::array<std::byte, 16> bytes{};
			for ( std::size_t i = 0; i < 16; ++i )
			{
				const std::size_t pos = uuid_hex_offsets[ i ];
				const char high = str[ pos ];
				const char low = str[ pos + 1 ];
				if ( !is_hex( high ) || !is_hex( low ) )
				{
					return std::nullopt;
				}
				bytes[ i ] = static_cast<std::byte>( ( from_hex( high ) << 4 ) | from_hex( low ) );
			}

			return bytes;
		}

		constexpr std::array<std::byte, 16> parse_uuid_from_string( const std::string_view str ) noexcept
		{
			auto result = try_parse_uuid_from_string( str );
			MCLO_ASSERT( result.has_value(), "Invalid UUID string", str );
			return *result;
		}
	}

	/// @brief A universally unique identifier (UUID) following RFC 4122.
	/// @details The struct itself is version-agnostic and can store any UUID. Can be constructed from
	/// raw bytes, parsed from a string in the standard "xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx" format,
	/// or generated randomly as a version 4 UUID via the generate overloads.
	struct uuid
	{
		/// @brief Constructs a nil UUID with all bytes set to zero.
		constexpr uuid() noexcept = default;

		/// @brief Constructs a UUID from a raw 16-byte array.
		/// @param bytes The 16 bytes of the UUID in network byte order.
		constexpr uuid( const std::array<std::byte, 16>& bytes ) noexcept
			: bytes( bytes )
		{
		}

		/// @brief Parses a UUID from its string representation.
		/// @param str A 36-character string in the format "xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx".
		/// @pre @p str must be a valid UUID string.
		// clang-format off
		constexpr uuid( const std::string_view str ) noexcept
			: uuid( detail::parse_uuid_from_string( str ) )
		{
		}
		// clang-format on

		/// @brief The 16 bytes of the UUID.
		std::array<std::byte, 16> bytes{};

		/// @brief Defaulted three-way comparison operator.
		[[nodiscard]] constexpr auto operator<=>( const uuid& other ) const noexcept = default;

		/// @brief Converts the UUID to its string representation.
		/// @return A 36-character string in the format "xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx".
		[[nodiscard]] std::string to_string() const;

		/// @brief Attempts to parse a UUID from a string.
		/// @param str The string to parse.
		/// @return The parsed UUID, or @c std::nullopt if the string is not a valid UUID.
		[[nodiscard]] static constexpr std::optional<uuid> try_parse( const std::string_view str ) noexcept
		{
			auto result = detail::try_parse_uuid_from_string( str );
			if ( !result )
			{
				return std::nullopt;
			}
			return uuid{ *result };
		}

		/// @brief Generates a random version 4 UUID using a caller-provided random engine.
		/// @tparam Generator A type satisfying @c std::uniform_random_bit_generator.
		/// @param generator The random engine to draw bits from.
		/// @return A new UUID with version 4 and RFC 4122 variant bits set.
		template <std::uniform_random_bit_generator Generator>
		[[nodiscard]] static uuid generate( Generator& generator )
		{
			std::uniform_int_distribution<std::uint64_t> distribution;
			const std::array<std::uint64_t, 2> words{ distribution( generator ), distribution( generator ) };

			uuid new_uuid{ std::bit_cast<std::array<std::byte, 16>>( words ) };
			// Set the version to 4 aka random UUID
			new_uuid.bytes[ 6 ] = ( new_uuid.bytes[ 6 ] & std::byte{ 0x0F } ) | std::byte{ 0x40 };
			// Set the variant to RFC 4122
			new_uuid.bytes[ 8 ] = ( new_uuid.bytes[ 8 ] & std::byte{ 0x3F } ) | std::byte{ 0x80 };
			return new_uuid;
		}

		/// @brief Generates a random version 4 UUID using @c std::random_device.
		/// @return A new UUID with version 4 and RFC 4122 variant bits set.
		[[nodiscard]] static uuid generate()
		{
			std::random_device rd;
			return generate( rd );
		}
	};

	/// @brief Formats a UUID as its string representation for use with @c {fmt}.
	/// @param u The UUID to format.
	/// @return The string representation of @p u.
	[[nodiscard]] std::string format_as( const uuid& u );
}

template <>
struct std::hash<mclo::uuid>
{
	[[nodiscard]] std::size_t operator()( const mclo::uuid& value ) const noexcept
	{
		return mclo::constexpr_hash( value.bytes.data(), value.bytes.size(), 0, []( const std::byte b ) noexcept {
			return std::to_integer<std::size_t>( b );
		} );
	}
};
