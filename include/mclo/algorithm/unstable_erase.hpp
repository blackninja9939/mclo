#pragma once

#include "mclo/debug/assert.hpp"

#include <algorithm>
#include <concepts>
#include <functional>
#include <iterator>
#include <ranges>
#include <utility>

namespace mclo
{
	namespace detail
	{
		template <typename Container>
		concept unstable_erasable_container =
			std::ranges::bidirectional_range<Container> && std::ranges::common_range<Container>
			&& std::indirectly_movable<std::ranges::iterator_t<Container>, std::ranges::iterator_t<Container>>
			&& requires( Container& container ) { container.pop_back(); };
	}

	/// @brief Erases the element at @p it by moving the last element into its position.
	/// @details Does not preserve the relative order of the remaining elements but avoids shifting
	/// the tail of the container.
	/// @tparam Container A bidirectional container supporting element move-assignment and @c pop_back.
	/// @param container The container to erase from.
	/// @param it Iterator to the element to erase.
	/// @return Iterator to the element now at @p it (the moved-in last element), or @c std::ranges::end(container)
	/// if @p it was the last element.
	/// @pre @p it must be a valid dereferenceable iterator into @p container.
	/// @post The size of @p container is reduced by one.
	/// @note Recovering the iterator after @c pop_back is linear for non-random-access containers.
	template <detail::unstable_erasable_container Container>
	constexpr std::ranges::iterator_t<Container>
	unstable_erase_at( Container& container, const std::ranges::iterator_t<Container> it ) noexcept(
		noexcept( std::ranges::prev( std::ranges::end( container ) ) ) && noexcept( static_cast<bool>( it == it ) )
		&& noexcept( *it = std::ranges::iter_move( it ) ) && noexcept( container.pop_back() )
		&& noexcept( std::ranges::next(
			std::ranges::begin( container ), std::ranges::distance( std::ranges::begin( container ), it )
		) )
	)
	{
		MCLO_DEBUG_ASSERT(
			it != std::ranges::end( container ), "Iterator passed to unstable_erase_at must be dereferenceable"
		);
		const auto back_it = std::ranges::prev( std::ranges::end( container ) );
		if ( it == back_it )
		{
			container.pop_back();
			return std::ranges::end( container );
		}

		const auto position = std::ranges::distance( std::ranges::begin( container ), it );
		*it = std::ranges::iter_move( back_it );
		container.pop_back();
		return std::ranges::next( std::ranges::begin( container ), position );
	}

	/// @brief Erases the first element equal to @p value by moving the last element into its position.
	/// @details Does not preserve the relative order of the remaining elements but avoids shifting
	/// the tail of the container. Does nothing if no matching element is found.
	/// @tparam Container A bidirectional container supporting element move-assignment and @c pop_back.
	/// @tparam T The value type to compare elements against. Defaults to the container's value type.
	/// @param container The container to erase from.
	/// @param value The value to find and erase.
	/// @return @c true if a matching element was found and erased, @c false otherwise.
	template <detail::unstable_erasable_container Container, typename T = std::ranges::range_value_t<Container>>
		requires requires( const std::ranges::range_reference_t<Container> elem, const T& val ) {
			{ elem == val } -> std::convertible_to<bool>;
		}
	constexpr bool unstable_erase( Container& container, const T& value )
	{
		// ranges::find would require equality_comparable_with even for heterogeneous lookup.
		const auto it = std::ranges::find_if( container, [ &value ]( auto&& elem ) {
			return static_cast<bool>( std::forward<decltype( elem )>( elem ) == value );
		} );
		if ( it != std::ranges::end( container ) )
		{
			unstable_erase_at( container, it );
			return true;
		}
		return false;
	}

	/// @brief Erases the first element satisfying @p pred by moving the last element into its position.
	/// @details Does not preserve the relative order of the remaining elements but avoids shifting
	/// the tail of the container. Does nothing if no element satisfies the predicate.
	/// @tparam Container A bidirectional container supporting element move-assignment and @c pop_back.
	/// @tparam Predicate A copy-constructible unary predicate invoked on each element.
	/// @param container The container to erase from.
	/// @param pred The predicate that selects the element to erase.
	/// @return @c true if a matching element was found and erased, @c false otherwise.
	template <detail::unstable_erasable_container Container, typename Predicate>
		requires std::
			indirect_unary_predicate<Predicate, std::projected<std::ranges::iterator_t<Container>, std::identity>>
		constexpr bool unstable_erase_if( Container& container, Predicate pred ) noexcept(
			noexcept( static_cast<bool>(
				std::ranges::find_if( container, std::move( pred ) ) != std::ranges::end( container )
			) )
			&& noexcept( unstable_erase_at( container, std::declval<const std::ranges::iterator_t<Container>&>() ) )
		)
	{
		const auto it = std::ranges::find_if( container, std::move( pred ) );
		if ( it != std::ranges::end( container ) )
		{
			unstable_erase_at( container, it );
			return true;
		}
		return false;
	}
}
