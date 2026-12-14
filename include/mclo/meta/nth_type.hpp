#pragma once

#include "mclo/meta/type_list.hpp"
#include "mclo/platform/builtins.hpp"

#include <cstddef>
#include <utility>

namespace mclo::meta
{
	namespace detail
	{
		template <std::size_t Index, typename List>
		struct nth_impl;

#if MCLO_HAS_BUILTIN( __type_pack_element )
		template <std::size_t Index, typename... Ts>
			requires( Index < sizeof...( Ts ) )
		struct nth_impl<Index, type_list<Ts...>>
		{
			using type = __type_pack_element<Index, Ts...>;
		};
#else
		template <std::size_t Index, typename T>
		struct indexed_type
		{
			using type = T;
		};

		template <typename Indices, typename... Ts>
		struct indexed_pack;

		template <std::size_t... Indices, typename... Ts>
		struct indexed_pack<std::index_sequence<Indices...>, Ts...> : indexed_type<Indices, Ts>...
		{
		};

		template <std::size_t Index, typename T>
		indexed_type<Index, T> select_indexed_type( const indexed_type<Index, T>& );

		template <std::size_t Index, typename... Ts>
			requires( Index < sizeof...( Ts ) )
		struct nth_impl<Index, type_list<Ts...>>
		{
			using pack = indexed_pack<std::index_sequence_for<Ts...>, Ts...>;
			using type = typename decltype( select_indexed_type<Index>( pack{} ) )::type;
		};
#endif
	}

	/// @brief The type at index @p Index in @p List.
	/// @tparam Index The zero-based position of the type to retrieve. Must be less than the list's size.
	/// @tparam List The @ref type_list to index into.
	template <std::size_t Index, typename List>
	using nth = typename detail::nth_impl<Index, List>::type;
}
