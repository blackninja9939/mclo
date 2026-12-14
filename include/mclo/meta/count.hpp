#pragma once

#include "mclo/meta/type_list.hpp"

#include <cstddef>
#include <type_traits>

namespace mclo::meta
{
	namespace detail
	{
		template <typename T, typename List>
		struct count_impl;

		template <typename T, typename... Ts>
		struct count_impl<T, type_list<Ts...>>
			: std::integral_constant<
				  std::size_t,
				  ( std::size_t{ 0 } + ... + static_cast<std::size_t>( std::is_same_v<T, Ts> ) )>
		{
		};
	}

	/// @brief The number of times @p T appears in @p List, as a @c std::integral_constant.
	/// @tparam T The type to count.
	/// @tparam List The @ref type_list to search.
	template <typename T, typename List>
	using count = detail::count_impl<T, List>;

	/// @brief The number of times @p T appears in @p List as a @c std::size_t value.
	/// @tparam T The type to count.
	/// @tparam List The @ref type_list to search.
	template <typename T, typename List>
	constexpr std::size_t count_v = count<T, List>::value;
}
