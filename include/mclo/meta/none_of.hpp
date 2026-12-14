#pragma once

#include "mclo/meta/type_list.hpp"

#include <type_traits>

namespace mclo::meta
{
	namespace detail
	{
		template <template <typename...> typename Predicate, typename List>
		struct none_of_impl;

		template <template <typename...> typename Predicate, typename... Ts>
		struct none_of_impl<Predicate, type_list<Ts...>> : std::bool_constant<( !Predicate<Ts>::value && ... )>
		{
		};
	}

	/// @brief A @c std::bool_constant that is true if @p Predicate holds for no type in @p List.
	/// @details Vacuously true for an empty list. @p Predicate is applied as @c Predicate<T>::value to each element.
	/// @tparam Predicate A class template whose @c value member gives the result for a single type.
	/// @tparam List The @ref type_list to test.
	template <template <typename...> typename Predicate, typename List>
	using none_of = detail::none_of_impl<Predicate, List>;

	/// @brief True if @p Predicate holds for no type in @p List; see @ref none_of.
	/// @tparam Predicate A class template whose @c value member gives the result for a single type.
	/// @tparam List The @ref type_list to test.
	template <template <typename...> typename Predicate, typename List>
	constexpr bool none_of_v = none_of<Predicate, List>::value;
}
