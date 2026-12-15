#pragma once

#include "mclo/concepts/specialization_of.hpp"

#include <concepts>
#include <memory>
#include <memory_resource>
#include <scoped_allocator>
#include <type_traits>
#include <utility>

namespace mclo::detail
{
	// std::allocator_traits falls back to destroy_at when there is no destroy hook.
	// polymorphic_allocator::destroy, where present, also just calls destroy_at.
	template <typename Allocator, typename T>
	concept allocator_has_default_destroy = !requires( Allocator& alloc, T* ptr ) { alloc.destroy( ptr ); }
		|| mclo::specialization_of<Allocator, std::pmr::polymorphic_allocator>;

	template <typename Allocator, typename T>
	concept allocator_can_skip_destroy =
		std::is_trivially_destructible_v<T> && allocator_has_default_destroy<Allocator, T>;

	template <typename Allocator, typename T, typename... Args>
	concept allocator_has_default_construct = !requires( Allocator& alloc, T* ptr, Args&&... args ) {
		alloc.construct( ptr, std::forward<Args>( args )... );
	};

	// The uninitialized algorithms bypass construct on success and destroy during exception rollback.
	template <typename Allocator, typename T, typename... Args>
	concept allocator_can_use_uninitialized_algorithms =
		allocator_has_default_construct<Allocator, T, Args...> && allocator_has_default_destroy<Allocator, T>;

	// Mirror std::uses_allocator_construction_args [allocator.uses.construction] without instantiating
	// its static assertions. Construct T(args...) unless T opts in to allocator injection.
	template <typename Allocator, typename T, typename... Args>
	constexpr bool uses_allocator_constructible = std::is_constructible_v<T, Args...>;

	// Allocator-aware types take either (allocator_arg, alloc, args...) or (args..., alloc).
	template <typename Allocator, typename T, typename... Args>
		requires std::uses_allocator_v<T, Allocator>
	constexpr bool uses_allocator_constructible<Allocator, T, Args...> =
		std::is_constructible_v<T, std::allocator_arg_t, const Allocator&, Args...>
		|| std::is_constructible_v<T, Args..., const Allocator&>;

	// For default construction and construction from another pair, inject the allocator into each
	// member recursively, preserving the source members' cv-qualifiers and value categories.
	template <typename Allocator, typename First, typename Second>
	constexpr bool uses_allocator_constructible<Allocator, std::pair<First, Second>> =
		uses_allocator_constructible<Allocator, First> && uses_allocator_constructible<Allocator, Second>;

	template <typename Allocator, typename First, typename Second, typename Arg>
		requires specialization_of<std::remove_cvref_t<Arg>, std::pair>
	constexpr bool uses_allocator_constructible<Allocator, std::pair<First, Second>, Arg> =
		uses_allocator_constructible<Allocator, First, decltype( ( std::declval<Arg>().first ) )>
		&& uses_allocator_constructible<Allocator, Second, decltype( ( std::declval<Arg>().second ) )>;

	// std::allocator_traits::construct uses the allocator's hook if available, otherwise construct_at.
	template <typename Allocator, typename T, typename... Args>
	constexpr bool allocator_can_construct =
		!allocator_has_default_construct<Allocator, T, Args...> || std::is_constructible_v<T, Args...>;

	// These adapters have unconstrained construct functions, so checking the call alone is insufficient.
	// PMR passes itself to the element; scoped_allocator_adaptor passes its inner allocator.
	template <typename Allocator, typename T, typename... Args>
		requires specialization_of<Allocator, std::pmr::polymorphic_allocator>
	constexpr bool allocator_can_construct<Allocator, T, Args...> = uses_allocator_constructible<Allocator, T, Args...>;

	template <typename Allocator, typename T, typename... Args>
		requires specialization_of<Allocator, std::scoped_allocator_adaptor>
	constexpr bool allocator_can_construct<Allocator, T, Args...> =
		uses_allocator_constructible<typename Allocator::inner_allocator_type, T, Args...>;

	template <typename Allocator, typename T, typename... Args>
	concept allocator_constructible = std::destructible<T> && allocator_can_construct<Allocator, T, Args...>;
}
