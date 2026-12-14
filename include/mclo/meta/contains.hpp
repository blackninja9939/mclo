#pragma once

#include "mclo/meta/type_list.hpp"

#include <type_traits>

namespace mclo::meta
{
	namespace detail
	{
		template <typename T, typename List>
		struct contains_impl;

		template <typename T, typename... Ts>
		struct contains_impl<T, type_list<Ts...>> : std::bool_constant<( std::is_same_v<T, Ts> || ... )>
		{
		};
	}

	/// @brief A @c std::bool_constant that is true if @p T appears at least once in @p List.
	/// @details False for an empty list.
	/// @tparam T The type to search for.
	/// @tparam List The @ref type_list to search.
	template <typename T, typename List>
	using contains = detail::contains_impl<T, List>;

	/// @brief True if @p T appears at least once in @p List; see @ref contains.
	/// @tparam T The type to search for.
	/// @tparam List The @ref type_list to search.
	template <typename T, typename List>
	constexpr bool contains_v = contains<T, List>::value;
}
