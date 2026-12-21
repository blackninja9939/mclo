#pragma once

#include "mclo/debug/asan.hpp"
#include "mclo/debug/assert.hpp"
#include "mclo/numeric/pow2.hpp"

#if MCLO_ASAN_ENABLED
#include "mclo/numeric/align.hpp"
#endif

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
	/// the list. Individual allocations cannot be freed, making allocation extremely cheap; memory is instead reclaimed
	/// either in bulk via @ref reset, @ref reset_consolidate, or @ref release, or in LIFO order via @ref save_mark,
	/// @ref reset_to_mark, and the RAII @ref scoped_mark guard. The most recent allocation at the bump tip can also be
	/// grown or shrunk without moving via @ref try_resize_in_place. Use @ref arena_allocator to plug an arena into
	/// standard containers.
	/// Moving an arena transfers ownership of its allocations without changing their addresses. Existing
	/// @ref arena_allocator instances, including those held by containers, remain bound to the original arena.
	/// @note A default-constructed, moved-from, or released arena is empty and will lazily allocate a chunk on the
	/// first @ref allocate call. Prefer constructing with an explicit initial size when the expected working set is
	/// known to avoid early growth allocations.
	class memory_arena
	{
		struct chunk;

	public:
		/// @brief Opaque position snapshot returned by @ref save_mark and passed to @ref reset_to_mark.
		class mark
		{
			friend class memory_arena;

		public:
			/// @brief Constructs an empty mark representing the start of an arena.
			constexpr mark() noexcept = default;

			/// @brief Returns @c true if two marks represent the same arena position.
			[[nodiscard]] constexpr bool operator==( const mark& other ) const noexcept
			{
				return m_chunk == other.m_chunk && m_current == other.m_current;
			}

		private:
#ifndef NDEBUG
			constexpr mark(
				chunk* const chunk_ptr, std::byte* const current, const std::size_t epoch, const std::size_t chunk_depth
			) noexcept
				: m_chunk( chunk_ptr )
				, m_current( current )
				, m_epoch( epoch )
				, m_chunk_depth( chunk_depth )
			{
			}
#else
			constexpr mark( chunk* const chunk_ptr, std::byte* const current ) noexcept
				: m_chunk( chunk_ptr )
				, m_current( current )
			{
			}
#endif

			chunk* m_chunk = nullptr;
			std::byte* m_current = nullptr;
#ifndef NDEBUG
			std::size_t m_epoch = 0;
			std::size_t m_chunk_depth = 0;
#endif
		};

		/// @brief RAII guard that captures a @ref mark on construction and rewinds the arena on destruction.
		/// @warning Declare before any non-trivial objects or containers allocating from the arena in the same scope so
		/// their destructors run before the arena is rewound.
		class [[nodiscard]] scoped_mark
		{
		public:
			/// @brief Captures the current position of @p arena.
			/// @param arena The arena to rewind on destruction; must outlive this guard.
			explicit scoped_mark( memory_arena& arena ) noexcept;

			/// @brief Rewinds the arena back to the captured mark.
			~scoped_mark();

			scoped_mark( const scoped_mark& ) = delete;
			scoped_mark& operator=( const scoped_mark& ) = delete;
			scoped_mark( scoped_mark&& ) = delete;
			scoped_mark& operator=( scoped_mark&& ) = delete;

		private:
			memory_arena& m_arena;
			mark m_mark;
		};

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
		/// @warning Unless this is a self-move, all previous allocations from the destination are invalidated.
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
#if MCLO_ASAN_ENABLED
				asan_unpoison_memory_region( result, size );
#endif
				return result;
			}

			return allocate_slow( size, alignment );
		}

		/// @brief Attempts to resize an allocation in place without moving it.
		/// @details Succeeds when @p new_size is at most @p old_size (reclaiming the tail if @p ptr is at the current
		/// bump tip, otherwise leaving it unchanged), or when @p ptr is at the current bump tip and the current chunk
		/// has enough remaining capacity to grow to @p new_size.
		/// @param ptr Pointer previously returned by @ref allocate.
		/// @param old_size The exact size in bytes of the existing allocation.
		/// @param new_size The desired new size in bytes.
		/// @return @c true if the allocation satisfies @p new_size in place; @c false if the caller must allocate a new
		/// block and copy.
		/// @warning Do not resize an allocation created before an active @ref mark while that mark is still live;
		/// rewinding the mark will undo any growth or leave the mark ahead of the shrunk bump pointer.
		[[nodiscard]] bool try_resize_in_place(
			void* const ptr, const std::size_t old_size, const std::size_t new_size
		) noexcept
		{
			if ( ptr == nullptr || m_current == nullptr || m_current_chunk == nullptr )
			{
				return false;
			}

			const auto ptr_addr = reinterpret_cast<std::uintptr_t>( ptr );
			const auto begin_addr = reinterpret_cast<std::uintptr_t>( m_current_chunk->begin() );
			const auto current_addr = reinterpret_cast<std::uintptr_t>( m_current );
			const bool is_at_tip =
				ptr_addr >= begin_addr && ptr_addr <= current_addr && ( current_addr - ptr_addr ) == old_size;

			if ( new_size <= old_size )
			{
				if ( is_at_tip )
				{
					std::byte* const new_end = static_cast<std::byte*>( ptr ) + new_size;
#if MCLO_ASAN_ENABLED
					if ( new_size < old_size )
					{
						poison_tail( new_end, m_current, m_end );
					}
#endif
					m_current = new_end;
				}
#if MCLO_ASAN_ENABLED
				else if ( new_size < old_size )
				{
					asan_poison_memory_region( static_cast<std::byte*>( ptr ) + new_size, old_size - new_size );
				}
#endif
				return true;
			}

			if ( !is_at_tip )
			{
				return false;
			}

			const std::size_t delta = new_size - old_size;
			const std::size_t remaining = static_cast<std::size_t>( m_end - m_current );
			if ( delta > remaining )
			{
				return false;
			}

#if MCLO_ASAN_ENABLED
			asan_unpoison_memory_region( m_current, delta );
#endif
			m_current += delta;
			return true;
		}

		/// @brief Captures the current arena position for a later @ref reset_to_mark call.
		/// @details Marks follow a LIFO discipline: rewinding to an outer mark invalidates any inner marks captured
		/// after it, and skipping an inner mark by rewinding directly to an outer mark is valid. Full resets
		/// (@ref reset, @ref reset_consolidate, @ref release) invalidate all previously saved marks.
		/// @return An opaque @ref mark representing the current bump position.
		[[nodiscard]] mark save_mark() const noexcept
		{
#ifndef NDEBUG
			return mark{ m_current_chunk, m_current, m_epoch, m_chunk_depth };
#else
			return mark{ m_current_chunk, m_current };
#endif
		}

		/// @brief Rewinds the arena back to @p saved_mark, retaining all allocated chunks for future reuse.
		/// @details Passing a default-constructed or empty @ref mark rewinds to the start of the arena while keeping
		/// any chunks allocated since then.
		/// @param saved_mark A mark previously returned by @ref save_mark on this arena, or a default-constructed mark.
		/// @pre @p saved_mark must belong to this arena, must not have been invalidated by @ref reset,
		/// @ref reset_consolidate, @ref release, or an earlier rewind past it, and must not lie ahead of the current
		/// bump position.
		/// @warning All allocations made after @p saved_mark are invalidated; their destructors are not invoked.
		void reset_to_mark( const mark saved_mark ) noexcept
		{
			if ( saved_mark.m_chunk == nullptr )
			{
				if ( m_head )
				{
#if MCLO_ASAN_ENABLED
					poison_from( m_head, m_head->begin() );
#endif
					m_current_chunk = m_head;
					m_current = m_head->begin();
					m_end = m_head->end();
				}
#ifndef NDEBUG
				m_chunk_depth = 0;
#endif
				return;
			}

			MCLO_DEBUG_ASSERT(
				saved_mark.m_epoch == m_epoch, "Mark is stale; arena was reset or released since the mark was saved"
			);
			MCLO_DEBUG_ASSERT(
				saved_mark.m_chunk_depth < m_chunk_depth
					|| ( saved_mark.m_chunk_depth == m_chunk_depth && saved_mark.m_chunk == m_current_chunk
						 && saved_mark.m_current <= m_current ),
				"Cannot reset forward to a mark ahead of the current arena position"
			);
			MCLO_DEBUG_ASSERT(
				saved_mark.m_current >= saved_mark.m_chunk->begin()
					&& saved_mark.m_current <= saved_mark.m_chunk->end(),
				"Mark does not point within its chunk bounds"
			);

#if MCLO_ASAN_ENABLED
			poison_from( saved_mark.m_chunk, saved_mark.m_current );
#endif
			m_current_chunk = saved_mark.m_chunk;
			m_current = saved_mark.m_current;
			m_end = saved_mark.m_chunk->end();
#ifndef NDEBUG
			m_chunk_depth = saved_mark.m_chunk_depth;
#endif
		}

		/// @brief Resets the arena so all chunks can be reused, keeping the allocated chunks for future allocations.
		/// @details Does not return memory to the system; subsequent allocations reuse all existing chunks in order
		/// before allocating any new memory. Safe to call on an empty or released arena.
		void reset() noexcept;

		/// @brief Resets the arena and consolidates all chunks into a single chunk large enough to hold them.
		/// @details Releases existing chunks before allocating one chunk sized to the total previous capacity,
		/// avoiding a temporary 2x memory spike and reducing fragmentation for the next round of allocations.
		/// Safe to call on an empty or released arena.
		/// @throws std::bad_alloc If total capacity overflows (existing chunks remain intact) or the consolidated
		/// chunk cannot be allocated (leaving the arena empty, basic exception guarantee).
		void reset_consolidate();

		/// @brief Releases all chunks back to the system, leaving the arena empty.
		void release() noexcept;

	private:
		struct chunk final
		{
			chunk* m_next = nullptr;
			std::size_t m_size = 0;
#if MCLO_ASAN_ENABLED
			std::byte* m_used = nullptr;
#endif

			[[nodiscard]] std::byte* begin() noexcept
			{
				return reinterpret_cast<std::byte*>( this ) + sizeof( chunk );
			}
			[[nodiscard]] std::byte* end() noexcept
			{
				return begin() + m_size;
			}
		};

#if MCLO_ASAN_ENABLED
		static void poison_tail( std::byte* const from, std::byte* const used, std::byte* const chunk_end ) noexcept
		{
			if ( used > from )
			{
				const auto from_addr = reinterpret_cast<std::uintptr_t>( from );
				const auto used_addr = reinterpret_cast<std::uintptr_t>( used );
				const auto end_addr = reinterpret_cast<std::uintptr_t>( chunk_end );
				const std::uintptr_t aligned_used = mclo::align_up( used_addr, std::uintptr_t{ 8 } );
				const std::uintptr_t poison_end = aligned_used < end_addr ? aligned_used : end_addr;
				asan_poison_memory_region( from, static_cast<std::size_t>( poison_end - from_addr ) );
			}
		}

		void poison_from( chunk* start_chunk, std::byte* start_pos ) noexcept;
#endif

		[[nodiscard]] static chunk* allocate_chunk( const std::size_t size );

		[[nodiscard]] void* allocate_slow( const std::size_t size, const std::size_t alignment );

		std::byte* m_current = nullptr;
		std::byte* m_end = nullptr;
		chunk* m_current_chunk = nullptr;
		chunk* m_head = nullptr;
		std::size_t m_max_chunk_size = 0;
#ifndef NDEBUG
		std::size_t m_epoch = 0;
		std::size_t m_chunk_depth = 0;
#endif
	};

	inline memory_arena::scoped_mark::scoped_mark( memory_arena& arena ) noexcept
		: m_arena( arena )
		, m_mark( arena.save_mark() )
	{
	}

	inline memory_arena::scoped_mark::~scoped_mark()
	{
		m_arena.reset_to_mark( m_mark );
	}

	/// @brief A standard-library-compatible allocator that allocates from a @ref memory_arena.
	/// @details Satisfies the @c Allocator requirements so it can be used with standard containers. @ref deallocate is
	/// a no-op since the backing arena reclaims memory via @ref memory_arena::reset,
	/// @ref memory_arena::reset_consolidate, @ref memory_arena::reset_to_mark (or @ref memory_arena::scoped_mark), or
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
		/// @details Under AddressSanitizer, marks the deallocated storage as poisoned to catch use-after-free before
		/// the backing arena is reset.
		void deallocate( [[maybe_unused]] T* const ptr, [[maybe_unused]] const std::size_t n ) noexcept
		{
#if MCLO_ASAN_ENABLED
			if ( ptr && n > 0 )
			{
				asan_poison_memory_region( ptr, n * sizeof( T ) );
			}
#endif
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
