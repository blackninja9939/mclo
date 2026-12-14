#pragma once

#include "mclo/meta/join.hpp"
#include "mclo/meta/type_list.hpp"

#include <cstddef>
#include <type_traits>

namespace mclo::meta
{
	namespace detail
	{
		template <std::size_t Amount, typename List>
		struct repeat_impl;

		template <typename... Ts>
		struct repeat_impl<0, type_list<Ts...>>
		{
			using type = type_list<>;
		};

		template <typename... Ts>
		struct repeat_impl<1, type_list<Ts...>>
		{
			using type = type_list<Ts...>;
		};

		template <std::size_t Amount, typename... Ts>
		struct repeat_impl<Amount, type_list<Ts...>>
		{
			using half = typename repeat_impl<Amount / 2, type_list<Ts...>>::type;
			using type = std::conditional_t<( Amount % 2 == 0 ), join<half, half>, join<half, half, type_list<Ts...>>>;
		};
	}

	/// @brief A @ref type_list formed by concatenating @p List with itself @p Amount times.
	/// @details An @p Amount of zero yields an empty @ref type_list.
	/// @tparam Amount The number of times to repeat @p List.
	/// @tparam List The @ref type_list to repeat.
	template <std::size_t Amount, typename List>
	using repeat = typename detail::repeat_impl<Amount, List>::type;
}
