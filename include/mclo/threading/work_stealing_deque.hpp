#pragma once

#include "mclo/numeric/align.hpp"
#include "mclo/platform/warnings.hpp"

#include <algorithm>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <new>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

namespace mclo
{
	MCLO_DISABLE_WARNINGS( MCLO_WARNING_ALIGNMENT_PADDING )
	/// @brief A lock-free work-stealing deque for managing data between multiple threads.
	/// @details Based on the Chase-Lev work-stealing deque algorithm including the weak memory models fixes from
	/// Nhat Minh Le, Antoniu Pop, Albert Cohen, and Francesco Zappa Nardelli. Internally stores each ring slot in a
	/// @c std::atomic<T> (accessed with relaxed ordering) so speculative loads in @ref steal cannot form a C++ data
	/// race against concurrent wrap-around stores by the owning thread.
	/// @tparam T A nothrow default constructible type for which @c std::atomic<T> is always lock-free.
	template <typename T>
	class work_stealing_deque
	{
	public:
		static_assert( std::is_trivially_destructible_v<T>, "T must be trivially destructible" );
		static_assert( std::is_trivially_copyable_v<T>, "T must be trivially copyable" );
		static_assert( std::is_nothrow_default_constructible_v<T>, "T must be nothrow default constructible" );
		static_assert( std::atomic<T>::is_always_lock_free, "Deque slots must be lock-free" );

		/// @brief Construct a new work stealing deque object.
		/// @param capacity The initial capacity of the deque. Will be rounded up to the next power of two (minimum 1).
		/// @throws std::length_error If the rounded capacity exceeds the maximum ring size.
		explicit work_stealing_deque( const std::size_t capacity = 1024 )
			: m_storage( nullptr )
		{
			m_old_storages.reserve( 16 );
			m_storage.store( allocate_storage( capacity ), std::memory_order_relaxed );
		}

		work_stealing_deque( const work_stealing_deque& ) = delete;
		work_stealing_deque& operator=( const work_stealing_deque& ) = delete;
		work_stealing_deque( work_stealing_deque&& ) = delete;
		work_stealing_deque& operator=( work_stealing_deque&& ) = delete;

		~work_stealing_deque()
		{
			deallocate_storage( m_storage.load( std::memory_order_relaxed ) );
		}

		/// @brief Get the current capacity of the deque.
		/// @return The approximate capacity of the deque.
		/// @warning This capacity is approximate as other threads may be modifying the deque concurrently.
		[[nodiscard]] std::size_t capacity() const noexcept
		{
			return m_storage.load( std::memory_order_acquire )->capacity();
		}

		/// @brief Get the current size of the deque.
		/// @return The approximate size of the deque.
		/// @warning This size is approximate as other threads may be modifying the deque concurrently.
		[[nodiscard]] std::size_t size() const noexcept
		{
			const std::int64_t bottom = m_bottom.load( std::memory_order_relaxed );
			const std::int64_t top = m_top.load( std::memory_order_relaxed );
			return ( bottom >= top ) ? static_cast<std::size_t>( bottom - top ) : 0;
		}

		/// @brief Check if the deque is empty.
		/// @return If the deque is potentially empty.
		/// @warning This check is approximate as other threads may be modifying the deque concurrently.
		[[nodiscard]] bool empty() const noexcept
		{
			const std::int64_t bottom = m_bottom.load( std::memory_order_relaxed );
			const std::int64_t top = m_top.load( std::memory_order_relaxed );
			return bottom <= top;
		}

		/// @brief Push a value onto the deque.
		/// @details Will resize the internal storage if full. Old storage is only deleted on destruction of the deque.
		/// @param value The value to push.
		/// @throws std::length_error If the deque cannot grow beyond its maximum ring size.
		/// @warning Can only be called by the thread owning the deque.
		void push( T value )
		{
			const std::int64_t bottom = m_bottom.load( std::memory_order_relaxed );
			const std::int64_t top = m_top.load( std::memory_order_acquire );
			ring_storage* storage = m_storage.load( std::memory_order_relaxed );

			// Full, need to resize
			if ( storage->capacity() - 1 < static_cast<std::size_t>( bottom - top ) )
			{
				std::unique_ptr<ring_storage, deleter> new_storage( storage->resize( bottom, top ) );
				m_old_storages.emplace_back( storage );
				storage = new_storage.release();
				m_storage.store( storage, std::memory_order_release );
			}

			// The release fence also publishes the slot to thieves reading a later relaxed bottom store in pop.
			// Since C++20 those stores would not extend a release store's release sequence.
			storage->store( bottom, value );
			std::atomic_thread_fence( std::memory_order_release );
			m_bottom.store( bottom + 1, std::memory_order_relaxed );
		}

		/// @brief Pop a value from the deque.
		/// @return The popped value, or std::nullopt if the deque is empty.
		/// @warning Can only be called by the thread owning the deque.
		[[nodiscard]] std::optional<T> pop() noexcept
		{
			const std::int64_t bottom = m_bottom.load( std::memory_order_relaxed ) - 1;
			ring_storage* storage = m_storage.load( std::memory_order_relaxed );

			// Claims bottom so cannot be stolen and synchronizes with stealing threads
			m_bottom.store( bottom, std::memory_order_relaxed );
			std::atomic_thread_fence( std::memory_order_seq_cst );

			std::int64_t top = m_top.load( std::memory_order_relaxed );

			std::optional<T> result;

			// Not empty
			if ( top <= bottom )
			{
				// Load the potential value
				result.emplace( storage->load( bottom ) );

				// If last item we can race with steal
				if ( top == bottom )
				{
					if ( !m_top.compare_exchange_strong(
							 top, top + 1, std::memory_order_seq_cst, std::memory_order_relaxed
						 ) )
					{
						// We lost the race, clear out the result
						result.reset();
					}

					m_bottom.store( bottom + 1, std::memory_order_relaxed );
				}
			}
			else
			{
				// Was empty
				m_bottom.store( bottom + 1, std::memory_order_relaxed );
			}

			return result;
		}

		/// @brief Steal a value from the deque.
		/// @return The stolen value, or std::nullopt if the deque is empty.
		/// @warning Can be called by any thread.
		[[nodiscard]] std::optional<T> steal() noexcept
		{
			std::int64_t top = m_top.load( std::memory_order_acquire );

			std::atomic_thread_fence( std::memory_order_seq_cst );

			const std::int64_t bottom = m_bottom.load( std::memory_order_acquire );

			std::optional<T> result;

			if ( top < bottom )
			{
				ring_storage* storage = m_storage.load( std::memory_order_acquire );
				result.emplace( storage->load( top ) );

				// Can race with pop
				if ( !m_top.compare_exchange_strong(
						 top, top + 1, std::memory_order_seq_cst, std::memory_order_relaxed
					 ) )
				{
					// We lost the race, clear out the result
					result.reset();
				}
			}

			return result;
		}

	private:
		using slot_type = std::atomic<T>;

		/// @brief Internal ring storage for the deque.
		/// @details The header and atomic slot array share a single allocation.
		/// @warning Must be allocated with allocate_storage and deallocated with deallocate_storage.
		class ring_storage
		{
		public:
			ring_storage( const std::size_t pow2_capacity, slot_type* const slots ) noexcept
				: m_mask( pow2_capacity - 1 )
				, m_slots( slots )
			{
			}

			~ring_storage()
			{
				std::destroy_n( m_slots, capacity() );
			}

			void store( const std::int64_t index, const T value ) noexcept
			{
				m_slots[ static_cast<std::size_t>( index ) & m_mask ].store( value, std::memory_order_relaxed );
			}

			[[nodiscard]] T load( const std::int64_t index ) const noexcept
			{
				return m_slots[ static_cast<std::size_t>( index ) & m_mask ].load( std::memory_order_relaxed );
			}

			[[nodiscard]] std::size_t capacity() const noexcept
			{
				return m_mask + 1;
			}

			[[nodiscard]] ring_storage* resize( const std::int64_t bottom, const std::int64_t top ) const
			{
				ring_storage* new_storage = allocate_storage( capacity() * 2 );
				for ( std::int64_t i = top; i != bottom; ++i )
				{
					new_storage->store( i, load( i ) );
				}
				return new_storage;
			}

		private:
			std::size_t m_mask;
			slot_type* m_slots;
		};

		static constexpr std::size_t ring_storage_alignment = std::max( alignof( ring_storage ), alignof( slot_type ) );
		static constexpr std::size_t ring_storage_data_offset =
			align_up( sizeof( ring_storage ), alignof( slot_type ) );
		static constexpr std::size_t max_capacity = std::bit_floor(
			( static_cast<std::size_t>( std::numeric_limits<std::ptrdiff_t>::max() ) - ring_storage_data_offset )
			/ sizeof( slot_type )
		);

		[[nodiscard]] static ring_storage* allocate_storage( std::size_t capacity )
		{
			// The header leaves enough headroom that doubling any existing capacity fits in size_t.
			if ( capacity > max_capacity )
			{
				throw std::length_error( "work_stealing_deque capacity exceeds maximum ring size" );
			}
			capacity = std::bit_ceil( capacity );

			const std::size_t memory_size = ring_storage_data_offset + ( sizeof( slot_type ) * capacity );

			void* ptr = ::operator new( memory_size, std::align_val_t( ring_storage_alignment ) );
			auto* allocation = ::new ( ptr ) std::byte[ memory_size ];
			auto* slots = ::new ( allocation + ring_storage_data_offset ) slot_type[ capacity ]();
			return ::new ( allocation ) ring_storage( capacity, slots );
		}

		static void deallocate_storage( ring_storage* storage ) noexcept
		{
			std::destroy_at( storage );
			::operator delete( storage, std::align_val_t( ring_storage_alignment ) );
		}

		struct deleter
		{
			void operator()( ring_storage* storage ) const noexcept
			{
				deallocate_storage( storage );
			}
		};

		alignas( std::hardware_destructive_interference_size ) std::atomic_int64_t m_top{ 0 };
		alignas( std::hardware_destructive_interference_size ) std::atomic_int64_t m_bottom{ 0 };
		alignas( std::hardware_destructive_interference_size ) std::atomic<ring_storage*> m_storage;
		std::vector<std::unique_ptr<ring_storage, deleter>> m_old_storages;
	};
	MCLO_RESTORE_WARNINGS
}
