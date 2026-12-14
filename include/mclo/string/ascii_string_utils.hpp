#pragma once

#include <concepts>
#include <iterator>
#include <memory>
#include <ranges>
#include <type_traits>

namespace mclo
{
	/// @brief True if @p c is a 7-bit ASCII character (0-127).
	[[nodiscard]] constexpr bool is_ascii( const char c ) noexcept
	{
		return static_cast<unsigned char>( c ) <= 127;
	}
	/// @brief True if @p c is a printable ASCII character (space through @c '~').
	[[nodiscard]] constexpr bool is_print( const char c ) noexcept
	{
		return c >= ' ' && c <= '~';
	}
	/// @brief True if @p c is ASCII whitespace (tab, newline, vertical tab, form feed, carriage return, or space).
	[[nodiscard]] constexpr bool is_whitespace( const char c ) noexcept
	{
		return ( c >= '\t' && c <= '\r' ) || c == ' ';
	}
	/// @brief True if @p c is an ASCII punctuation character.
	[[nodiscard]] constexpr bool is_punct( const char c ) noexcept
	{
		return ( c >= '!' && c <= '/' ) || ( c >= ':' && c <= '@' ) || ( c >= '[' && c <= '`' )
			|| ( c >= '{' && c <= '~' );
	}
	/// @brief True if @p c is a decimal digit (@c '0' to @c '9').
	[[nodiscard]] constexpr bool is_digit( const char c ) noexcept
	{
		return c >= '0' && c <= '9';
	}
	/// @brief True if @p c is an uppercase ASCII letter (@c 'A' to @c 'Z').
	[[nodiscard]] constexpr bool is_uppercase_letter( const char c ) noexcept
	{
		return c >= 'A' && c <= 'Z';
	}
	/// @brief True if @p c is a lowercase ASCII letter (@c 'a' to @c 'z').
	[[nodiscard]] constexpr bool is_lowercase_letter( const char c ) noexcept
	{
		return c >= 'a' && c <= 'z';
	}
	/// @brief True if @p c is an ASCII letter of either case.
	[[nodiscard]] constexpr bool is_letter( const char c ) noexcept
	{
		return is_uppercase_letter( c ) || is_lowercase_letter( c );
	}
	/// @brief True if @p c is an ASCII letter or decimal digit.
	[[nodiscard]] constexpr bool is_alphanumeric( const char c ) noexcept
	{
		return is_digit( c ) || is_letter( c );
	}

	/// @brief Returns the uppercase form of @p c, or @p c unchanged if it is not a lowercase ASCII letter.
	[[nodiscard]] constexpr char to_upper( const char c ) noexcept
	{
		if ( is_lowercase_letter( c ) )
		{
			return static_cast<char>( c - ( 'a' - 'A' ) );
		}
		return c;
	}
	/// @brief Returns the lowercase form of @p c, or @p c unchanged if it is not an uppercase ASCII letter.
	[[nodiscard]] constexpr char to_lower( const char c ) noexcept
	{
		if ( is_uppercase_letter( c ) )
		{
			return static_cast<char>( c + ( 'a' - 'A' ) );
		}
		return c;
	}

	namespace detail
	{
		template <typename It>
		concept char_iterator = std::input_iterator<It> && std::convertible_to<std::iter_reference_t<It>, char&>;

		template <typename Range>
		concept char_range =
			std::ranges::input_range<Range> && std::convertible_to<std::ranges::range_reference_t<Range>, char&>;

		void to_upper_simd( char* first, char* const last ) noexcept;
		void to_lower_simd( char* first, char* const last ) noexcept;

		template <char_iterator It, std::sentinel_for<It> Sentinel>
		constexpr void to_upper_scalar( It first, Sentinel last ) noexcept
		{
			while ( first != last )
			{
				char& c = *first++;
				c = to_upper( c );
			}
		}

		template <char_iterator It, std::sentinel_for<It> Sentinel>
		constexpr void to_lower_scalar( It first, Sentinel last ) noexcept
		{
			while ( first != last )
			{
				char& c = *first++;
				c = to_lower( c );
			}
		}
	}

	/// @brief Converts every character in the range [@p first, @p last) to uppercase in place.
	/// @details Uses a SIMD implementation at runtime for contiguous iterators and a scalar one otherwise or during
	/// constant evaluation.
	/// @param first Iterator to the first character.
	/// @param last Sentinel marking the end of the range.
	template <detail::char_iterator It, std::sentinel_for<It> Sentinel>
	constexpr void to_upper( It first, Sentinel last ) noexcept
	{
		if ( first == last )
		{
			return;
		}
		if constexpr ( std::contiguous_iterator<It> && std::sized_sentinel_for<Sentinel, It> )
		{
			if ( !std::is_constant_evaluated() )
			{
				char* const begin_ptr = std::to_address( first );
				detail::to_upper_simd( begin_ptr, begin_ptr + ( last - first ) );
				return;
			}
		}
		detail::to_upper_scalar( first, last );
	}

	/// @brief Converts every character in the range [@p first, @p last) to lowercase in place.
	/// @details Uses a SIMD implementation at runtime for contiguous iterators and a scalar one otherwise or during
	/// constant evaluation.
	/// @param first Iterator to the first character.
	/// @param last Sentinel marking the end of the range.
	template <detail::char_iterator It, std::sentinel_for<It> Sentinel>
	constexpr void to_lower( It first, Sentinel last ) noexcept
	{
		if ( first == last )
		{
			return;
		}
		if constexpr ( std::contiguous_iterator<It> && std::sized_sentinel_for<Sentinel, It> )
		{
			if ( !std::is_constant_evaluated() )
			{
				char* const begin_ptr = std::to_address( first );
				detail::to_lower_simd( begin_ptr, begin_ptr + ( last - first ) );
				return;
			}
		}
		detail::to_lower_scalar( first, last );
	}

	/// @brief Converts every character of @p string to uppercase in place.
	/// @param string The lvalue or borrowed character range to modify.
	template <detail::char_range Range>
		requires( std::is_lvalue_reference_v<Range> || std::ranges::borrowed_range<Range> )
	constexpr void to_upper( Range&& string ) noexcept
	{
		to_upper( std::ranges::begin( string ), std::ranges::end( string ) );
	}

	/// @brief Converts every character of @p string to lowercase in place.
	/// @param string The lvalue or borrowed character range to modify.
	template <detail::char_range Range>
		requires( std::is_lvalue_reference_v<Range> || std::ranges::borrowed_range<Range> )
	constexpr void to_lower( Range&& string ) noexcept
	{
		to_lower( std::ranges::begin( string ), std::ranges::end( string ) );
	}
}
