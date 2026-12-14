#pragma once

#include <compare>
#include <concepts>
#include <functional>
#include <string_view>
#include <type_traits>

namespace mclo
{
	/// @brief Tag type to indicate that a string view is assumed to be static for the lifetime of the program.
	struct assume_static_t
	{
		explicit assume_static_t() = default;
	};

	/// @brief Tag instance to indicate that a string view is assumed to be static for the lifetime of the program.
	inline constexpr assume_static_t assume_static{};

	/// @brief A string type that can be constructed at compile time from static strings.
	/// @tparam CharT The character type.
	/// @tparam Traits The character traits type.
	/// @details This type is a thin wrapper around std::basic_string_view that allows for guaranteeing that the
	/// lifetime of the string is program wide. It can implicitly be constructed at compile time from string literals
	/// and string views. At run time, the user can explicitly state that a string view is assumed to be static for the
	/// lifetime of the program using the assume_static tag.
	/// @warning It is the user's responsibility to ensure that any string views passed with the assume_static tag are
	/// valid for the lifetime of the program.
	template <typename CharT, typename Traits = std::char_traits<CharT>>
	class basic_static_string
	{
	public:
		/// @brief The underlying @c std::basic_string_view type.
		using view_type = std::basic_string_view<CharT, Traits>;

		using traits_type = typename view_type::traits_type;
		using value_type = typename view_type::value_type;
		using pointer = typename view_type::pointer;
		using const_pointer = typename view_type::const_pointer;
		using reference = typename view_type::reference;
		using const_reference = typename view_type::const_reference;
		using const_iterator = typename view_type::const_iterator;
		using iterator = const_iterator;
		using size_type = typename view_type::size_type;
		using difference_type = typename view_type::difference_type;

		/// @brief Constructs an empty static string.
		constexpr basic_static_string() noexcept = default;

		/// @brief Constructs from a string view, only at compile time so the referenced data is guaranteed static.
		consteval basic_static_string( const view_type str ) noexcept
			: m_str( str )
		{
		}

		/// @brief Constructs from a null-terminated string, only at compile time.
		consteval basic_static_string( const_pointer str ) noexcept
			: m_str( str )
		{
		}

		/// @brief Constructs from a pointer and length, only at compile time.
		consteval basic_static_string( const_pointer str, const size_type len ) noexcept
			: m_str( str, len )
		{
		}

		/// @brief Constructs from a string literal, excluding the trailing null terminator, only at compile time.
		template <size_type N>
		consteval basic_static_string( const value_type ( &str )[ N ] ) noexcept
			: m_str( str, N - 1 )
		{
		}

		/// @brief Constructs from a runtime string view the caller asserts is valid for the program's lifetime.
		/// @param str The view to adopt.
		/// @warning The caller is responsible for ensuring @p str remains valid for the lifetime of the program.
		constexpr basic_static_string( assume_static_t, const view_type str ) noexcept
			: m_str( str )
		{
		}

		/// @brief Returns @c true if the string is empty.
		[[nodiscard]] constexpr bool empty() const noexcept
		{
			return m_str.empty();
		}

		/// @brief Returns the number of characters.
		[[nodiscard]] constexpr size_type size() const noexcept
		{
			return m_str.size();
		}

		/// @brief Returns a pointer to the character data.
		[[nodiscard]] constexpr const_pointer data() const noexcept
		{
			return m_str.data();
		}

		/// @brief Returns an iterator to the first character.
		[[nodiscard]] constexpr const_iterator begin() const noexcept
		{
			return m_str.begin();
		}

		/// @brief Returns an iterator past the last character.
		[[nodiscard]] constexpr const_iterator end() const noexcept
		{
			return m_str.end();
		}

		/// @brief Returns an iterator to the first character.
		[[nodiscard]] constexpr const_iterator cbegin() const noexcept
		{
			return m_str.cbegin();
		}

		/// @brief Returns an iterator past the last character.
		[[nodiscard]] constexpr const_iterator cend() const noexcept
		{
			return m_str.cend();
		}

		/// @brief Converts to the underlying string view.
		[[nodiscard]] constexpr operator view_type() const noexcept
		{
			return m_str;
		}

		/// @brief Formatting hook for @c {fmt} yielding the underlying view.
		friend const view_type& format_as( const basic_static_string& str ) noexcept
		{
			return str.m_str;
		}

		/// @brief Compares two static strings for equality by their contents.
		[[nodiscard]] constexpr bool operator==( const basic_static_string& rhs ) const noexcept = default;

		/// @brief Compares two static strings by their contents.
		[[nodiscard]] constexpr auto operator<=>( const basic_static_string& rhs ) const noexcept = default;

		/// @brief Compares a static string against a string-like value for equality.
		template <typename String>
			requires(
				!std::same_as<std::remove_cvref_t<String>, basic_static_string>
				&& std::convertible_to<const String&, view_type>
			)
		[[nodiscard]] friend constexpr bool operator==( const basic_static_string& lhs, const String& rhs ) noexcept
		{
			return lhs.m_str == view_type( rhs );
		}

		/// @brief Lexicographically orders a static string against a string-like value.
		template <typename String>
			requires(
				!std::same_as<std::remove_cvref_t<String>, basic_static_string>
				&& std::convertible_to<const String&, view_type>
			)
		[[nodiscard]] friend constexpr auto operator<=>( const basic_static_string& lhs, const String& rhs ) noexcept
		{
			return lhs.m_str <=> view_type( rhs );
		}

	private:
		view_type m_str;
	};

	/// @brief A @ref basic_static_string of @c char.
	using static_string = basic_static_string<char>;
	/// @brief A @ref basic_static_string of @c wchar_t.
	using static_wstring = basic_static_string<wchar_t>;
	/// @brief A @ref basic_static_string of @c char8_t.
	using static_u8string = basic_static_string<char8_t>;
	/// @brief A @ref basic_static_string of @c char16_t.
	using static_u16string = basic_static_string<char16_t>;
	/// @brief A @ref basic_static_string of @c char32_t.
	using static_u32string = basic_static_string<char32_t>;
}

template <typename CharT, typename Traits>
struct std::hash<mclo::basic_static_string<CharT, Traits>>
{
	using view_type = typename mclo::basic_static_string<CharT, Traits>::view_type;

	[[nodiscard]] std::size_t operator()( const mclo::basic_static_string<CharT, Traits>& str ) const noexcept
	{
		return std::hash<view_type>{}( static_cast<view_type>( str ) );
	}
};
