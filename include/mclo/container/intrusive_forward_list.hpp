#pragma once

#include "mclo/container/detail/intrusive_forward_list_iterator.hpp"
#include "mclo/container/intrusive_forward_list_hook.hpp"
#include "mclo/debug/assert.hpp"

#include <concepts>
#include <functional>
#include <iterator>
#include <memory>
#include <ranges>
#include <type_traits>
#include <utility>

namespace mclo
{
	/// @brief Non-owning intrusive singly linked list mirroring @c std::forward_list.
	/// @details Elements must derive from @ref intrusive_forward_list_hook<Tag>. The list performs no allocations and
	/// never destroys its elements; destroying or clearing the list merely unlinks all nodes.
	/// @tparam T The element type, derived from @ref intrusive_forward_list_hook<Tag>.
	/// @tparam Tag Optional tag type allowing an element to belong to multiple lists simultaneously.
	/// @warning Elements must outlive their membership in the list and may only belong to one list per @p Tag at a
	/// time.
	template <typename T, typename Tag = void>
	class intrusive_forward_list
	{
		using hook_type = intrusive_forward_list_hook<Tag>;
		static_assert( std::derived_from<T, hook_type>, "T must be derived from the intrusive list hook" );

		static_assert(
			std::is_object_v<T>,
			"The C++ Standard forbids containers of non-object types "
			"because of [container.requirements]."
		);

	public:
		using value_type = T;
		using size_type = std::size_t;
		using difference_type = std::ptrdiff_t;
		using reference = value_type&;
		using const_reference = const value_type&;
		using pointer = value_type*;
		using const_pointer = const value_type*;
		using iterator = intrusive_forward_list_iterator<T, Tag>;
		using const_iterator = intrusive_forward_list_iterator<const T, Tag>;

		/// @brief Constructs an empty intrusive forward list.
		constexpr intrusive_forward_list() noexcept = default;

		intrusive_forward_list( const intrusive_forward_list& other ) = delete;
		intrusive_forward_list& operator=( const intrusive_forward_list& other ) = delete;

		/// @brief Move-constructs by transferring the linked chain from @p other.
		constexpr intrusive_forward_list( intrusive_forward_list&& other ) noexcept
		{
			m_head.m_next = std::exchange( other.m_head.m_next, nullptr );
		}

		/// @brief Move-assigns by clearing this list and transferring the linked chain from @p other.
		constexpr intrusive_forward_list& operator=( intrusive_forward_list&& other ) noexcept
		{
			if ( this != &other )
			{
				clear();
				m_head.m_next = std::exchange( other.m_head.m_next, nullptr );
			}
			return *this;
		}

		/// @brief Constructs a list linking the elements in [@p first, @p last).
		template <std::input_iterator It, std::sentinel_for<It> Sentinel>
			requires( std::same_as<reference, std::iter_reference_t<It>> )
		constexpr intrusive_forward_list( It first, Sentinel last )
		{
			insert_after( before_begin(), std::move( first ), std::move( last ) );
		}

		/// @brief Constructs a list linking the elements of @p range.
		template <std::ranges::input_range Range>
			requires(
				!std::same_as<std::remove_cvref_t<Range>, intrusive_forward_list>
				&& std::same_as<reference, std::ranges::range_reference_t<Range>>
			)
		constexpr explicit intrusive_forward_list( Range&& range )
		{
			insert_after( before_begin(), std::forward<Range>( range ) );
		}

		/// @brief Unlinks all elements without destroying them.
		constexpr ~intrusive_forward_list()
		{
			clear();
		}

		/// @brief Returns an iterator to the first element.
		[[nodiscard]] constexpr iterator begin() noexcept
		{
			return iterator( m_head.m_next );
		}
		/// @copydoc begin()
		[[nodiscard]] constexpr const_iterator begin() const noexcept
		{
			return const_iterator( m_head.m_next );
		}
		/// @brief Returns a const iterator to the first element.
		[[nodiscard]] constexpr const_iterator cbegin() const noexcept
		{
			return const_iterator( m_head.m_next );
		}

		/// @brief Returns an iterator past the last element.
		[[nodiscard]] constexpr iterator end() noexcept
		{
			return iterator( nullptr );
		}
		/// @copydoc end()
		[[nodiscard]] constexpr const_iterator end() const noexcept
		{
			return const_iterator( nullptr );
		}
		/// @brief Returns a const iterator past the last element.
		[[nodiscard]] constexpr const_iterator cend() const noexcept
		{
			return const_iterator( nullptr );
		}

		/// @brief Returns an iterator before the first element (for use with @c *_after operations).
		[[nodiscard]] constexpr iterator before_begin() noexcept
		{
			return iterator( &m_head );
		}
		/// @copydoc before_begin()
		[[nodiscard]] constexpr const_iterator before_begin() const noexcept
		{
			return const_iterator( &m_head );
		}
		/// @brief Returns a const iterator before the first element.
		[[nodiscard]] constexpr const_iterator cbefore_begin() const noexcept
		{
			return const_iterator( &m_head );
		}

		/// @brief Returns a reference to the first element.
		/// @pre The list must not be empty.
		[[nodiscard]] constexpr reference front() noexcept
		{
			MCLO_DEBUG_ASSERT( !empty(), "Cannot access front of empty forward list" );
			return *head();
		}

		/// @copydoc front()
		[[nodiscard]] constexpr const_reference front() const noexcept
		{
			MCLO_DEBUG_ASSERT( !empty(), "Cannot access front of empty forward list" );
			return *head();
		}

		/// @brief Returns @c true if the list has no elements.
		[[nodiscard]] constexpr bool empty() const noexcept
		{
			return m_head.m_next == nullptr;
		}

		/// @brief Replaces the list contents with the elements in [@p first, @p last).
		template <std::input_iterator It, std::sentinel_for<It> Sentinel>
			requires( std::same_as<reference, std::iter_reference_t<It>> )
		constexpr void assign( It first, Sentinel last )
		{
			clear();
			insert_after( before_begin(), std::move( first ), std::move( last ) );
		}

		/// @brief Replaces the list contents with the elements of @p range.
		template <std::ranges::input_range Range>
			requires( std::same_as<reference, std::ranges::range_reference_t<Range>> )
		constexpr void assign( Range&& range )
		{
			assign( std::ranges::begin( range ), std::ranges::end( range ) );
		}

		/// @brief Inserts @p value at the front of the list.
		constexpr void push_front( reference value ) noexcept
		{
			insert_after( before_begin(), value );
		}

		/// @brief Removes and returns a pointer to the first element, or @c nullptr if empty.
		constexpr pointer pop_front() noexcept
		{
			hook_type* const detached = m_head.m_next;
			if ( detached )
			{
				m_head.m_next = std::exchange( detached->m_next, nullptr );
			}
			return cast( detached );
		}

		/// @brief Inserts @p value immediately after @p pos.
		/// @return Iterator to the inserted element.
		constexpr iterator insert_after( const_iterator pos, reference value ) noexcept
		{
			MCLO_DEBUG_ASSERT( pos != end(), "Cannot insert after end of forward list" );
			hook_type* const ptr = unwrap_iterator( pos );
			hook_type* const hook = std::addressof( value );
			hook->m_next = std::exchange( ptr->m_next, hook );
			return iterator( hook );
		}

		/// @brief Inserts elements in [@p first, @p last) immediately after @p pos.
		/// @return Iterator to the last inserted element, or @p pos if the range is empty.
		template <std::input_iterator It, std::sentinel_for<It> Sentinel>
			requires( std::same_as<reference, std::iter_reference_t<It>> )
		constexpr iterator insert_after( const_iterator pos, It first, Sentinel last )
		{
			MCLO_DEBUG_ASSERT( pos != end(), "Cannot insert after end of forward list" );
			hook_type* ptr = unwrap_iterator( pos );
			if ( first == last )
			{
				return iterator( ptr );
			}
			hook_type* const original_next = ptr->m_next;
			while ( first != last )
			{
				hook_type* const ref = std::addressof( *first );
				ref->m_next = original_next;
				ptr->m_next = ref;
				ptr = ref;
				++first;
			}
			return iterator( ptr );
		}

		/// @brief Inserts elements of @p range immediately after @p pos.
		/// @return Iterator to the last inserted element, or @p pos if @p range is empty.
		template <std::ranges::input_range Range>
			requires( std::same_as<reference, std::ranges::range_reference_t<Range>> )
		constexpr iterator insert_after( const_iterator pos, Range&& range )
		{
			return insert_after( pos, std::ranges::begin( range ), std::ranges::end( range ) );
		}

		/// @brief Unlinks the element immediately following @p pos.
		/// @return Iterator to the element following the erased element, or @ref end() if none.
		constexpr iterator erase_after( const_iterator pos ) noexcept
		{
			MCLO_DEBUG_ASSERT( pos != end(), "Cannot erase after end of forward list" );
			hook_type* const ptr = unwrap_iterator( pos );
			if ( ptr->m_next )
			{
				ptr->m_next = std::exchange( ptr->m_next->m_next, nullptr );
			}
			return iterator( ptr->m_next );
		}

		/// @brief Unlinks all elements in the open range (@p first, @p last).
		/// @return Iterator equal to @p last.
		constexpr iterator erase_after( const_iterator first, const_iterator last ) noexcept
		{
			MCLO_DEBUG_ASSERT( first != end(), "Cannot erase after end of forward list" );
			hook_type* ptr = unwrap_iterator( first );
			hook_type* const last_ptr = unwrap_iterator( last );
			if ( ptr != last_ptr )
			{
				for ( ;; )
				{
					hook_type* const next = ptr->m_next;
					if ( next == last_ptr )
					{
						break;
					}
					ptr->m_next = std::exchange( next->m_next, nullptr );
				}
			}
			return iterator( last_ptr );
		}

		/// @brief Moves all elements from @p other into this list immediately after @p pos.
		constexpr void splice_after( const_iterator pos, intrusive_forward_list& other ) noexcept
		{
			MCLO_DEBUG_ASSERT( this != &other, "Cannot splice in same container" );
			MCLO_DEBUG_ASSERT( pos != end(), "Cannot splice after end of forward list" );
			splice_after( pos, other, other.before_begin(), other.end() );
		}

		/// @copydoc splice_after(const_iterator, intrusive_forward_list&)
		constexpr void splice_after( const_iterator pos, intrusive_forward_list&& other ) noexcept
		{
			splice_after( pos, other );
		}

		/// @brief Moves the element following @p it from @p other into this list immediately after @p pos.
		constexpr void splice_after( const_iterator pos, intrusive_forward_list&, const_iterator it ) noexcept
		{
			MCLO_DEBUG_ASSERT( pos != end(), "Cannot splice after end of forward list" );
			MCLO_DEBUG_ASSERT( it != end(), "Cannot splice after end of forward list" );

			hook_type* const insert = unwrap_iterator( pos );
			hook_type* const prev = unwrap_iterator( it );

			if ( insert != prev )
			{
				hook_type* const first = prev->m_next;
				if ( first && insert != first )
				{
					prev->m_next = first->m_next;
					first->m_next = insert->m_next;
					insert->m_next = first;
				}
			}
		}

		/// @copydoc splice_after(const_iterator, intrusive_forward_list&, const_iterator)
		constexpr void splice_after( const_iterator pos, intrusive_forward_list&& other, const_iterator it ) noexcept
		{
			splice_after( pos, other, it );
		}

		/// @brief Moves elements in the open range (@p first, @p last) from @p other into this list after @p pos.
		constexpr void splice_after(
			const_iterator pos, intrusive_forward_list&, const_iterator first, const_iterator last
		) noexcept
		{
			MCLO_DEBUG_ASSERT( pos != end(), "Cannot splice after end of forward list" );
			if ( first == last || pos == first )
			{
				return;
			}
			MCLO_DEBUG_ASSERT( first != end(), "Cannot splice after end of forward list" );

			const_iterator after = first;
			++after;
			if ( after == last )
			{
				return;
			}

			const_iterator prev_last = first;
			do
			{
				prev_last = after;
				++after;
			}
			while ( after != last );

			hook_type* const unwrapped_first = unwrap_iterator( first );
			hook_type* const unwrapped_after = unwrap_iterator( after );
			hook_type* const unwrapped_prev_last = unwrap_iterator( prev_last );
			hook_type* const unwrapped_pos = unwrap_iterator( pos );

			hook_type* const extracted_head = unwrapped_first->m_next;

			unwrapped_first->m_next = unwrapped_after;
			unwrapped_prev_last->m_next = unwrapped_pos->m_next;
			unwrapped_pos->m_next = extracted_head;
		}

		/// @copydoc splice_after(const_iterator, intrusive_forward_list&, const_iterator, const_iterator)
		constexpr void splice_after(
			const_iterator pos, intrusive_forward_list&& other, const_iterator first, const_iterator last
		) noexcept
		{
			splice_after( pos, other, first, last );
		}

		/// @brief Removes all elements equal to @p value.
		/// @return Number of elements removed.
		template <typename U = T>
			requires requires( const_reference elem, const U& val ) {
				{ elem == val } -> std::convertible_to<bool>;
			}
		constexpr size_type remove( const U& value ) noexcept(
			noexcept( static_cast<bool>( std::declval<const_reference>() == value ) )
		)
		{
			return remove_if( [ &value ]( const_reference object ) noexcept(
								  noexcept( static_cast<bool>( object == value ) )
							  ) { return static_cast<bool>( object == value ); } );
		}

		/// @brief Removes all elements satisfying @p predicate.
		/// @return Number of elements removed.
		template <std::predicate<const_reference> UnaryPredicate>
		constexpr size_type remove_if(
			UnaryPredicate predicate
		) noexcept( std::is_nothrow_invocable_v<UnaryPredicate&, const_reference> )
		{
			size_type count = 0;
			hook_type* before_head = &m_head;
			hook_type* node = m_head.m_next;
			while ( node )
			{
				if ( std::invoke( predicate, *cast( node ) ) )
				{
					node = before_head->m_next = std::exchange( node->m_next, nullptr );
					++count;
				}
				else
				{
					before_head = node;
					node = node->m_next;
				}
			}
			return count;
		}

		/// @brief Reverses the order of elements in the list in-place.
		constexpr void reverse() noexcept
		{
			hook_type* current = m_head.m_next;
			if ( !current )
			{
				return;
			}

			hook_type* prev = nullptr;
			for ( ;; )
			{
				hook_type* const next = current->m_next;
				current->m_next = prev;
				if ( !next )
				{
					m_head.m_next = current;
					return;
				}

				prev = current;
				current = next;
			}
		}

		/// @brief Removes consecutive duplicate elements compared with @c operator==.
		/// @return Number of elements removed.
		constexpr size_type unique() noexcept(
			std::is_nothrow_invocable_v<std::equal_to<>&, const_reference, const_reference>
		)
		{
			return unique( std::equal_to<>{} );
		}

		/// @brief Removes consecutive duplicate elements for which @p predicate returns @c true.
		/// @return Number of elements removed.
		template <std::predicate<const_reference, const_reference> BinaryPredicate>
		constexpr size_type unique(
			BinaryPredicate predicate
		) noexcept( std::is_nothrow_invocable_v<BinaryPredicate&, const_reference, const_reference> )
		{
			hook_type* node = m_head.m_next;
			size_type count = 0;

			if ( node )
			{
				hook_type* next = node->m_next;
				while ( next )
				{
					if ( std::invoke( predicate, *cast( node ), *cast( next ) ) )
					{
						next = node->m_next = std::exchange( next->m_next, nullptr );
						++count;
					}
					else
					{
						node = next;
						next = next->m_next;
					}
				}
			}

			return count;
		}

		/// @brief Stably sorts the list in ascending order using @c std::less<>.
		constexpr void sort()
		{
			sort( std::less<>{} );
		}

		/// @brief Stably sorts the list using comparator @p comp.
		template <std::strict_weak_order<const_reference, const_reference> Compare>
		constexpr void sort( Compare comp )
		{
			// Already sorted if zero or one elements
			if ( m_head.m_next == nullptr || m_head.m_next->m_next == nullptr )
			{
				return;
			}

			// Bottom-up merge sort using a binary counter of sorted bins. Bin i holds a sorted
			// run of 2^i elements, so num_bins supports up to 2^64 elements.
			constexpr size_type num_bins = 64;
			intrusive_forward_list carry;
			intrusive_forward_list bins[ num_bins ];
			size_type filled = 0;

			while ( !empty() )
			{
				// Extract the first element into carry
				carry.splice_after( carry.before_begin(), *this, before_begin() );

				// Cascade the carry up through the occupied bins, merging as we go
				size_type i = 0;
				while ( i < filled && !bins[ i ].empty() )
				{
					bins[ i ].merge( carry, comp );
					carry.swap( bins[ i++ ] );
				}

				carry.swap( bins[ i ] );
				if ( i == filled )
				{
					++filled;
				}
			}

			// Merge all the bins together into the largest
			for ( size_type i = 1; i < filled; ++i )
			{
				bins[ i ].merge( bins[ i - 1 ], comp );
			}

			swap( bins[ filled - 1 ] );
		}

		/// @brief Merges sorted list @p other into this sorted list using @p comp.
		template <std::strict_weak_order<const_reference, const_reference> Compare>
		constexpr void merge( intrusive_forward_list& other, Compare comp )
		{
			if ( this == &other || other.empty() )
			{
				return;
			}

			hook_type* prev = &m_head;
			while ( prev->m_next != nullptr && other.m_head.m_next != nullptr )
			{
				if ( std::invoke( comp, *cast( other.m_head.m_next ), *cast( prev->m_next ) ) )
				{
					hook_type* const taken = other.m_head.m_next;
					other.m_head.m_next = taken->m_next;
					taken->m_next = prev->m_next;
					prev->m_next = taken;
				}
				prev = prev->m_next;
			}

			if ( other.m_head.m_next != nullptr )
			{
				prev->m_next = std::exchange( other.m_head.m_next, nullptr );
			}
		}

		/// @copydoc merge(intrusive_forward_list&, Compare)
		template <std::strict_weak_order<const_reference, const_reference> Compare>
		constexpr void merge( intrusive_forward_list&& other, Compare comp )
		{
			merge( other, std::move( comp ) );
		}

		/// @brief Merges sorted list @p other into this sorted list using @c std::less<>.
		constexpr void merge( intrusive_forward_list& other )
		{
			merge( other, std::less<>{} );
		}

		/// @copydoc merge(intrusive_forward_list&)
		constexpr void merge( intrusive_forward_list&& other )
		{
			merge( other );
		}

		/// @brief Detaches all elements and invokes @p func on each element pointer.
		template <std::invocable<pointer> Func>
			requires( std::is_nothrow_invocable_v<Func, pointer> )
		constexpr void consume( Func func ) noexcept
		{
			hook_type* node = std::exchange( m_head.m_next, nullptr );
			while ( node )
			{
				hook_type* const next = std::exchange( node->m_next, nullptr );
				std::invoke( func, cast( node ) );
				node = next;
			}
		}

		/// @brief Unlinks all elements from the list.
		constexpr void clear() noexcept
		{
			consume( []( pointer ) noexcept {} );
		}

		/// @brief Swaps the contents of this list with @p other.
		constexpr void swap( intrusive_forward_list& other ) noexcept
		{
			std::swap( m_head.m_next, other.m_head.m_next );
		}

		/// @brief Swaps the contents of @p lhs and @p rhs.
		friend constexpr void swap( intrusive_forward_list& lhs, intrusive_forward_list& rhs ) noexcept
		{
			lhs.swap( rhs );
		}

	private:
		[[nodiscard]] static constexpr pointer cast( hook_type* ptr ) noexcept
		{
			return static_cast<pointer>( ptr );
		}
		[[nodiscard]] static constexpr const_pointer cast( const hook_type* ptr ) noexcept
		{
			return static_cast<const_pointer>( ptr );
		}

		[[nodiscard]] constexpr pointer head() noexcept
		{
			return cast( m_head.m_next );
		}
		[[nodiscard]] constexpr const_pointer head() const noexcept
		{
			return cast( m_head.m_next );
		}

		[[nodiscard]] static constexpr hook_type* unwrap_iterator( const_iterator it ) noexcept
		{
			return const_cast<hook_type*>( it.m_data );
		}

		hook_type m_head;
	};
}

namespace std
{
	/// @brief Removes all elements equal to @p value from @p list.
	/// @return Number of elements removed.
	template <typename T, typename Tag, typename U = T>
	constexpr typename mclo::intrusive_forward_list<T, Tag>::size_type erase(
		mclo::intrusive_forward_list<T, Tag>& list, const U& value
	)
	{
		return list.remove( value );
	}

	/// @brief Removes all elements satisfying @p pred from @p list.
	/// @return Number of elements removed.
	template <typename T, typename Tag, typename Pred>
	constexpr typename mclo::intrusive_forward_list<T, Tag>::size_type erase_if(
		mclo::intrusive_forward_list<T, Tag>& list, Pred pred
	)
	{
		return list.remove_if( std::move( pred ) );
	}
}
