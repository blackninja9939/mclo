#pragma once

#include "mclo/platform/compiler_detection.hpp"

#include <cstddef>

#if defined( MCLO_COMPILER_CLANG )
#ifdef __has_feature
#if __has_feature( address_sanitizer )
#define MCLO_DETAIL_ASAN_ENABLED 1
#else
#define MCLO_DETAIL_ASAN_ENABLED 0
#endif
#else
#define MCLO_DETAIL_ASAN_ENABLED 0
#endif
#elif defined( MCLO_COMPILER_GCC ) || defined( MCLO_COMPILER_MSVC )
#if defined( __SANITIZE_ADDRESS__ )
#define MCLO_DETAIL_ASAN_ENABLED 1
#else
#define MCLO_DETAIL_ASAN_ENABLED 0
#endif
#else
#define MCLO_DETAIL_ASAN_ENABLED 0
#endif

/// @brief Evaluates to 1 when AddressSanitizer is enabled for the current translation unit, otherwise 0.
#define MCLO_ASAN_ENABLED MCLO_DETAIL_ASAN_ENABLED

#if MCLO_ASAN_ENABLED

#include <sanitizer/asan_interface.h>
#include <sanitizer/common_interface_defs.h>

namespace mclo
{
	/// @brief Marks the memory region @c [addr, addr + size) as unaddressable under AddressSanitizer.
	/// @details Only declared when @ref MCLO_ASAN_ENABLED is 1. Due to AddressSanitizer's 8-byte shadow granularity,
	/// only an aligned sub-region may be poisoned.
	/// @param addr Start of the memory region to poison.
	/// @param size Size in bytes of the memory region to poison.
	/// @warning Must not be called concurrently on overlapping or shared 8-byte shadow granules. Always unpoison
	/// manually poisoned regions before returning the underlying pages or allocations to the OS or system allocator.
	inline void asan_poison_memory_region( const void* const addr, const std::size_t size ) noexcept
	{
		ASAN_POISON_MEMORY_REGION( addr, size );
	}

	/// @brief Marks the memory region @c [addr, addr + size) as addressable under AddressSanitizer.
	/// @details Only declared when @ref MCLO_ASAN_ENABLED is 1. Due to AddressSanitizer's 8-byte shadow granularity, a
	/// slightly larger aligned super-region may be unpoisoned.
	/// @param addr Start of the memory region to unpoison.
	/// @param size Size in bytes of the memory region to unpoison.
	/// @warning Must not be called concurrently on overlapping or shared 8-byte shadow granules.
	inline void asan_unpoison_memory_region( const void* const addr, const std::size_t size ) noexcept
	{
		ASAN_UNPOISON_MEMORY_REGION( addr, size );
	}

	/// @brief Returns @c true if @p addr is poisoned under AddressSanitizer.
	/// @details Only declared when @ref MCLO_ASAN_ENABLED is 1.
	/// @param addr Address to query.
	/// @return @c true if accessing @p addr would trigger an AddressSanitizer error; @c false otherwise.
	[[nodiscard]] inline bool asan_address_is_poisoned( const void* const addr ) noexcept
	{
		return __asan_address_is_poisoned( addr ) != 0;
	}

	/// @brief Checks whether any byte in @c [addr, addr + size) is poisoned under AddressSanitizer.
	/// @details Only declared when @ref MCLO_ASAN_ENABLED is 1.
	/// @param addr Start of the memory region to query.
	/// @param size Size in bytes of the memory region to query.
	/// @return Pointer to the first poisoned byte in the region, or @c nullptr if no byte is poisoned.
	[[nodiscard]] inline const void* asan_region_is_poisoned( const void* const addr, const std::size_t size ) noexcept
	{
		return __asan_region_is_poisoned( const_cast<void*>( addr ), size );
	}

	/// @brief Updates AddressSanitizer container-overflow annotations for a contiguous container buffer.
	/// @details Only declared when @ref MCLO_ASAN_ENABLED is 1. Annotates a contiguous storage region @c [beg, end)
	/// whose addressable element prefix transitions from @c [beg, old_mid) to @c [beg, new_mid), leaving
	/// @c [new_mid, end) poisoned with byte-level precision.
	/// @param beg Start of the container's storage buffer.
	/// @param end One past the end of the container's storage buffer.
	/// @param old_mid Previous end of the live element range (@c beg <= old_mid <= end).
	/// @param new_mid New end of the live element range (@c beg <= new_mid <= end).
	/// @warning Before releasing or decommitting the backing storage, reset the annotation back to its initial
	/// unpoisoned state (@c new_mid == end).
	inline void asan_annotate_contiguous_container(
		const void* const beg, const void* const end, const void* const old_mid, const void* const new_mid
	) noexcept
	{
		__sanitizer_annotate_contiguous_container( beg, end, old_mid, new_mid );
	}
}

#endif
