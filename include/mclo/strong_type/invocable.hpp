#pragma once

#include <utility>

namespace mclo::strong_type
{
	/// @brief Mixin that adds a call operator forwarding to the wrapped value.
	/// @details Intended for strong types whose value_type is itself callable. Arguments and value category are
	/// perfectly forwarded.
	struct invocable
	{
		template <typename Derived>
		struct mixin
		{
			template <typename... Args>
				requires requires( const typename Derived::value_type& fn, Args&&... args ) {
					fn( std::forward<Args>( args )... );
				}
			constexpr decltype( auto ) operator()( Args&&... args ) const& noexcept(
				noexcept( std::declval<const typename Derived::value_type&>()( std::declval<Args>()... ) )
			)
			{
				return static_cast<const Derived&>( *this ).value( std::forward<Args>( args )... );
			}

			template <typename... Args>
				requires requires( typename Derived::value_type& fn, Args&&... args ) {
					fn( std::forward<Args>( args )... );
				}
			constexpr decltype( auto ) operator()( Args&&... args ) & noexcept(
				noexcept( std::declval<typename Derived::value_type&>()( std::declval<Args>()... ) )
			)
			{
				return static_cast<Derived&>( *this ).value( std::forward<Args>( args )... );
			}

			template <typename... Args>
				requires requires( typename Derived::value_type&& fn, Args&&... args ) {
					std::move( fn )( std::forward<Args>( args )... );
				}
			constexpr decltype( auto ) operator()( Args&&... args ) && noexcept(
				noexcept( std::declval<typename Derived::value_type&&>()( std::declval<Args>()... ) )
			)
			{
				return std::move( static_cast<Derived&>( *this ).value )( std::forward<Args>( args )... );
			}

			template <typename... Args>
				requires requires( const typename Derived::value_type&& fn, Args&&... args ) {
					std::move( fn )( std::forward<Args>( args )... );
				}
			constexpr decltype( auto ) operator()( Args&&... args ) const&& noexcept(
				noexcept( std::declval<const typename Derived::value_type&&>()( std::declval<Args>()... ) )
			)
			{
				return std::move( static_cast<const Derived&>( *this ).value )( std::forward<Args>( args )... );
			}
		};
	};
}
