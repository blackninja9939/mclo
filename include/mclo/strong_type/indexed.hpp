#pragma once

#include <utility>

namespace mclo::strong_type
{
	/// @brief Parameterised mixin that adds a subscript operator taking an index of type Index.
	/// @details Supply the parameterised tag directly, e.g. mclo::strong_type::type<std::array<int, 4>, struct tag,
	/// mclo::strong_type::indexed<std::size_t>>.
	/// @tparam Index The index type accepted by the generated subscript operator.
	template <typename Index>
	struct indexed
	{
		template <typename Derived>
		struct mixin
		{
			[[nodiscard]] constexpr decltype( auto ) operator[]( const Index& index ) const noexcept(
				noexcept( std::declval<const typename Derived::value_type&>()[ index ] )
			)
				requires requires( const typename Derived::value_type& v, const Index& i ) { v[ i ]; }
			{
				return static_cast<const Derived&>( *this ).value[ index ];
			}
			[[nodiscard]] constexpr decltype( auto ) operator[]( const Index& index ) noexcept(
				noexcept( std::declval<typename Derived::value_type&>()[ index ] )
			)
				requires requires( typename Derived::value_type& v, const Index& i ) { v[ i ]; }
			{
				return static_cast<Derived&>( *this ).value[ index ];
			}
		};
	};
}
