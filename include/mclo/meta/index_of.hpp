#pragma once

#include "mclo/meta/type_list.hpp"

#include <array>
#include <cstddef>
#include <type_traits>

namespace mclo::meta
{
	namespace detail
	{
		template <typename T, typename... Ts>
		consteval std::size_t find_type_index() noexcept
		{
			if constexpr ( sizeof...( Ts ) == 0 )
			{
				return 0;
			}
			else
			{
				constexpr std::array<bool, sizeof...( Ts )> matches{ std::is_same_v<T, Ts>... };
				for ( std::size_t index = 0; index < sizeof...( Ts ); ++index )
				{
					if ( matches[ index ] )
					{
						return index;
					}
				}
				return sizeof...( Ts );
			}
		}

		template <typename T, typename List>
		struct index_of_impl;

		template <typename T, typename... Ts>
		struct index_of_impl<T, type_list<Ts...>>
		{
		};

		template <typename T, typename... Ts>
			requires( find_type_index<T, Ts...>() < sizeof...( Ts ) )
		struct index_of_impl<T, type_list<Ts...>> : std::integral_constant<std::size_t, find_type_index<T, Ts...>()>
		{
		};
	}

	/// @brief The index of the first occurrence of @p T in @p List, as a @c std::integral_constant.
	/// @details Has no @c value member if @p T is not present, making the lookup ill-formed for absent types.
	/// @tparam T The type to search for.
	/// @tparam List The @ref type_list to search.
	template <typename T, typename List>
	using index_of = detail::index_of_impl<T, List>;

	/// @brief The index of the first occurrence of @p T in @p List as a @c std::size_t value.
	/// @tparam T The type to search for.
	/// @tparam List The @ref type_list to search.
	template <typename T, typename List>
	constexpr std::size_t index_of_v = index_of<T, List>::value;
}
