#pragma once

#include "mclo/debug/asan.hpp"
#include "mclo/debug/assert.hpp"
#include "mclo/memory/page_size.hpp"
#include "mclo/memory/virtual_memory.hpp"
#include "mclo/numeric/align.hpp"
#include "mclo/utility/synth_three_way.hpp"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <limits>
#include <memory>
#include <new>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace mclo
{
	/// @brief A contiguous dynamic array backed by a reserved virtual memory region that grows without relocating
	/// elements.
	/// @details Reserves a fixed upper bound of virtual address space up front and commits pages on demand as
	/// elements are appended. Because the base address never changes during growth:
	/// - Pointers, references, and iterators to existing elements are never invalidated by @ref push_back,
	///   @ref emplace_back, @ref reserve, @ref resize (when growing), or @ref shrink_to_fit.
	/// - Non-movable and non-copyable types can be stored directly via @ref emplace_back and @ref resize without
	///   sacrificing contiguous storage.
	/// - Growth incurs no element copy/move overhead and no temporary 2x memory spike.
	/// If element construction throws during growth, the size and committed capacity are restored.
	/// @tparam T A complete, cv-unqualified object type with a non-throwing destructor and alignment no greater
	/// than @ref page_size.
	template <typename T>
		requires std::is_object_v<T> && std::same_as<T, std::remove_cv_t<T>> && requires { sizeof( T ); }
	&& std::destructible<T>
	class virtual_vector
	{
	public:
		using value_type = T;
		using size_type = std::size_t;
		using difference_type = std::ptrdiff_t;
		using reference = value_type&;
		using const_reference = const value_type&;
		using pointer = value_type*;
		using const_pointer = const value_type*;
		using iterator = pointer;
		using const_iterator = const_pointer;
		using reverse_iterator = std::reverse_iterator<iterator>;
		using const_reverse_iterator = std::reverse_iterator<const_iterator>;

		/// @brief Constructs an empty vector with no virtual memory reservation (@ref max_size is zero).
		constexpr virtual_vector() noexcept = default;

		/// @brief Constructs an empty vector with virtual address space reserved for up to @p max_capacity elements.
		/// @details No pages are committed until elements are added or @ref reserve is called.
		/// @param max_capacity The maximum number of elements the vector can hold. If zero, no
		/// reservation is made.
		/// @param commit_granularity Byte granularity for committing pages when growing (rounded up to a multiple of
		/// @ref page_size). Defaults to @ref allocation_granularity.
		/// @throws std::bad_alloc If the virtual address reservation overflows or fails.
		/// @pre @p commit_granularity must be greater than zero.
		explicit virtual_vector(
			const size_type max_capacity, const size_type commit_granularity = allocation_granularity()
		)
		{
			MCLO_DEBUG_ASSERT( commit_granularity > 0, "Commit granularity must be greater than zero" );

			if ( max_capacity == 0 )
			{
				return;
			}

			const size_type ps = page_size();
			MCLO_ASSERT( alignof( T ) <= ps, "Element alignment exceeds system page size" );

			if ( max_capacity > std::numeric_limits<size_type>::max() / sizeof( T ) ) [[unlikely]]
			{
				throw std::bad_alloc();
			}

			const size_type required_bytes = max_capacity * sizeof( T );
			expected<virtual_memory_region, std::error_code> reserved = virtual_memory_reserve( required_bytes );
			if ( !reserved ) [[unlikely]]
			{
				throw std::bad_alloc();
			}

			m_region = std::move( *reserved );
			m_max_capacity = max_capacity;

			const size_type clamped_granularity = std::max( commit_granularity, ps );
			if ( clamped_granularity > std::numeric_limits<size_type>::max() - ( ps - 1 ) )
			{
				m_commit_granularity = m_region.size();
			}
			else
			{
				m_commit_granularity = std::min( align_up( clamped_granularity, ps ), m_region.size() );
			}
		}

		virtual_vector( const virtual_vector& ) = delete;
		virtual_vector& operator=( const virtual_vector& ) = delete;

		/// @brief Move-constructs a vector, transferring ownership of @p other's virtual memory region in O(1).
		/// @details Pointers, references, and iterators to elements of @p other remain valid and refer to elements of
		/// @c *this.
		/// @param other The vector to move from; left empty with zero reservation afterwards.
		virtual_vector( virtual_vector&& other ) noexcept
			: m_region( std::move( other.m_region ) )
			, m_size( std::exchange( other.m_size, 0 ) )
			, m_committed_bytes( std::exchange( other.m_committed_bytes, 0 ) )
			, m_max_capacity( std::exchange( other.m_max_capacity, 0 ) )
			, m_commit_granularity( std::exchange( other.m_commit_granularity, 0 ) )
		{
		}

		/// @brief Move-assigns a vector, destroying existing elements and taking ownership of @p other's reservation.
		/// @details The transfer takes constant time. Destroying the previous elements takes linear time for
		/// non-trivially destructible types.
		/// @param other The vector to move from; left empty with zero reservation afterwards.
		/// @return Reference to @c *this.
		virtual_vector& operator=( virtual_vector&& other ) noexcept
		{
			// The source object may itself reside in the storage being replaced.
			virtual_vector incoming( std::move( other ) );
			swap( incoming );
			return *this;
		}

		/// @brief Destroys all constructed elements and releases the virtual memory reservation.
		~virtual_vector()
		{
			clear();
			annotate_page_range( 0, m_committed_bytes, false );
		}

		/// @brief Accesses the element at @p index with bounds checking.
		/// @param index Zero-based index of the element.
		/// @return Reference to the element at @p index.
		/// @throws std::out_of_range If @p index >= @ref size.
		[[nodiscard]] reference at( const size_type index )
		{
			if ( index >= m_size ) [[unlikely]]
			{
				throw std::out_of_range( "virtual_vector index out of range" );
			}
			return data()[ index ];
		}

		/// @brief Accesses the element at @p index with bounds checking.
		/// @param index Zero-based index of the element.
		/// @return Const reference to the element at @p index.
		/// @throws std::out_of_range If @p index >= @ref size.
		[[nodiscard]] const_reference at( const size_type index ) const
		{
			if ( index >= m_size ) [[unlikely]]
			{
				throw std::out_of_range( "virtual_vector index out of range" );
			}
			return data()[ index ];
		}

		/// @brief Accesses the element at @p index without bounds checking.
		/// @param index Zero-based index of the element.
		/// @return Reference to the element at @p index.
		/// @pre @p index < @ref size.
		[[nodiscard]] reference operator[]( const size_type index ) noexcept
		{
			MCLO_DEBUG_ASSERT( index < m_size, "Index out of range" );
			return data()[ index ];
		}

		/// @brief Accesses the element at @p index without bounds checking.
		/// @param index Zero-based index of the element.
		/// @return Const reference to the element at @p index.
		/// @pre @p index < @ref size.
		[[nodiscard]] const_reference operator[]( const size_type index ) const noexcept
		{
			MCLO_DEBUG_ASSERT( index < m_size, "Index out of range" );
			return data()[ index ];
		}

		/// @brief Returns a reference to the first element.
		/// @pre The vector must not be empty.
		[[nodiscard]] reference front() noexcept
		{
			MCLO_DEBUG_ASSERT( m_size > 0, "virtual_vector is empty" );
			return data()[ 0 ];
		}

		/// @brief Returns a const reference to the first element.
		/// @pre The vector must not be empty.
		[[nodiscard]] const_reference front() const noexcept
		{
			MCLO_DEBUG_ASSERT( m_size > 0, "virtual_vector is empty" );
			return data()[ 0 ];
		}

		/// @brief Returns a reference to the last element.
		/// @pre The vector must not be empty.
		[[nodiscard]] reference back() noexcept
		{
			MCLO_DEBUG_ASSERT( m_size > 0, "virtual_vector is empty" );
			return data()[ m_size - 1 ];
		}

		/// @brief Returns a const reference to the last element.
		/// @pre The vector must not be empty.
		[[nodiscard]] const_reference back() const noexcept
		{
			MCLO_DEBUG_ASSERT( m_size > 0, "virtual_vector is empty" );
			return data()[ m_size - 1 ];
		}

		/// @brief Returns a pointer to the underlying contiguous element storage, or @c nullptr if no reservation
		/// exists.
		[[nodiscard]] pointer data() noexcept
		{
			return reinterpret_cast<pointer>( m_region.data() );
		}

		/// @brief Returns a const pointer to the underlying contiguous element storage, or @c nullptr if no reservation
		/// exists.
		[[nodiscard]] const_pointer data() const noexcept
		{
			return reinterpret_cast<const_pointer>( m_region.data() );
		}

		/// @brief Returns an iterator to the first element.
		[[nodiscard]] iterator begin() noexcept
		{
			return data();
		}

		/// @brief Returns a const iterator to the first element.
		[[nodiscard]] const_iterator begin() const noexcept
		{
			return data();
		}

		/// @brief Returns a const iterator to the first element.
		[[nodiscard]] const_iterator cbegin() const noexcept
		{
			return data();
		}

		/// @brief Returns an iterator past the last element.
		[[nodiscard]] iterator end() noexcept
		{
			return data() + m_size;
		}

		/// @brief Returns a const iterator past the last element.
		[[nodiscard]] const_iterator end() const noexcept
		{
			return data() + m_size;
		}

		/// @brief Returns a const iterator past the last element.
		[[nodiscard]] const_iterator cend() const noexcept
		{
			return data() + m_size;
		}

		/// @brief Returns a reverse iterator to the last element.
		[[nodiscard]] reverse_iterator rbegin() noexcept
		{
			return reverse_iterator( end() );
		}

		/// @brief Returns a const reverse iterator to the last element.
		[[nodiscard]] const_reverse_iterator rbegin() const noexcept
		{
			return const_reverse_iterator( end() );
		}

		/// @brief Returns a const reverse iterator to the last element.
		[[nodiscard]] const_reverse_iterator crbegin() const noexcept
		{
			return const_reverse_iterator( cend() );
		}

		/// @brief Returns a reverse iterator before the first element.
		[[nodiscard]] reverse_iterator rend() noexcept
		{
			return reverse_iterator( begin() );
		}

		/// @brief Returns a const reverse iterator before the first element.
		[[nodiscard]] const_reverse_iterator rend() const noexcept
		{
			return const_reverse_iterator( begin() );
		}

		/// @brief Returns a const reverse iterator before the first element.
		[[nodiscard]] const_reverse_iterator crend() const noexcept
		{
			return const_reverse_iterator( cbegin() );
		}

		/// @brief Returns @c true if the vector contains no elements.
		[[nodiscard]] bool empty() const noexcept
		{
			return m_size == 0;
		}

		/// @brief Returns the number of constructed elements currently in the vector.
		[[nodiscard]] size_type size() const noexcept
		{
			return m_size;
		}

		/// @brief Returns the number of elements that fit in currently committed pages without committing more, clamped
		/// to @ref max_size.
		[[nodiscard]] size_type capacity() const noexcept
		{
			return std::min( m_committed_bytes / sizeof( T ), m_max_capacity );
		}

		/// @brief Returns the maximum number of elements the vector can hold, as requested at construction.
		[[nodiscard]] size_type max_size() const noexcept
		{
			return m_max_capacity;
		}

		/// @brief Returns the number of bytes committed for use by the vector.
		/// @note This is not a measure of resident memory. On POSIX, commitment grants read/write access without
		/// guaranteeing physical backing or swap space.
		[[nodiscard]] size_type committed_bytes() const noexcept
		{
			return m_committed_bytes;
		}

		/// @brief Returns the total number of bytes reserved in virtual address space (rounded up to OS page size).
		[[nodiscard]] size_type reserved_bytes() const noexcept
		{
			return m_region.size();
		}

		/// @brief Ensures that pages are committed for at least @p new_capacity elements.
		/// @details Does not relocate existing elements or invalidate any pointers, references, or iterators.
		/// @param new_capacity The minimum element capacity to commit.
		/// @throws std::length_error If @p new_capacity exceeds @ref max_size.
		/// @throws std::bad_alloc If committing additional pages fails.
		void reserve( const size_type new_capacity )
		{
			ensure_committed_for( new_capacity );
		}

		/// @brief Attempts to decommit trailing unused full pages without moving any elements.
		/// @details Preserves the virtual address reservation (@ref max_size is unchanged) and does not invalidate
		/// pointers, references, or iterators to live elements.
		void shrink_to_fit() noexcept
		{
			if ( m_committed_bytes == 0 )
			{
				return;
			}

			const size_type used_bytes = m_size * sizeof( T );
			const size_type keep_bytes = used_bytes == 0 ? 0 : align_up( used_bytes, page_size() );
			if ( keep_bytes < m_committed_bytes )
			{
				const size_type to_decommit = m_committed_bytes - keep_bytes;
				annotate_page_range( keep_bytes, to_decommit, false );
				if ( !m_region.decommit( keep_bytes, to_decommit ) )
				{
					// A failed protection change can affect part of the range. Only retain writable capacity.
					if ( m_region.commit( keep_bytes, to_decommit ) )
					{
						annotate_page_range( keep_bytes, to_decommit, true );
						return;
					}
				}
				m_committed_bytes = keep_bytes;
			}
		}

		/// @brief Destroys all elements, leaving @ref size at zero while retaining committed pages for reuse.
		/// @note Call @ref shrink_to_fit after @ref clear to request that the operating system reclaim unused pages.
		void clear() noexcept
		{
			if ( m_size > 0 )
			{
				const size_type old_size = m_size;
				std::destroy( data(), data() + m_size );
				m_size = 0;
				annotate_contiguous_container( old_size, 0 );
			}
		}

		/// @brief Constructs an element in place at the end of the vector, committing additional pages if needed.
		/// @details Never moves existing elements or invalidates pointers, references, or iterators to them. Works with
		/// non-movable and non-copyable types.
		/// @tparam Args Constructor argument types forwarded to @p T.
		/// @param args Arguments forwarded to construct the new element.
		/// @return Reference to the newly constructed element.
		/// @throws std::length_error If @ref size is already equal to @ref max_size.
		/// @throws std::bad_alloc If committing additional pages fails.
		template <typename... Args>
		reference emplace_back( Args&&... args )
		{
			if ( m_size == m_max_capacity ) [[unlikely]]
			{
				throw std::length_error( "virtual_vector capacity exceeds max_size" );
			}
			grow_to( m_size + 1, [ & ]( pointer first, pointer ) {
				std::construct_at( first, std::forward<Args>( args )... );
			} );
			return back();
		}

		/// @brief Appends a copy of @p value to the end of the vector, committing additional pages if needed.
		/// @param value The value to copy.
		/// @throws std::length_error If @ref size is already equal to @ref max_size.
		/// @throws std::bad_alloc If committing additional pages fails.
		void push_back( const T& value )
			requires std::is_copy_constructible_v<T>
		{
			emplace_back( value );
		}

		/// @brief Appends @p value to the end of the vector by moving, committing additional pages if needed.
		/// @param value The value to move.
		/// @throws std::length_error If @ref size is already equal to @ref max_size.
		/// @throws std::bad_alloc If committing additional pages fails.
		void push_back( T&& value )
			requires std::is_move_constructible_v<T>
		{
			emplace_back( std::move( value ) );
		}

		/// @brief Destroys the last element in the vector.
		/// @pre The vector must not be empty.
		void pop_back() noexcept
		{
			MCLO_DEBUG_ASSERT( m_size > 0, "virtual_vector is empty" );
			const size_type old_size = m_size;
			--m_size;
			std::destroy_at( data() + m_size );
			annotate_contiguous_container( old_size, m_size );
		}

		/// @brief Resizes the vector to contain @p count elements, value-initializing any newly added elements.
		/// @details When growing, does not relocate existing elements or invalidate pointers, references, or iterators.
		/// @param count The desired number of elements.
		/// @throws std::length_error If @p count exceeds @ref max_size.
		/// @throws std::bad_alloc If committing additional pages fails.
		void resize( const size_type count )
			requires std::default_initializable<T>
		{
			if ( count < m_size )
			{
				const size_type old_size = m_size;
				std::destroy( data() + count, data() + m_size );
				m_size = count;
				annotate_contiguous_container( old_size, count );
			}
			else if ( count > m_size )
			{
				grow_to( count, []( pointer first, pointer last ) {
					std::uninitialized_value_construct( first, last );
				} );
			}
		}

		/// @brief Resizes the vector to contain @p count elements, initializing any newly added elements as copies of
		/// @p value.
		/// @details When growing, does not relocate existing elements or invalidate pointers, references, or iterators.
		/// @param count The desired number of elements.
		/// @param value The value to copy into newly added elements.
		/// @throws std::length_error If @p count exceeds @ref max_size.
		/// @throws std::bad_alloc If committing additional pages fails.
		void resize( const size_type count, const T& value )
			requires std::is_copy_constructible_v<T>
		{
			if ( count < m_size )
			{
				const size_type old_size = m_size;
				std::destroy( data() + count, data() + m_size );
				m_size = count;
				annotate_contiguous_container( old_size, count );
			}
			else if ( count > m_size )
			{
				grow_to( count, [ &value ]( pointer first, pointer last ) {
					std::uninitialized_fill( first, last, value );
				} );
			}
		}

		/// @brief Swaps the contents and virtual memory reservations of two vectors in O(1).
		/// @param other The vector to swap with.
		void swap( virtual_vector& other ) noexcept
		{
			m_region.swap( other.m_region );
			std::swap( m_size, other.m_size );
			std::swap( m_committed_bytes, other.m_committed_bytes );
			std::swap( m_max_capacity, other.m_max_capacity );
			std::swap( m_commit_granularity, other.m_commit_granularity );
		}

		/// @brief Swaps the contents and virtual memory reservations of two vectors in O(1).
		/// @param lhs The first vector.
		/// @param rhs The second vector.
		friend void swap( virtual_vector& lhs, virtual_vector& rhs ) noexcept
		{
			lhs.swap( rhs );
		}

	private:
#if MCLO_ASAN_ENABLED
		void annotate_contiguous_container( const size_type old_size, const size_type new_size ) const noexcept
		{
			if ( m_committed_bytes > 0 )
			{
				const std::byte* const beg = m_region.data();
				asan_annotate_contiguous_container(
					beg, beg + m_committed_bytes, beg + old_size * sizeof( T ), beg + new_size * sizeof( T )
				);
			}
		}

		void annotate_page_range( const size_type offset, const size_type bytes, const bool poison ) const noexcept
		{
			if ( bytes > 0 )
			{
				const std::byte* const beg = m_region.data() + offset;
				const std::byte* const end = beg + bytes;
				asan_annotate_contiguous_container( beg, end, poison ? end : beg, poison ? beg : end );
			}
		}

		struct [[nodiscard]] asan_grow_guard
		{
			virtual_vector* vec;
			const size_type old_size;
			const size_type target_size;

			asan_grow_guard( virtual_vector* const v, const size_type target ) noexcept
				: vec( v )
				, old_size( v->m_size )
				, target_size( target )
			{
				vec->annotate_contiguous_container( old_size, target_size );
			}

			~asan_grow_guard()
			{
				if ( vec )
				{
					vec->annotate_contiguous_container( target_size, old_size );
				}
			}

			void release() noexcept
			{
				vec = nullptr;
			}
		};
#else
		static constexpr void annotate_contiguous_container( size_type, size_type ) noexcept
		{
		}

		static constexpr void annotate_page_range( size_type, size_type, bool ) noexcept
		{
		}

		struct [[nodiscard]] asan_grow_guard
		{
			constexpr asan_grow_guard( virtual_vector*, size_type ) noexcept
			{
			}

			static constexpr void release() noexcept
			{
			}
		};
#endif

		struct [[nodiscard]] commit_guard
		{
			virtual_vector* vec;
			const size_type old_bytes;

			~commit_guard()
			{
				if ( vec )
				{
					// Recommit before reuse even if the OS cannot reclaim the pages during unwinding.
					const size_type added = std::exchange( vec->m_committed_bytes, old_bytes ) - old_bytes;
					vec->annotate_page_range( old_bytes, added, false );
					( void )vec->m_region.decommit( old_bytes, added );
				}
			}

			void release() noexcept
			{
				vec = nullptr;
			}
		};

		template <typename Construct>
		void grow_to( const size_type count, Construct construct )
		{
			if ( count > capacity() ) [[unlikely]]
			{
				const size_type old_bytes = m_committed_bytes;
				ensure_committed_for( count );
				commit_guard commit_rollback{ this, old_bytes };
				asan_grow_guard asan_rollback{ this, count };
				construct( end(), data() + count );
				asan_rollback.release();
				commit_rollback.release();
			}
			else
			{
				asan_grow_guard asan_rollback{ this, count };
				construct( end(), data() + count );
				asan_rollback.release();
			}
			m_size = count;
		}

		void ensure_committed_for( const size_type target_count )
		{
			if ( target_count > m_max_capacity ) [[unlikely]]
			{
				throw std::length_error( "virtual_vector capacity exceeds max_size" );
			}

			const size_type required_bytes = target_count * sizeof( T );
			if ( required_bytes <= m_committed_bytes ) [[likely]]
			{
				return;
			}

			MCLO_DEBUG_ASSERT( m_commit_granularity > 0, "Commit granularity must be greater than zero" );

			const size_type delta = required_bytes - m_committed_bytes;
			const size_type remaining = m_region.size() - m_committed_bytes;
			size_type to_commit = delta;
			if ( const size_type rem = delta % m_commit_granularity; rem != 0 )
			{
				const size_type pad = m_commit_granularity - rem;
				to_commit = ( pad > remaining - delta ) ? remaining : ( delta + pad );
			}
			to_commit = std::min( to_commit, remaining );

			if ( !m_region.commit( m_committed_bytes, to_commit ) ) [[unlikely]]
			{
				throw std::bad_alloc();
			}

			annotate_page_range( m_committed_bytes, to_commit, true );
			m_committed_bytes += to_commit;
		}

		virtual_memory_region m_region;
		size_type m_size = 0;
		size_type m_committed_bytes = 0;
		size_type m_max_capacity = 0;
		size_type m_commit_granularity = 0;
	};

	/// @brief Compares two @ref virtual_vector instances for element-wise equality.
	template <typename T>
	[[nodiscard]] bool operator==( const virtual_vector<T>& lhs, const virtual_vector<T>& rhs )
	{
		return std::equal( lhs.begin(), lhs.end(), rhs.begin(), rhs.end() );
	}

	/// @brief Lexicographically compares two @ref virtual_vector instances.
	template <typename T>
	[[nodiscard]] mclo::synth_three_way_result<T> operator<=>(
		const virtual_vector<T>& lhs, const virtual_vector<T>& rhs
	)
	{
		return std::lexicographical_compare_three_way(
			lhs.begin(), lhs.end(), rhs.begin(), rhs.end(), mclo::synth_three_way{}
		);
	}
}
