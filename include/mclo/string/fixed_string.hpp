#pragma once

#include "mclo/debug/assert.hpp"

#include <array>
#include <compare>
#include <cstddef>
#include <string_view>

namespace mclo
{
	/// @brief A compile-time fixed-length string of exactly @p N characters, usable as a non-type template parameter.
	/// @details Stores its characters inline in a public @c std::array so it satisfies C++20 structural type
	/// requirements, with the length fixed by the template parameter rather than tracked at runtime. Primarily used to
	/// carry string contents through templates, for example in @ref mclo::meta::type_name_v.
	/// @tparam N The number of characters in the string.
	template <std::size_t N>
	class fixed_string
	{
	public:
		using value_type = char;
		using traits_type = std::char_traits<char>;
		using size_type = std::size_t;

		/// @brief Constructs a zero-filled fixed string of @p N characters.
		constexpr fixed_string() noexcept = default;

		/// @brief Constructs from a string literal, excluding the trailing null terminator.
		/// @param str The string literal to copy.
		constexpr fixed_string( const char ( &str )[ N + 1 ] ) noexcept
		{
			for ( std::size_t i = 0; i < N; ++i )
			{
				m_data[ i ] = str[ i ];
			}
		}

		/// @brief Constructs from @p str, which must be exactly @p N characters long.
		/// @param str The source characters to copy.
		/// @pre @p str must have a size of @p N.
		constexpr explicit fixed_string( const std::string_view str ) noexcept
		{
			MCLO_DEBUG_ASSERT( str.size() == N, "String size does not match fixed string size" );
			for ( std::size_t i = 0; i < N; ++i )
			{
				m_data[ i ] = str[ i ];
			}
		}

		/// @brief Returns the number of characters.
		[[nodiscard]] static constexpr std::size_t size() noexcept
		{
			return N;
		}

		/// @brief Returns @c true if @p N is zero.
		[[nodiscard]] static constexpr bool empty() noexcept
		{
			return N == 0;
		}

		/// @brief Returns a pointer to the stored characters.
		[[nodiscard]] constexpr const char* data() const noexcept
		{
			return m_data.data();
		}

		/// @brief Returns an iterator to the first character.
		[[nodiscard]] constexpr auto begin() const noexcept
		{
			return m_data.begin();
		}

		/// @brief Returns an iterator past the last character.
		[[nodiscard]] constexpr auto end() const noexcept
		{
			return m_data.end();
		}

		/// @brief Converts to a @c std::string_view over the stored characters.
		[[nodiscard]] constexpr operator std::string_view() const noexcept
		{
			return std::string_view( m_data.data(), N );
		}

		/// @brief Compares two fixed strings of the same length for equality.
		[[nodiscard]] constexpr bool operator==( const fixed_string& other ) const noexcept = default;

		/// @brief Lexicographically orders two fixed strings of the same length.
		[[nodiscard]] constexpr auto operator<=>( const fixed_string& other ) const noexcept = default;

		// Public to satisfy C++20 structural type requirements for non-type template parameters.
		std::array<char, N> m_data{};
	};

	template <std::size_t N>
	fixed_string( const char ( & )[ N ] ) -> fixed_string<N - 1>;
}
