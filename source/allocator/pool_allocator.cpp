#include "mclo/allocator/pool_allocator.hpp"

#include "mclo/debug/asan.hpp"
#include "mclo/debug/assert.hpp"
#include "mclo/numeric/align.hpp"
#include "mclo/numeric/pow2.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <new>

namespace mclo
{
	memory_pool::memory_pool(
		const std::size_t chunk_count, const std::size_t chunk_size, const std::size_t chunk_alignment
	)
	{
		MCLO_DEBUG_ASSERT( mclo::is_pow2( chunk_alignment ), "Chunk alignment must be a power of 2" );

		m_chunk_alignment = std::max( chunk_alignment, alignof( free_list_node ) );
		const std::size_t min_chunk_size = std::max( chunk_size, sizeof( free_list_node ) );
		if ( min_chunk_size > std::numeric_limits<std::size_t>::max() - ( m_chunk_alignment - 1 ) )
		{
			throw std::bad_alloc();
		}

		m_chunk_size = mclo::align_up( min_chunk_size, m_chunk_alignment );
		m_chunk_count = chunk_count;

		MCLO_DEBUG_ASSERT(
			mclo::is_aligned( m_chunk_size, m_chunk_alignment ), "Chunk size must be a multiple of chunk alignment"
		);

		if ( m_chunk_count == 0 )
		{
			return;
		}

		if ( m_chunk_count > std::numeric_limits<std::size_t>::max() / m_chunk_size )
		{
			throw std::bad_alloc();
		}

		m_data = static_cast<std::byte*>(
			::operator new( m_chunk_size * m_chunk_count, std::align_val_t{ m_chunk_alignment } )
		);

		// Build the initial free list in forward memory order without per-chunk locking/atomics.
		std::byte* ptr = m_data;
		free_list_node* prev = nullptr;
		for ( std::size_t i = 0; i < m_chunk_count; ++i )
		{
			free_list_node* const node = std::construct_at( reinterpret_cast<free_list_node*>( ptr ) );
			if ( prev )
			{
				prev->next = node;
			}
			else
			{
				m_free_head = node;
			}
			prev = node;
			ptr += m_chunk_size;
		}

#if MCLO_ASAN_ENABLED
		asan_poison_memory_region( m_data, m_chunk_size * m_chunk_count );
#endif
	}

	memory_pool::~memory_pool()
	{
		if ( m_data )
		{
#if MCLO_ASAN_ENABLED
			asan_unpoison_memory_region( m_data, m_chunk_size * m_chunk_count );
#endif
			::operator delete( m_data, m_chunk_size * m_chunk_count, std::align_val_t{ m_chunk_alignment } );
		}
	}

	void* memory_pool::allocate( const std::size_t size, const std::size_t alignment )
	{
		MCLO_DEBUG_ASSERT( mclo::is_pow2( alignment ), "Requested alignment must be a power of 2" );

		if ( size > m_chunk_size || alignment > m_chunk_alignment ) [[unlikely]]
		{
			throw std::bad_alloc();
		}

		free_list_node* node = nullptr;
		{
			std::scoped_lock lock( m_mutex );
			node = m_free_head;
			if ( node )
			{
#if MCLO_ASAN_ENABLED
				asan_unpoison_memory_region( node, sizeof( free_list_node ) );
#endif
				m_free_head = node->next;
#if MCLO_ASAN_ENABLED
				std::destroy_at( node );
				if ( size == 0 )
				{
					asan_poison_memory_region( node, sizeof( free_list_node ) );
				}
				else if ( size > sizeof( free_list_node ) )
				{
					asan_unpoison_memory_region( node, size );
				}
#endif
			}
		}

		if ( !node ) [[unlikely]]
		{
			throw std::bad_alloc();
		}

#if !MCLO_ASAN_ENABLED
		std::destroy_at( node );
#endif
		return static_cast<void*>( node );
	}

	void memory_pool::deallocate(
		void* const ptr, [[maybe_unused]] const std::size_t size, [[maybe_unused]] const std::size_t alignment
	) noexcept
	{
		if ( !ptr ) [[unlikely]]
		{
			return;
		}

		MCLO_DEBUG_ASSERT( mclo::is_pow2( alignment ), "Deallocated alignment must be a power of 2" );
		MCLO_DEBUG_ASSERT( size <= m_chunk_size, "Deallocated size exceeds chunk size" );
		MCLO_DEBUG_ASSERT( alignment <= m_chunk_alignment, "Deallocated alignment exceeds chunk alignment" );
		MCLO_DEBUG_ASSERT(
			m_data != nullptr && reinterpret_cast<std::uintptr_t>( ptr ) >= reinterpret_cast<std::uintptr_t>( m_data )
				&& reinterpret_cast<std::uintptr_t>( ptr )
					< ( reinterpret_cast<std::uintptr_t>( m_data ) + m_chunk_size * m_chunk_count )
				&& ( ( reinterpret_cast<std::uintptr_t>( ptr ) - reinterpret_cast<std::uintptr_t>( m_data ) )
					 % m_chunk_size )
					== 0,
			"Pointer does not belong to this memory_pool"
		);

		std::scoped_lock lock( m_mutex );
#if MCLO_ASAN_ENABLED
		MCLO_DEBUG_ASSERT( size == 0 || !asan_address_is_poisoned( ptr ), "Double free detected in memory_pool" );
		asan_unpoison_memory_region( ptr, sizeof( free_list_node ) );
#endif
		free_list_node* const node = std::construct_at( static_cast<free_list_node*>( ptr ), m_free_head );
		m_free_head = node;
#if MCLO_ASAN_ENABLED
		asan_poison_memory_region( node, m_chunk_size );
#endif
	}
}
