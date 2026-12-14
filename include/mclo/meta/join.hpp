#pragma once

#include "mclo/meta/type_list.hpp"

namespace mclo::meta
{
	namespace detail
	{
		template <typename... Lists>
		struct join_impl;

		template <>
		struct join_impl<>
		{
			using type = type_list<>;
		};

		template <typename... Ts>
		struct join_impl<type_list<Ts...>>
		{
			using type = type_list<Ts...>;
		};

		template <typename... T1, typename... T2>
		struct join_impl<type_list<T1...>, type_list<T2...>>
		{
			using type = type_list<T1..., T2...>;
		};

		template <typename... T1, typename... T2, typename... T3>
		struct join_impl<type_list<T1...>, type_list<T2...>, type_list<T3...>>
		{
			using type = type_list<T1..., T2..., T3...>;
		};

		template <typename... T1, typename... T2, typename... T3, typename... T4>
		struct join_impl<type_list<T1...>, type_list<T2...>, type_list<T3...>, type_list<T4...>>
		{
			using type = type_list<T1..., T2..., T3..., T4...>;
		};

		template <typename... T1, typename... T2, typename... T3, typename... T4, typename... Rest>
		struct join_impl<type_list<T1...>, type_list<T2...>, type_list<T3...>, type_list<T4...>, Rest...>
		{
			using type =
				typename join_impl<type_list<T1..., T2..., T3..., T4...>, typename join_impl<Rest...>::type>::type;
		};

		template <
			typename... T1,
			typename... T2,
			typename... T3,
			typename... T4,
			typename... T5,
			typename... T6,
			typename... T7,
			typename... T8,
			typename... Rest>
		struct join_impl<
			type_list<T1...>,
			type_list<T2...>,
			type_list<T3...>,
			type_list<T4...>,
			type_list<T5...>,
			type_list<T6...>,
			type_list<T7...>,
			type_list<T8...>,
			Rest...>
		{
			using type = typename join_impl<
				type_list<T1..., T2..., T3..., T4..., T5..., T6..., T7..., T8...>,
				typename join_impl<Rest...>::type>::type;
		};
	}

	/// @brief A single @ref type_list concatenating the elements of all the given @ref type_list arguments in order.
	/// @details Joining no lists yields an empty @ref type_list.
	/// @tparam Lists The @ref type_list specializations to concatenate.
	template <typename... Lists>
	using join = typename detail::join_impl<Lists...>::type;
}
