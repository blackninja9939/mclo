#include "mclo/allocator/arena_allocator.hpp"

#include <algorithm>
#include <limits>
#include <memory>
#include <new>
#include <utility>

namespace mclo
{
	memory_arena::memory_arena( const std::size_t size )
	{
		if ( size > 0 )
		{
			m_head = allocate_chunk( size );
			m_current_chunk = m_head;
			m_current = m_head->begin();
			m_end = m_head->end();
			m_max_chunk_size = size;
		}
	}

	memory_arena::memory_arena( memory_arena&& other ) noexcept
		: m_current( std::exchange( other.m_current, nullptr ) )
		, m_end( std::exchange( other.m_end, nullptr ) )
		, m_current_chunk( std::exchange( other.m_current_chunk, nullptr ) )
		, m_head( std::exchange( other.m_head, nullptr ) )
		, m_max_chunk_size( std::exchange( other.m_max_chunk_size, 0 ) )
#ifndef NDEBUG
		, m_epoch( other.m_epoch )
		, m_chunk_depth( std::exchange( other.m_chunk_depth, 0 ) )
#endif
	{
#ifndef NDEBUG
		++other.m_epoch;
#endif
	}

	memory_arena& memory_arena::operator=( memory_arena&& other ) noexcept
	{
		if ( this != &other )
		{
			// Keep the old chunks alive until the transfer is complete in case they contain other.
			memory_arena old( std::move( *this ) );
			m_current = std::exchange( other.m_current, nullptr );
			m_end = std::exchange( other.m_end, nullptr );
			m_current_chunk = std::exchange( other.m_current_chunk, nullptr );
			m_head = std::exchange( other.m_head, nullptr );
			m_max_chunk_size = std::exchange( other.m_max_chunk_size, 0 );
#ifndef NDEBUG
			m_epoch = other.m_epoch;
			m_chunk_depth = std::exchange( other.m_chunk_depth, 0 );
			++other.m_epoch;
#endif
		}
		return *this;
	}

	void memory_arena::reset() noexcept
	{
		if ( !m_head )
		{
			return;
		}
#if MCLO_ASAN_ENABLED
		poison_from( m_head, m_head->begin() );
#endif
		m_current_chunk = m_head;
		m_current = m_head->begin();
		m_end = m_head->end();
#ifndef NDEBUG
		++m_epoch;
		m_chunk_depth = 0;
#endif
	}

	void memory_arena::reset_consolidate()
	{
		if ( !m_head )
		{
			return;
		}

		// If there is only one chunk, we can just reset the arena and return.
		if ( !m_head->m_next )
		{
			reset();
			return;
		}

		constexpr std::size_t max_chunk_data = std::numeric_limits<std::size_t>::max() - sizeof( chunk );
		std::size_t total_size = 0;
		for ( const chunk* c = m_head; c != nullptr; c = c->m_next )
		{
			if ( c->m_size > max_chunk_data - total_size )
			{
				throw std::bad_alloc();
			}
			total_size += c->m_size;
		}

		// Release existing chunks before allocating the replacement to avoid doubling peak memory usage.
		release();

		chunk* const consolidated = allocate_chunk( total_size );
		m_head = consolidated;
		m_current_chunk = consolidated;
		m_current = consolidated->begin();
		m_end = consolidated->end();
		m_max_chunk_size = total_size;
	}

	void memory_arena::release() noexcept
	{
		chunk* head = m_head;
		while ( head )
		{
			chunk* const next = head->m_next;
#if MCLO_ASAN_ENABLED
			asan_unpoison_memory_region( head->begin(), head->m_size );
#endif
			const std::size_t total_size = sizeof( chunk ) + head->m_size;
			::operator delete( head, total_size, std::align_val_t{ alignof( chunk ) } );
			head = next;
		}

		m_current = nullptr;
		m_end = nullptr;
		m_current_chunk = nullptr;
		m_head = nullptr;
		m_max_chunk_size = 0;
#ifndef NDEBUG
		++m_epoch;
		m_chunk_depth = 0;
#endif
	}

#if MCLO_ASAN_ENABLED
	void memory_arena::poison_from( chunk* const start_chunk, std::byte* const start_pos ) noexcept
	{
		if ( !start_chunk || !m_current_chunk )
		{
			return;
		}

		if ( start_chunk == m_current_chunk )
		{
			poison_tail( start_pos, m_current, m_current_chunk->end() );
			return;
		}

		poison_tail( start_pos, start_chunk->m_used, start_chunk->end() );
		start_chunk->m_used = start_chunk->begin();

		for ( chunk* c = start_chunk->m_next; c != m_current_chunk; c = c->m_next )
		{
			poison_tail( c->begin(), c->m_used, c->end() );
			c->m_used = c->begin();
		}

		poison_tail( m_current_chunk->begin(), m_current, m_current_chunk->end() );
		m_current_chunk->m_used = m_current_chunk->begin();
	}
#endif

	memory_arena::chunk* memory_arena::allocate_chunk( const std::size_t size )
	{
		constexpr std::size_t max_chunk_data = std::numeric_limits<std::size_t>::max() - sizeof( chunk );
		if ( size > max_chunk_data )
		{
			throw std::bad_alloc();
		}

		const std::size_t total_size = sizeof( chunk ) + size;
		void* const raw = ::operator new( total_size, std::align_val_t{ alignof( chunk ) } );
		chunk* const created = std::construct_at( static_cast<chunk*>( raw ), nullptr, size );
#if MCLO_ASAN_ENABLED
		created->m_used = created->begin();
		asan_poison_memory_region( created->begin(), created->m_size );
#endif
		return created;
	}

	void* memory_arena::allocate_slow( const std::size_t size, const std::size_t alignment )
	{
		// First try reusing any unused chunks strictly after m_current_chunk in the chain.
		if ( m_current_chunk )
		{
			chunk* prev = m_current_chunk;
			chunk* candidate = m_current_chunk->m_next;
			while ( candidate )
			{
				std::byte* const begin = candidate->begin();
				std::byte* const end = candidate->end();
				const auto begin_addr = reinterpret_cast<std::uintptr_t>( begin );
				const std::uintptr_t padding =
					mclo::modulo_pow2( std::uintptr_t{ 0 } - begin_addr, static_cast<std::uintptr_t>( alignment ) );
				const std::size_t space = static_cast<std::size_t>( end - begin );

				if ( padding <= space && size <= ( space - padding ) )
				{
#if MCLO_ASAN_ENABLED
					m_current_chunk->m_used = m_current;
#endif
					// Splice candidate right after m_current_chunk so skipped chunks stay reusable later in this epoch.
					if ( prev != m_current_chunk )
					{
						prev->m_next = candidate->m_next;
						candidate->m_next = m_current_chunk->m_next;
						m_current_chunk->m_next = candidate;
					}
					m_current_chunk = candidate;
					std::byte* const result = begin + padding;
					m_current = result + size;
					m_end = end;
#ifndef NDEBUG
					++m_chunk_depth;
#endif
#if MCLO_ASAN_ENABLED
					asan_unpoison_memory_region( result, size );
#endif
					return result;
				}

				prev = candidate;
				candidate = candidate->m_next;
			}
		}

		// No existing free chunk can satisfy the request; allocate a new chunk.
		constexpr std::size_t max_chunk_data = std::numeric_limits<std::size_t>::max() - sizeof( chunk );
		const std::size_t extra_align = alignment > alignof( chunk ) ? ( alignment - alignof( chunk ) ) : 0;
		if ( extra_align > max_chunk_data || size > max_chunk_data - extra_align )
		{
			throw std::bad_alloc();
		}

		const std::size_t min_required = size + extra_align;
		std::size_t next_size = min_required;
		if ( m_max_chunk_size > 0 && m_max_chunk_size <= max_chunk_data / 2 )
		{
			next_size = std::max( min_required, m_max_chunk_size * 2 );
		}

		chunk* const new_chunk = allocate_chunk( next_size );
		m_max_chunk_size = std::max( m_max_chunk_size, next_size );
		if ( !m_current_chunk )
		{
			m_head = new_chunk;
		}
		else
		{
#if MCLO_ASAN_ENABLED
			m_current_chunk->m_used = m_current;
#endif
			// Splice right after m_current_chunk so any smaller skipped chunks remain after it for later reuse.
			new_chunk->m_next = m_current_chunk->m_next;
			m_current_chunk->m_next = new_chunk;
#ifndef NDEBUG
			++m_chunk_depth;
#endif
		}

		m_current_chunk = new_chunk;
		std::byte* const begin = new_chunk->begin();
		const auto begin_addr = reinterpret_cast<std::uintptr_t>( begin );
		const std::uintptr_t padding =
			mclo::modulo_pow2( std::uintptr_t{ 0 } - begin_addr, static_cast<std::uintptr_t>( alignment ) );
		std::byte* const result = begin + padding;
		m_current = result + size;
		m_end = new_chunk->end();
#if MCLO_ASAN_ENABLED
		asan_unpoison_memory_region( result, size );
#endif
		return result;
	}
}
