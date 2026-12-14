#pragma once

#include <concepts>
#include <cstddef>
#include <memory>
#include <utility>

namespace mclo::strong_type
{
	/// @brief Mixin that adds pointer-like access (operator*, operator->) and comparison against nullptr.
	/// @details Intended for strong types whose value_type is a raw or smart pointer. The arrow operator yields the
	/// underlying raw pointer via std::to_address.
	struct pointer
	{
		template <typename Derived>
		struct mixin
		{
			[[nodiscard]] constexpr decltype( auto ) operator*() const noexcept(
				noexcept( *std::declval<const typename Derived::value_type&>() )
			)
				requires requires( const typename Derived::value_type& p ) { *p; }
			{
				return *static_cast<const Derived&>( *this ).value;
			}
			[[nodiscard]] constexpr decltype( auto ) operator*() noexcept(
				noexcept( *std::declval<typename Derived::value_type&>() )
			)
				requires requires( typename Derived::value_type& p ) { *p; }
			{
				return *static_cast<Derived&>( *this ).value;
			}
			[[nodiscard]] constexpr auto operator->() const noexcept(
				noexcept( std::to_address( std::declval<const typename Derived::value_type&>() ) )
			)
				requires requires( const typename Derived::value_type& p ) { std::to_address( p ); }
			{
				return std::to_address( static_cast<const Derived&>( *this ).value );
			}
			[[nodiscard]] constexpr auto operator->() noexcept(
				noexcept( std::to_address( std::declval<typename Derived::value_type&>() ) )
			)
				requires requires( typename Derived::value_type& p ) { std::to_address( p ); }
			{
				return std::to_address( static_cast<Derived&>( *this ).value );
			}
			[[nodiscard]] friend constexpr bool operator==( const Derived& lhs, std::nullptr_t ) noexcept(
				noexcept( lhs.value == nullptr )
			)
				requires requires( const typename Derived::value_type& p ) {
					{ p == nullptr } -> std::convertible_to<bool>;
				}
			{
				return lhs.value == nullptr;
			}
		};
	};
}
