#pragma once

#include "mclo/meta/nth_type.hpp"
#include "mclo/meta/type_list.hpp"

#include <cstddef>
#include <utility>

namespace mclo::meta
{
	namespace detail
	{
		template <typename List>
		struct pop_last_impl;

		template <typename Head, typename... Ts>
		struct pop_last_impl<type_list<Head, Ts...>>
		{
			using List = type_list<Head, Ts...>;

			template <std::size_t... Indices>
			static type_list<mclo::meta::nth<Indices, List>...> extract( std::index_sequence<Indices...> );

			using type = decltype( extract( std::make_index_sequence<sizeof...( Ts )>{} ) );
		};
	}

	/// @brief A @ref type_list equal to @p List with its last element removed.
	/// @tparam List A non-empty @ref type_list.
	template <typename List>
	using pop_last = typename detail::pop_last_impl<List>::type;
}
