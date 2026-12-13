#pragma once

#include "mclo/threading/spin_mutex.hpp"

#include <cstddef>
#include <limits>
#include <new>
#include <type_traits>

namespace mclo
{
	/// @brief Thread-safe fixed-size and fixed-alignment memory pool.
	/// @details Allocates a single contiguous buffer of @c chunk_count * chunk_size bytes aligned to
	/// @c chunk_alignment and maintains an intrusive free list of chunks protected by a @ref spin_mutex.
	/// @warning Chunk size and alignment are rounded up to at least the size and alignment of an internal free-list
	/// pointer, so pools of types smaller than a pointer incur per-chunk padding overhead.
	class memory_pool
	{
	public:
		/// @brief Constructs a pool with @p chunk_count chunks of at least @p chunk_size bytes aligned to at least
		/// @p chunk_alignment.
		/// @param chunk_count The number of chunks in the pool. If zero, no backing buffer is allocated.
		/// @param chunk_size The minimum size in bytes of each chunk.
		/// @param chunk_alignment The minimum alignment in bytes of each chunk. Must be a power of two.
		/// @throws std::bad_alloc If the total pool size overflows or the backing buffer cannot be allocated.
		/// @pre @p chunk_alignment must be a power of two.
		memory_pool( const std::size_t chunk_count, const std::size_t chunk_size, const std::size_t chunk_alignment );

		/// @brief Destroys the pool and releases its backing buffer.
		/// @warning All allocated chunks must no longer be used after the pool is destroyed.
		~memory_pool();

		memory_pool( const memory_pool& ) = delete;
		memory_pool& operator=( const memory_pool& ) = delete;

		/// @brief Move-constructs a pool, taking ownership of @p other's buffer and free list.
		/// @param other The pool to move from; left empty afterwards.
		memory_pool( memory_pool&& other ) noexcept;
		memory_pool& operator=( memory_pool&& other ) noexcept = delete;

		/// @brief Allocates a single chunk from the pool satisfying @p size and @p alignment.
		/// @param size The requested allocation size in bytes.
		/// @param alignment The requested alignment in bytes. Must be a power of two.
		/// @return A pointer to the allocated chunk.
		/// @throws std::bad_alloc If the pool is exhausted, @p size exceeds @ref chunk_size, or @p alignment exceeds
		/// @ref chunk_alignment.
		/// @pre @p alignment must be a power of two.
		[[nodiscard]] void* allocate(
			const std::size_t size, const std::size_t alignment = alignof( std::max_align_t )
		);

		/// @brief Returns a previously allocated chunk back to the pool.
		/// @details Passing @c nullptr is a safe no-op.
		/// @param ptr Pointer previously returned by @ref allocate, or @c nullptr.
		/// @param size The size originally passed to @ref allocate.
		/// @param alignment The alignment originally passed to @ref allocate. Must be a power of two.
		/// @pre If @p ptr is non-null, it must be an active allocation belonging to this pool.
		void deallocate(
			void* ptr, const std::size_t size, const std::size_t alignment = alignof( std::max_align_t )
		) noexcept;

		/// @brief Returns the actual size in bytes of each chunk after rounding up for alignment and free-list
		/// metadata.
		[[nodiscard]] std::size_t chunk_size() const noexcept
		{
			return m_chunk_size;
		}

		/// @brief Returns the actual alignment in bytes of each chunk.
		[[nodiscard]] std::size_t chunk_alignment() const noexcept
		{
			return m_chunk_alignment;
		}

		/// @brief Returns the total number of chunks in the pool.
		[[nodiscard]] std::size_t chunk_count() const noexcept
		{
			return m_chunk_count;
		}

	private:
		struct free_list_node final
		{
			free_list_node* next = nullptr;
		};

		std::size_t m_chunk_count = 0;
		std::size_t m_chunk_alignment = 0;
		std::size_t m_chunk_size = 0;
		std::byte* m_data = nullptr;
		free_list_node* m_free_head = nullptr;
		mclo::spin_mutex m_mutex;
	};

	/// @brief Convenience @ref memory_pool specialization pre-configured for objects of type @p T.
	/// @tparam T The object type whose size and alignment configure each chunk.
	template <typename T>
	class typed_memory_pool : public memory_pool
	{
	public:
		/// @brief Constructs a pool of @p chunk_count chunks each sized and aligned for type @p T.
		/// @param chunk_count The number of @p T-sized chunks in the pool.
		explicit typed_memory_pool( const std::size_t chunk_count )
			: memory_pool( chunk_count, sizeof( T ), alignof( T ) )
		{
		}
	};

	/// @brief A standard-library-compatible allocator that allocates from a @ref memory_pool.
	/// @details Satisfies the @c Allocator requirements so it can be used with standard containers. Each allocation and
	/// deallocation pushes to or pops from the pool's free list, making it suited to containers that allocate a single
	/// fixed-size node at a time (e.g. node-based containers).
	/// @tparam T The element type to allocate.
	template <typename T>
	class pool_allocator
	{
	public:
		using value_type = T;
		using is_always_equal = std::false_type;

		/// @brief Constructs an allocator that allocates from @p pool.
		/// @param pool The pool to allocate from; must outlive this allocator and any container using it.
		pool_allocator( memory_pool& pool ) noexcept
			: m_pool( &pool )
		{
		}

		/// @brief Rebinding constructor allowing the allocator to be used for a different element type @p U.
		/// @param other The allocator to copy the backing pool from.
		template <typename U>
		pool_allocator( const pool_allocator<U>& other ) noexcept
			: m_pool( &other.pool() )
		{
		}

		/// @brief Compares two allocators for equality, returning @c true when they share the same pool.
		template <typename U>
		[[nodiscard]] bool operator==( const pool_allocator<U>& other ) const noexcept
		{
			return m_pool == &other.pool();
		}

		/// @brief Returns @c true if this allocator allocates from @p pool.
		[[nodiscard]] bool operator==( const memory_pool& pool ) const noexcept
		{
			return m_pool == &pool;
		}

		/// @brief Allocates storage for @p n objects of type @p T from the pool.
		/// @param n The number of objects to allocate.
		/// @return A pointer to the allocated storage.
		/// @throws std::bad_array_new_length If @c n * sizeof(T) overflows @c std::size_t.
		/// @throws std::bad_alloc If the pool is exhausted or the requested size/alignment exceeds the pool's chunks.
		[[nodiscard]] T* allocate( const std::size_t n )
		{
			if ( n > std::numeric_limits<std::size_t>::max() / sizeof( T ) ) [[unlikely]]
			{
				throw std::bad_array_new_length();
			}
			return static_cast<T*>( m_pool->allocate( n * sizeof( T ), alignof( T ) ) );
		}

		/// @brief Returns the storage for @p n objects of type @p T pointed to by @p ptr to the pool.
		/// @param ptr The pointer previously returned by @ref allocate.
		/// @param n The number of objects originally allocated.
		void deallocate( T* const ptr, const std::size_t n ) noexcept
		{
			m_pool->deallocate( ptr, n * sizeof( T ), alignof( T ) );
		}

		/// @brief Returns the @ref memory_pool this allocator allocates from.
		[[nodiscard]] memory_pool& pool() const noexcept
		{
			return *m_pool;
		}

	private:
		memory_pool* m_pool;
	};
}
