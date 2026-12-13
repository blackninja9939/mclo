#pragma once

#include "mclo/debug/assert.hpp"
#include "mclo/numeric/pow2.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <new>
#include <type_traits>

namespace mclo
{
	/// @brief A region-based (arena) allocator that hands out memory linearly from a chain of chunks.
	/// @details Allocations are served by bumping a pointer through the current chunk; when a chunk is exhausted a
	/// previously allocated chunk is reused if available, otherwise a new, larger chunk is allocated and linked into
	/// the list. Individual allocations cannot be freed, only the whole arena can be reset or released, making
	/// allocation extremely cheap. Use @ref arena_allocator to plug an arena into standard containers.
	/// @note A default-constructed, moved-from, or released arena is empty and will lazily allocate a chunk on the
	/// first @ref allocate call. Prefer constructing with an explicit initial size when the expected working set is
	/// known to avoid early growth allocations.
	class memory_arena
	{
	public:
		/// @brief Constructs an empty arena that lazily allocates on the first allocation.
		constexpr memory_arena() noexcept = default;

		/// @brief Constructs an arena with an initial chunk of at least @p size bytes pre-allocated.
		/// @param size The number of bytes to reserve up front. If zero, no initial chunk is allocated until the first
		/// allocation.
		explicit memory_arena( const std::size_t size );

		memory_arena( const memory_arena& ) = delete;
		memory_arena& operator=( const memory_arena& ) = delete;

		/// @brief Move-constructs an arena, transferring ownership of all chunks from @p other.
		/// @param other The arena to move from; left empty afterwards.
		memory_arena( memory_arena&& other ) noexcept;

		/// @brief Move-assigns an arena, releasing existing chunks and taking ownership of @p other's chunks.
		/// @param other The arena to move from; left empty afterwards.
		/// @return Reference to @c *this.
		memory_arena& operator=( memory_arena&& other ) noexcept;

		/// @brief Destroys the arena and releases all chunks back to the system.
		~memory_arena()
		{
			release();
		}

		/// @brief Allocates @p size bytes aligned to @p alignment from the arena.
		/// @details Serves the allocation via an inline bump-pointer fast path if it fits in the current chunk,
		/// otherwise reuses a subsequent free chunk or grows the arena with a new chunk.
		/// @param size The number of bytes to allocate.
		/// @param alignment The required alignment of the returned pointer. Must be a power of two.
		/// @return A pointer to the allocated memory.
		/// @throws std::bad_alloc If the allocation size overflows or the system cannot allocate a new chunk.
		/// @pre @p alignment must be a power of two.
		[[nodiscard]] void* allocate(
			const std::size_t size, const std::size_t alignment = alignof( std::max_align_t )
		)
		{
			MCLO_DEBUG_ASSERT( mclo::is_pow2( alignment ), "Alignment must be a power of 2" );

			const auto current_addr = reinterpret_cast<std::uintptr_t>( m_current );
			const auto end_addr = reinterpret_cast<std::uintptr_t>( m_end );
			const std::uintptr_t padding =
				mclo::modulo_pow2( std::uintptr_t{ 0 } - current_addr, static_cast<std::uintptr_t>( alignment ) );
			const std::size_t space = static_cast<std::size_t>( end_addr - current_addr );

			if ( m_current != nullptr && padding <= space && size <= ( space - padding ) ) [[likely]]
			{
				std::byte* const result = m_current + padding;
				m_current = result + size;
				return result;
			}

			return allocate_slow( size, alignment );
		}

		/// @brief Resets the arena so all chunks can be reused, keeping the allocated chunks for future allocations.
		/// @details Does not return memory to the system; subsequent allocations reuse all existing chunks in order
		/// before allocating any new memory. Safe to call on an empty or released arena.
		void reset() noexcept;

		/// @brief Resets the arena and consolidates all chunks into a single chunk large enough to hold them.
		/// @details Allocates one chunk sized to the total previous capacity before releasing the existing chunks,
		/// providing the strong exception guarantee and reducing fragmentation for the next round of allocations.
		/// Safe to call on an empty or released arena.
		/// @throws std::bad_alloc If the consolidated chunk cannot be allocated (existing chunks remain intact).
		void reset_consolidate();

		/// @brief Releases all chunks back to the system, leaving the arena empty.
		void release() noexcept;

	private:
		struct chunk final
		{
			chunk* m_next = nullptr;
			std::size_t m_size = 0;

			[[nodiscard]] std::byte* begin() noexcept
			{
				return reinterpret_cast<std::byte*>( this ) + sizeof( chunk );
			}
			[[nodiscard]] std::byte* end() noexcept
			{
				return begin() + m_size;
			}
		};

		[[nodiscard]] static chunk* allocate_chunk( const std::size_t size );

		[[nodiscard]] void* allocate_slow( const std::size_t size, const std::size_t alignment );

		std::byte* m_current = nullptr;
		std::byte* m_end = nullptr;
		chunk* m_current_chunk = nullptr;
		chunk* m_head = nullptr;
	};

	/// @brief A standard-library-compatible allocator that allocates from a @ref memory_arena.
	/// @details Satisfies the @c Allocator requirements so it can be used with standard containers. @ref deallocate is
	/// a no-op since the backing arena reclaims memory only in bulk via @ref memory_arena::reset or
	/// @ref memory_arena::release.
	/// @tparam T The element type to allocate.
	template <typename T>
	class arena_allocator
	{
	public:
		using value_type = T;
		using is_always_equal = std::false_type;

		/// @brief Constructs an allocator that allocates from @p arena.
		/// @param arena The arena to allocate from; must outlive this allocator and any container using it.
		arena_allocator( memory_arena& arena ) noexcept
			: m_arena( &arena )
		{
		}

		/// @brief Rebinding constructor allowing the allocator to be used for a different element type @p U.
		/// @param other The allocator to copy the backing arena from.
		template <typename U>
		arena_allocator( const arena_allocator<U>& other ) noexcept
			: m_arena( &other.arena() )
		{
		}

		/// @brief Compares two allocators for equality, returning @c true when they share the same arena.
		template <typename U>
		[[nodiscard]] bool operator==( const arena_allocator<U>& other ) const noexcept
		{
			return m_arena == &other.arena();
		}

		/// @brief Returns @c true if this allocator allocates from @p arena.
		[[nodiscard]] bool operator==( const memory_arena& arena ) const noexcept
		{
			return m_arena == &arena;
		}

		/// @brief Allocates storage for @p n objects of type @p T from the arena.
		/// @param n The number of objects to allocate.
		/// @return A pointer to the allocated storage.
		/// @throws std::bad_array_new_length If @c n * sizeof(T) overflows @c std::size_t.
		/// @throws std::bad_alloc If the backing arena fails to grow.
		[[nodiscard]] T* allocate( const std::size_t n )
		{
			if ( n > std::numeric_limits<std::size_t>::max() / sizeof( T ) ) [[unlikely]]
			{
				throw std::bad_array_new_length();
			}
			return static_cast<T*>( m_arena->allocate( n * sizeof( T ), alignof( T ) ) );
		}

		/// @brief No-op deallocation; arena memory is reclaimed only in bulk by the @ref memory_arena.
		void deallocate( T*, std::size_t ) noexcept
		{
		}

		/// @brief Returns the @ref memory_arena this allocator allocates from.
		[[nodiscard]] memory_arena& arena() const noexcept
		{
			return *m_arena;
		}

	private:
		memory_arena* m_arena;
	};
}
