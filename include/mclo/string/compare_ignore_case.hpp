#pragma once

#include "mclo/platform/cpp_feature_compat.hpp"
#include "mclo/string/ascii_string_utils.hpp"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <string_view>

namespace mclo
{
	namespace detail
	{
		[[nodiscard]] int compare_ignore_case_simd( const char* lhs, const char* rhs, std::size_t size ) noexcept;

		[[nodiscard]] constexpr int compare_ignore_case_scalar(
			const char* lhs, const char* rhs, std::size_t size
		) noexcept
		{
			while ( size-- > 0 )
			{
				const unsigned char lhs_char = static_cast<unsigned char>( to_lower( *lhs++ ) );
				const unsigned char rhs_char = static_cast<unsigned char>( to_lower( *rhs++ ) );
				const int result = static_cast<int>( lhs_char ) - static_cast<int>( rhs_char );
				if ( result != 0 )
				{
					return result;
				}
			}
			return 0;
		}

		[[nodiscard]] constexpr int compare_ignore_case( const char* lhs, const char* rhs, std::size_t size ) noexcept
		{
			if ( std::is_constant_evaluated() )
			{
				return compare_ignore_case_scalar( lhs, rhs, size );
			}
			else
			{
				return compare_ignore_case_simd( lhs, rhs, size );
			}
		}
	}

	/// @brief Compares two strings lexicographically, ignoring ASCII case.
	/// @details Uses a SIMD implementation at runtime and a scalar one during constant evaluation. Only ASCII letters
	/// are case-folded to lowercase, and bytes are compared as @c unsigned @c char to match @c std::string_view.
	/// @param lhs The first string.
	/// @param rhs The second string.
	/// @return A negative value if @p lhs orders before @p rhs, zero if they are case-insensitively equal, or a
	/// positive value otherwise.
	[[nodiscard]] constexpr int compare_ignore_case( const std::string_view lhs, const std::string_view rhs ) noexcept
	{
		const std::size_t lhs_size = lhs.size();
		const std::size_t rhs_size = rhs.size();

		const int result = detail::compare_ignore_case( lhs.data(), rhs.data(), std::min( lhs_size, rhs_size ) );
		if ( result != 0 )
		{
			return result;
		}

		if ( lhs_size < rhs_size )
		{
			return -1;
		}
		if ( lhs_size > rhs_size )
		{
			return 1;
		}
		return 0;
	}

	/// @brief Compares two strings for equality, ignoring ASCII case.
	/// @details Checks the sizes first and only performs a character comparison when they match. Uses a SIMD
	/// implementation at runtime and a scalar one during constant evaluation. Only ASCII letters are case-folded.
	/// @param lhs The first string.
	/// @param rhs The second string.
	/// @return @c true if the strings are case-insensitively equal, otherwise @c false.
	[[nodiscard]] constexpr bool equal_ignore_case( const std::string_view lhs, const std::string_view rhs ) noexcept
	{
		const std::size_t size = lhs.size();
		if ( size != rhs.size() )
		{
			return false;
		}
		return detail::compare_ignore_case( lhs.data(), rhs.data(), size ) == 0;
	}

	namespace detail
	{
		template <typename BaseOp>
		struct string_compare_ignore_case_t
		{
			using is_transparent = void;

			[[nodiscard]] MCLO_STATIC_CALL_OPERATOR constexpr bool operator()(
				const std::string_view lhs, const std::string_view rhs
			) MCLO_CONST_CALL_OPERATOR noexcept
			{
				return BaseOp{}( mclo::compare_ignore_case( lhs, rhs ), 0 );
			}
		};

		template <bool Equal>
		struct string_equal_ignore_case_t
		{
			using is_transparent = void;

			[[nodiscard]] MCLO_STATIC_CALL_OPERATOR constexpr bool operator()(
				const std::string_view lhs, const std::string_view rhs
			) MCLO_CONST_CALL_OPERATOR noexcept
			{
				return mclo::equal_ignore_case( lhs, rhs ) == Equal;
			}
		};
	}

	/// @brief Transparent functor comparing strings for case-insensitive equality. See @ref equal_ignore_case.
	using string_equal_to_ignore_case = detail::string_equal_ignore_case_t<true>;
	/// @brief Transparent functor comparing strings for case-insensitive inequality. See @ref equal_ignore_case.
	using string_not_equal_to_ignore_case = detail::string_equal_ignore_case_t<false>;
	/// @brief Transparent functor for a case-insensitive less-than ordering of strings. See @ref compare_ignore_case.
	using string_less_ignore_case = detail::string_compare_ignore_case_t<std::less<>>;
	/// @brief Transparent functor for a case-insensitive greater-than ordering of strings. See @ref
	/// compare_ignore_case.
	using string_greater_ignore_case = detail::string_compare_ignore_case_t<std::greater<>>;
	/// @brief Transparent functor for a case-insensitive less-or-equal ordering of strings. See @ref
	/// compare_ignore_case.
	using string_less_equal_ignore_case = detail::string_compare_ignore_case_t<std::less_equal<>>;
	/// @brief Transparent functor for a case-insensitive greater-or-equal ordering. See @ref compare_ignore_case.
	using string_greater_equal_ignore_case = detail::string_compare_ignore_case_t<std::greater_equal<>>;
}
