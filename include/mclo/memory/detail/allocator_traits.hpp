#pragma once

#include "mclo/concepts/specialization_of.hpp"

#include <memory_resource>
#include <type_traits>
#include <utility>

namespace mclo::detail
{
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
}
