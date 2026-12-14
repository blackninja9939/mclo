#pragma once

#include "mclo/debug/assert.hpp"
#include "mclo/numeric/standard_integer_type.hpp"
#include "mclo/string/charconv.hpp"
#include "mclo/string/string_view_type.hpp"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace mclo
{
	namespace detail
	{
		template <typename String, typename... Ts>
			requires( std::same_as<string_view_t<String>, Ts> && ... )
		constexpr void append_strings( String& out, const Ts&... strings )
		{
			const std::size_t size = ( strings.size() + ... );
			out.reserve( out.size() + size );
			( out.append( strings ), ... );
		}

		template <charconv_numeric T>
		struct number_converter
		{
			number_converter( const T value ) noexcept
			{
				const std::string_view formatted = mclo::to_string( m_buffer, value );
				MCLO_DEBUG_ASSERT( !formatted.empty(), "Buffer too small to format numeric value" );
				m_size = static_cast<std::uint8_t>( formatted.size() );
			}

			[[nodiscard]] operator std::string_view() const noexcept
			{
				return std::string_view{ m_buffer, m_size };
			}

			char m_buffer[ 64 ];
			std::uint8_t m_size = 0;
		};

		// Do not format plain characters as numbers
		template <typename ViewType>
		struct char_converter
		{
			[[nodiscard]] constexpr operator ViewType() const noexcept
			{
				return ViewType{ &m_char, 1 };
			}

			typename ViewType::value_type m_char;
		};

		template <typename ViewType, std::convertible_to<ViewType> T>
		constexpr T&& convert_string( T&& arg ) noexcept
		{
			return std::forward<T>( arg );
		}

		template <typename ViewType, charconv_numeric T>
			requires( std::same_as<ViewType, std::string_view> )
		number_converter<T> convert_string( const T arg ) noexcept
		{
			return { arg };
		}

		template <typename ViewType>
		constexpr char_converter<ViewType> convert_string( const typename ViewType::value_type arg ) noexcept
		{
			return { arg };
		}
	}

	/// @brief Appends a single argument to @p out, converting it to text if it is not already a string.
	/// @details Standard integer and floating-point values are formatted via @ref to_string (for narrow strings) and a
	/// character matching @p String's character type is appended as a single character; string-like arguments are
	/// appended directly.
	/// @param out The string to append to.
	/// @param arg The value to append.
	template <typename String, typename T>
	constexpr void append_string( String& out, T&& arg )
	{
		using view_type = string_view_t<String>;
		// Optimize for a single object we append without additional reserve call
		out.append( view_type( detail::convert_string<view_type>( std::forward<T>( arg ) ) ) );
	}

	/// @brief Appends several arguments to @p out in one call, reserving capacity up front.
	/// @details Each argument is converted as in the single-argument overload. Standard integer and floating-point
	/// values are formatted (for narrow strings) and single characters are appended directly.
	/// @param out The string to append to.
	/// @param args The values to append, in order.
	/// @pre None of @p args may alias storage owned by @p out.
	template <typename String, typename... Ts>
		requires( sizeof...( Ts ) > 1 )
	constexpr void append_string( String& out, Ts&&... args )
	{
		using view_type = string_view_t<String>;
		detail::append_strings( out, view_type( detail::convert_string<view_type>( std::forward<Ts>( args ) ) )... );
	}

	/// @brief Builds and returns a new string from the concatenation of @p args.
	/// @details Each argument is converted as by @ref append_string; returns an empty @p String when called with no
	/// arguments.
	/// @tparam String The string type to construct.
	/// @param args The values to concatenate, in order.
	/// @return A @p String containing all the arguments joined together.
	template <typename String = std::string, typename... Ts>
	[[nodiscard]] constexpr String concat_string( Ts&&... args )
	{
		String str;
		if constexpr ( sizeof...( Ts ) > 0 )
		{
			append_string( str, std::forward<Ts>( args )... );
		}
		return str;
	}
}
