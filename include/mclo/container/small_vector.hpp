#pragma once

#include "mclo/debug/asan.hpp"
#include "mclo/debug/assert.hpp"
#include "mclo/platform/warnings.hpp"
#include "mclo/utility/synth_three_way.hpp"

#include <algorithm>
#include <cinttypes>
#include <compare>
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
	namespace detail
	{
		/// @brief Type independent code for the vector
		class small_vector_header
		{
		public:
			// Limits max_size but allows for extra default inline capacity
			// no sane vector would need size_t elements size anyway really
			using size_type = std::uint32_t;

			small_vector_header( std::byte* const data, size_type capacity ) noexcept
				: m_data( data )
				, m_capacity( capacity )
			{
			}

			[[nodiscard]] size_type size() const noexcept
			{
				return m_size;
			}
			[[nodiscard]] size_type capacity() const noexcept
			{
				return m_capacity;
			}

			[[nodiscard]] bool empty() const noexcept
			{
				return m_size == 0;
			}

		protected:
			std::byte* m_data = nullptr;
			size_type m_size = 0;
			size_type m_capacity = 0;
		};

		MCLO_DISABLE_WARNINGS( MCLO_WARNING_ALIGNMENT_PADDING )
		/// @brief Size helper mimics a small_vector size 1 to find the variable offset
		template <typename T>
		struct small_vector_offset_helper
		{
			small_vector_header m_header;
			alignas( T ) std::byte m_data[ sizeof( T ) ];
		};
		MCLO_RESTORE_WARNINGS

		struct value_initialize_tag
		{
		};
	}

	template <typename T, std::uint32_t Capacity>
	class small_vector;

	/// @brief small_vector size independent code, mimics the API of std::vector
	/// @details Can not be constructed directly should only be used as a reference type in functions
	/// which should operate on any sized small_vector of a given type.
	/// @tparam T Type of objects stored
	template <typename T>
	class small_vector_base : private detail::small_vector_header
	{
		using base = detail::small_vector_header;

	public:
		using value_type = T;
		using size_type = typename base::size_type;
		using difference_type = std::ptrdiff_t;
		using reference = value_type&;
		using const_reference = const value_type&;
		using pointer = value_type*;
		using const_pointer = const value_type*;
		using iterator = pointer;
		using const_iterator = const_pointer;
		using reverse_iterator = std::reverse_iterator<iterator>;
		using const_reverse_iterator = std::reverse_iterator<const_iterator>;

		// Cannot know the derived internal capacity
		small_vector_base( const small_vector_base& other ) = delete;
		small_vector_base( small_vector_base&& other ) noexcept = delete;

		small_vector_base& operator=( const small_vector_base& other )
		{
			if ( this != &other )
			{
				assign( other.begin(), other.end() );
			}
			return *this;
		}

		small_vector_base& operator=( small_vector_base&& other )
		{
			if ( this == &other )
			{
				return *this;
			}

			if ( other.is_internal() )
			{
				assign( std::make_move_iterator( other.begin() ), std::make_move_iterator( other.end() ) );
				other.clear();
			}
			else
			{
				adopt_external_data(
					std::exchange( other.m_data, nullptr ),
					std::exchange( other.m_capacity, 0 ),
					std::exchange( other.m_size, 0 )
				);
			}

			return *this;
		}

		small_vector_base& operator=( std::initializer_list<value_type> init_list )
		{
			assign( init_list );
			return *this;
		}

		void swap( small_vector_base& other )
		{
			if ( this == &other )
			{
				return;
			}

			if ( !is_internal() && !other.is_internal() )
			{
				std::swap( m_data, other.m_data );
				std::swap( m_size, other.m_size );
				std::swap( m_capacity, other.m_capacity );
				return;
			}

			reserve( other.m_size );
			other.reserve( m_size );

			const std::strong_ordering this_size_ordering = m_size <=> other.m_size;
			if ( this_size_ordering == std::strong_ordering::equal )
			{
				std::swap_ranges( begin(), end(), other.begin() );
			}
			else if ( this_size_ordering == std::strong_ordering::less )
			{
				swap_with_larger( other );
			}
			else if ( this_size_ordering == std::strong_ordering::greater )
			{
				other.swap_with_larger( *this );
			}
		}

		friend void swap( small_vector_base& lhs, small_vector_base& rhs )
		{
			lhs.swap( rhs );
		}

		using base::capacity;
		using base::empty;
		using base::size;

		[[nodiscard]] size_type max_size() const noexcept
		{
			static constexpr size_type max_size_v = static_cast<size_type>( std::min<std::size_t>(
				std::numeric_limits<size_type>::max(), std::numeric_limits<std::size_t>::max() / sizeof( value_type )
			) );
			return max_size_v;
		}

		[[nodiscard]] reference operator[]( const size_type index ) noexcept
		{
			MCLO_DEBUG_ASSERT( index < m_size, "Index out of range" );
			return data()[ index ];
		}
		[[nodiscard]] const_reference operator[]( const size_type index ) const noexcept
		{
			MCLO_DEBUG_ASSERT( index < m_size, "Index out of range" );
			return data()[ index ];
		}

		[[nodiscard]] reference at( const size_type index )
		{
			if ( index >= m_size )
			{
				throw std::out_of_range( "Index out of range" );
			}
			return data()[ index ];
		}
		[[nodiscard]] const_reference at( const size_type index ) const
		{
			if ( index >= m_size )
			{
				throw std::out_of_range( "Index out of range" );
			}
			return data()[ index ];
		}

		[[nodiscard]] reference front() noexcept
		{
			MCLO_DEBUG_ASSERT( !empty(), "Container is empty" );
			return *data();
		}
		[[nodiscard]] const_reference front() const noexcept
		{
			MCLO_DEBUG_ASSERT( !empty(), "Container is empty" );
			return *data();
		}

		[[nodiscard]] reference back() noexcept
		{
			MCLO_DEBUG_ASSERT( !empty(), "Container is empty" );
			return data()[ m_size - 1 ];
		}
		[[nodiscard]] const_reference back() const noexcept
		{
			MCLO_DEBUG_ASSERT( !empty(), "Container is empty" );
			return data()[ m_size - 1 ];
		}

		[[nodiscard]] pointer data() noexcept
		{
			const pointer ptr = reinterpret_cast<pointer>( this->m_data );
			return m_size > 0 ? std::launder( ptr ) : ptr;
		}
		[[nodiscard]] const_pointer data() const noexcept
		{
			const const_pointer ptr = reinterpret_cast<const_pointer>( this->m_data );
			return m_size > 0 ? std::launder( ptr ) : ptr;
		}

		void reserve( const size_type amount )
		{
			if ( m_capacity < amount )
			{
				reallocate( amount );
			}
		}

		void shrink_to_fit()
		{
			if ( !is_internal() )
			{
				if ( m_size == 0 )
				{
					set_data( static_cast<std::byte*>( nullptr ), 0, 0 );
				}
				else if ( m_size < m_capacity )
				{
					reallocate( m_size );
				}
			}
		}

		template <typename... Args>
		reference emplace_back( Args&&... args )
		{
			if ( m_size == m_capacity ) [[unlikely]]
			{
				return *emplace_reallocate( end(), std::forward<Args>( args )... );
			}
			return emplace_back_no_allocate( std::forward<Args>( args )... );
		}

		reference push_back( const_reference value )
		{
			return emplace_back( value );
		}
		reference push_back( value_type&& value )
		{
			return emplace_back( std::move( value ) );
		}

		void assign( const size_type count, const_reference value )
		{
			assign_internal(
				count,
				[ &value ]( const pointer ptr, const size_type amount ) {
					return std::uninitialized_fill_n( ptr, amount, value );
				},
				[ &value ]( const pointer ptr, const size_type amount ) { return std::fill_n( ptr, amount, value ); }
			);
		}

		template <std::input_iterator It>
		void assign( It first, It last )
		{
			if constexpr ( std::forward_iterator<It> )
			{
				assign_internal(
					checked_range_size( first, last, max_size() ),
					[ &first ]( const pointer ptr, const size_type amount ) {
						return std::uninitialized_copy_n( std::move( first ), amount, ptr );
					},
					[ &first ]( const pointer ptr, const size_type amount ) {
						for ( size_type index = 0; index < amount; ++index, ++first )
						{
							ptr[ index ] = *first;
						}
						return ptr + amount;
					}
				);
			}
			else
			{
				iterator dest = begin();
				const iterator last_dest = end();
				for ( ; first != last && dest != last_dest; ++first, ++dest )
				{
					*dest = *first;
				}
				const size_type new_size = static_cast<size_type>( std::distance( begin(), dest ) );
				const size_type old_size = m_size;
				std::destroy( dest, last_dest );
				m_size = new_size;
				annotate_contiguous_container( old_size, new_size );
				for ( ; first != last; ++first )
				{
					emplace_back( *first );
				}
			}
		}

		void assign( std::initializer_list<value_type> init_list )
		{
			assign( init_list.begin(), init_list.end() );
		}

		template <typename... Args>
		iterator emplace( const_iterator pos, Args&&... args )
		{
			MCLO_DEBUG_ASSERT( pos >= begin() && pos <= end(), "pos must be an iterator in this container" );

			if ( m_size == m_capacity )
			{
				return emplace_reallocate( pos, std::forward<Args>( args )... );
			}

			const iterator oldEnd = end();
			if ( pos == oldEnd )
			{
				return std::addressof( emplace_back_no_allocate( std::forward<Args>( args )... ) );
			}

			const iterator insertPos = unwrap_iterator( pos );

			value_type temp( std::forward<Args>( args )... );
			emplace_back_no_allocate( std::move( back() ) );
			std::move_backward( insertPos, oldEnd - 1, oldEnd );
			*insertPos = std::move( temp );

			return insertPos;
		}

		iterator insert( const_iterator pos, const_reference value )
		{
			return emplace( pos, value );
		}
		iterator insert( const_iterator pos, value_type&& value )
		{
			return emplace( pos, std::move( value ) );
		}

		iterator insert( const_iterator pos, const size_type amount, const_reference value )
		{
			MCLO_DEBUG_ASSERT( pos >= begin() && pos <= end(), "pos must be an iterator in this container" );

			const iterator insert_pos = unwrap_iterator( pos );

			if ( amount == 0 )
			{
				return insert_pos;
			}

			const size_type old_size = m_size;
			if ( amount > max_size() - old_size ) [[unlikely]]
			{
				throw std::length_error( "New size would be greater than max_size" );
			}

			const size_type where_pos = static_cast<size_type>( std::distance( begin(), insert_pos ) );
			const size_type new_size = old_size + amount;

			if ( new_size <= m_capacity )
			{
				// No reallocation
				const iterator old_end = end();
				if ( amount == 1 && insert_pos == old_end )
				{
					emplace_back_no_allocate( value );
				}
				else
				{
					const size_type existing_modified = static_cast<size_type>( std::distance( insert_pos, old_end ) );

					value_type temp( value );
					if ( amount > existing_modified )
					{
						// Fill unused capacity as well
						const size_type end_fill = amount - existing_modified;
						{
							asan_grow_guard guard( this, m_size + end_fill );
							std::uninitialized_fill_n( old_end, end_fill, temp );
							guard.release();
							m_size += end_fill;
						}

						{
							asan_grow_guard guard( this, m_size + existing_modified );
							std::uninitialized_move( insert_pos, old_end, end() );
							guard.release();
							m_size += existing_modified;
						}

						std::fill( insert_pos, old_end, temp );
					}
					else
					{
						{
							asan_grow_guard guard( this, m_size + amount );
							std::uninitialized_move( old_end - amount, old_end, old_end );
							guard.release();
							m_size += amount;
						}

						std::move_backward( insert_pos, old_end - amount, old_end );
						std::fill_n( insert_pos, amount, temp );
					}
				}
			}
			else
			{
				// Single-pass reallocation directly into insert position without extra O(N) std::rotate
				insert_reallocate( pos, amount, [ amount, &value ]( const pointer ptr ) {
					std::uninitialized_fill_n( ptr, amount, value );
				} );
			}

			return begin() + where_pos;
		}

		template <std::input_iterator It>
		iterator insert( const_iterator pos, It first, It last )
		{
			const size_type where_pos = static_cast<size_type>( std::distance( cbegin(), pos ) );

			if constexpr ( std::forward_iterator<It> )
			{
				insert_sized( pos, first, checked_range_size( first, last, max_size() - m_size ) );
			}
			else if ( first != last )
			{
				const size_type old_size = m_size;
				append_guard rollback{ this, old_size };
				for ( ; m_size < m_capacity && first != last; ++first )
				{
					emplace_back_no_allocate( *first );
				}

				// Stage only the overflow so allocation failure never invalidates the original storage.
				if ( first != last )
				{
					small_vector<value_type, 1> overflow;
					for ( ; first != last; ++first )
					{
						if ( overflow.size() == max_size() - m_size ) [[unlikely]]
						{
							throw std::length_error( "New size would be greater than max_size" );
						}
						overflow.emplace_back( *first );
					}
					insert_reallocate( end(), overflow.size(), [ &overflow ]( const pointer ptr ) {
						std::uninitialized_move( overflow.begin(), overflow.end(), ptr );
					} );
				}
				rollback.release();
				std::rotate( begin() + where_pos, begin() + old_size, end() );
			}

			return begin() + where_pos;
		}

		iterator insert( const_iterator pos, std::initializer_list<value_type> init_list )
		{
			return insert( pos, init_list.begin(), init_list.end() );
		}

		void pop_back() noexcept
		{
			MCLO_DEBUG_ASSERT( !empty(), "Container is empty" );
			std::destroy_at( end() - 1 );
			--m_size;
			annotate_contiguous_container( m_size + 1, m_size );
		}

		iterator erase( const_iterator pos ) noexcept( std::is_nothrow_move_assignable_v<value_type> )
		{
			MCLO_DEBUG_ASSERT(
				pos >= begin() && pos < end(), "pos must be a dereferenceable iterator in this container"
			);
			const iterator it = unwrap_iterator( pos );
			std::move( it + 1, end(), it );
			std::destroy_at( end() - 1 );
			--m_size;
			annotate_contiguous_container( m_size + 1, m_size );
			return it;
		}

		iterator erase(
			const_iterator first, const_iterator last
		) noexcept( std::is_nothrow_move_assignable_v<value_type> )
		{
			MCLO_DEBUG_ASSERT( first >= begin() && first <= end(), "first must be an iterator in this container" );
			MCLO_DEBUG_ASSERT( last >= begin() && last <= end(), "last must be an iterator in this container" );
			MCLO_DEBUG_ASSERT( first <= last, "first and last must form a valid range in this container" );

			const iterator first_mut = unwrap_iterator( first );
			const iterator last_mut = unwrap_iterator( last );

			if ( first_mut != last_mut )
			{
				const iterator new_end = std::move( last_mut, end(), first_mut );
				const size_type new_size = static_cast<size_type>( std::distance( begin(), new_end ) );
				const size_type old_size = m_size;
				std::destroy( new_end, end() );
				m_size = new_size;
				annotate_contiguous_container( old_size, new_size );
			}

			return first_mut;
		}

		void clear() noexcept
		{
			const size_type old_size = m_size;
			std::destroy( begin(), end() );
			m_size = 0;
			annotate_contiguous_container( old_size, 0 );
		}

		void resize( const size_type amount )
		{
			resize_internal( amount, detail::value_initialize_tag{} );
		}

		void resize( const size_type amount, const_reference value )
		{
			resize_internal( amount, value );
		}

		[[nodiscard]] iterator begin() noexcept
		{
			return data();
		}
		[[nodiscard]] const_iterator begin() const noexcept
		{
			return data();
		}
		[[nodiscard]] const_iterator cbegin() const noexcept
		{
			return data();
		}

		[[nodiscard]] iterator end() noexcept
		{
			return data() + m_size;
		}
		[[nodiscard]] const_iterator end() const noexcept
		{
			return data() + m_size;
		}
		[[nodiscard]] const_iterator cend() const noexcept
		{
			return data() + m_size;
		}

		[[nodiscard]] reverse_iterator rbegin() noexcept
		{
			return std::make_reverse_iterator( end() );
		}
		[[nodiscard]] const_reverse_iterator rbegin() const noexcept
		{
			return std::make_reverse_iterator( end() );
		}
		[[nodiscard]] const_reverse_iterator crbegin() const noexcept
		{
			return std::make_reverse_iterator( cend() );
		}

		[[nodiscard]] reverse_iterator rend() noexcept
		{
			return std::make_reverse_iterator( begin() );
		}
		[[nodiscard]] const_reverse_iterator rend() const noexcept
		{
			return std::make_reverse_iterator( begin() );
		}
		[[nodiscard]] const_reverse_iterator crend() const noexcept
		{
			return std::make_reverse_iterator( cbegin() );
		}

	protected:
		explicit small_vector_base( const size_type capacity ) noexcept
			: base( nullptr, capacity )
		{
			this->m_data = get_first_element();
			annotate_new_buffer();
		}

		~small_vector_base()
		{
			std::destroy( begin(), end() );
			annotate_unpoison_all();
			if ( !is_internal() )
			{
				raw_deallocate( this->m_data, this->m_capacity );
			}
		}

		void reset_to_internal( const size_type inline_capacity ) noexcept
		{
			set_data( get_first_element(), inline_capacity, 0 );
		}

		void restore_internal_if_null( const size_type inline_capacity ) noexcept
		{
			if ( !this->m_data )
			{
				reset_to_internal( inline_capacity );
			}
		}

		template <std::input_iterator It>
		void construct_from_range( It first, It last )
		{
			MCLO_DEBUG_ASSERT( m_size == 0, "construct_from_range requires an empty vector" );
			if constexpr ( std::forward_iterator<It> )
			{
				const size_type count = checked_range_size( first, last, max_size() );
				if ( count == 0 )
				{
					return;
				}
				if ( count > m_capacity )
				{
					const size_type new_capacity = calculate_new_capacity( count );
					uninitialized_unique_ptr new_data = allocate_uninitialized( new_capacity );
					std::uninitialized_copy_n( std::move( first ), count, new_data.get() );
					set_data( new_data.release(), new_capacity, count );
				}
				else
				{
					asan_grow_guard guard( this, count );
					std::uninitialized_copy_n( std::move( first ), count, begin() );
					guard.release();
					m_size = count;
				}
			}
			else
			{
				for ( ; first != last; ++first )
				{
					emplace_back( *first );
				}
			}
		}

		void construct_move_from( small_vector_base&& other ) noexcept( std::is_nothrow_move_constructible_v<T> )
		{
			MCLO_DEBUG_ASSERT( m_size == 0, "construct_move_from requires an empty vector" );
			if ( other.is_internal() )
			{
				MCLO_DEBUG_ASSERT( other.m_size <= m_capacity, "Inline capacity mismatch" );
				asan_grow_guard guard( this, other.m_size );
				std::uninitialized_move( other.begin(), other.end(), begin() );
				guard.release();
				m_size = other.m_size;
				other.clear();
			}
			else
			{
				adopt_external_data(
					std::exchange( other.m_data, nullptr ),
					std::exchange( other.m_capacity, 0 ),
					std::exchange( other.m_size, 0 )
				);
			}
		}

		void shrink_to_internal( const size_type inline_capacity )
		{
			MCLO_DEBUG_ASSERT( !is_internal(), "Already using internal storage" );
			MCLO_DEBUG_ASSERT( m_size <= inline_capacity, "Elements do not fit in inline storage" );
			const pointer inline_destination = reinterpret_cast<pointer>( get_first_element() );
			if constexpr (
				std::is_nothrow_move_constructible_v<value_type> || !std::is_copy_constructible_v<value_type>
			)
			{
				std::uninitialized_move( begin(), end(), inline_destination );
			}
			else
			{
				std::uninitialized_copy( cbegin(), cend(), inline_destination );
			}
			set_data( get_first_element(), inline_capacity, m_size );
		}

		void swap_internal_with_external(
			small_vector_base& external, const size_type inline_capacity
		) noexcept( std::is_nothrow_move_constructible_v<value_type> )
		{
			MCLO_DEBUG_ASSERT( is_internal(), "Expected internal storage on this" );
			MCLO_DEBUG_ASSERT( !external.is_internal(), "Expected external storage on other" );
			MCLO_DEBUG_ASSERT( m_size <= inline_capacity, "Internal size exceeds inline capacity" );

			std::byte* const heap_data = external.m_data;
			const size_type heap_capacity = external.m_capacity;
			const size_type heap_size = external.m_size;

			const pointer external_inline = reinterpret_cast<pointer>( external.get_first_element() );
			std::uninitialized_move( begin(), end(), external_inline );
			std::destroy( begin(), end() );
			annotate_unpoison_all();

			external.m_data = external.get_first_element();
			external.m_capacity = inline_capacity;
			external.m_size = m_size;
			external.annotate_new_buffer();

			this->m_data = heap_data;
			this->m_capacity = heap_capacity;
			this->m_size = heap_size;
		}

		[[nodiscard]] std::byte* get_first_element() noexcept
		{
			return reinterpret_cast<std::byte*>( this ) + inline_offset();
		}
		[[nodiscard]] const std::byte* get_first_element() const noexcept
		{
			return reinterpret_cast<const std::byte*>( this ) + inline_offset();
		}

		[[nodiscard]] bool is_internal() const noexcept
		{
			return get_first_element() == this->m_data;
		}

	private:
		[[nodiscard]] static void* raw_allocate( const size_type amount )
		{
			const std::size_t count = static_cast<std::size_t>( amount );
			if ( count > std::numeric_limits<std::size_t>::max() / sizeof( value_type ) ) [[unlikely]]
			{
				throw std::bad_array_new_length();
			}
			const std::size_t bytes = count * sizeof( value_type );
			if constexpr ( alignof( value_type ) > __STDCPP_DEFAULT_NEW_ALIGNMENT__ )
			{
				return ::operator new( bytes, std::align_val_t{ alignof( value_type ) } );
			}
			else
			{
				return ::operator new( bytes );
			}
		}

		static void raw_deallocate( void* const ptr, const size_type capacity ) noexcept
		{
			if ( !ptr )
			{
				return;
			}
			const std::size_t bytes = static_cast<std::size_t>( capacity ) * sizeof( value_type );
			if constexpr ( alignof( value_type ) > __STDCPP_DEFAULT_NEW_ALIGNMENT__ )
			{
				::operator delete( ptr, bytes, std::align_val_t{ alignof( value_type ) } );
			}
			else
			{
				::operator delete( ptr, bytes );
			}
		}

		struct [[nodiscard]] append_guard
		{
			small_vector_base* vec;
			const size_type old_size;

			~append_guard()
			{
				if ( vec )
				{
					const size_type current_size = vec->m_size;
					std::destroy( vec->begin() + old_size, vec->end() );
					vec->m_size = old_size;
					vec->annotate_contiguous_container( current_size, old_size );
				}
			}

			void release() noexcept
			{
				vec = nullptr;
			}
		};

#if MCLO_ASAN_ENABLED
		void annotate_contiguous_container( const size_type old_size, const size_type new_size ) const noexcept
		{
			if ( this->m_data && this->m_capacity > 0 )
			{
				const std::byte* const beg = this->m_data;
				const std::byte* const end = beg + static_cast<std::size_t>( this->m_capacity ) * sizeof( value_type );
				asan_annotate_contiguous_container(
					beg,
					end,
					beg + static_cast<std::size_t>( old_size ) * sizeof( value_type ),
					beg + static_cast<std::size_t>( new_size ) * sizeof( value_type )
				);
			}
		}

		void annotate_new_buffer() const noexcept
		{
			annotate_contiguous_container( this->m_capacity, this->m_size );
		}

		void annotate_unpoison_all() const noexcept
		{
			annotate_contiguous_container( this->m_size, this->m_capacity );
		}

		struct [[nodiscard]] asan_grow_guard
		{
			small_vector_base* vec;
			const size_type old_size;
			const size_type target_size;

			asan_grow_guard( small_vector_base* const v, const size_type target ) noexcept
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

		static constexpr void annotate_new_buffer() noexcept
		{
		}

		static constexpr void annotate_unpoison_all() noexcept
		{
		}

		struct [[nodiscard]] asan_grow_guard
		{
			constexpr asan_grow_guard( small_vector_base*, size_type ) noexcept
			{
			}

			static constexpr void release() noexcept
			{
			}
		};
#endif

		class [[nodiscard]] uninitialized_range_guard
		{
		public:
			explicit uninitialized_range_guard( const pointer last ) noexcept
				: m_first( last )
				, m_last( last )
			{
			}

			~uninitialized_range_guard()
			{
				std::destroy( m_first, m_last );
			}

			void set_begin( const pointer new_first ) noexcept
			{
				MCLO_DEBUG_ASSERT( new_first <= m_last, "first and last must form a valid range" );
				m_first = new_first;
			}
			void release() noexcept
			{
				m_first = nullptr;
				m_last = nullptr;
			}

			[[nodiscard]] pointer begin() const noexcept
			{
				return m_first;
			}
			[[nodiscard]] pointer end() const noexcept
			{
				return m_last;
			}

		private:
			pointer m_first = nullptr;
			pointer m_last = nullptr;
		};

		class [[nodiscard]] uninitialized_unique_ptr
		{
		public:
			explicit uninitialized_unique_ptr( const pointer ptr, const size_type capacity ) noexcept
				: m_ptr( ptr )
				, m_capacity( capacity )
			{
			}
			~uninitialized_unique_ptr() noexcept
			{
				raw_deallocate( this->m_ptr, this->m_capacity );
			}

			uninitialized_unique_ptr( const uninitialized_unique_ptr& ) = delete;
			uninitialized_unique_ptr& operator=( const uninitialized_unique_ptr& ) = delete;

			[[nodiscard]] pointer get() const noexcept
			{
				return m_ptr;
			}

			[[nodiscard]] pointer release() noexcept
			{
				m_capacity = 0;
				return std::exchange( m_ptr, nullptr );
			}

		private:
			pointer m_ptr;
			size_type m_capacity;
		};

		[[nodiscard]] static uninitialized_unique_ptr allocate_uninitialized( const size_type amount )
		{
			return uninitialized_unique_ptr{ static_cast<pointer>( raw_allocate( amount ) ), amount };
		}

		[[nodiscard]] static iterator unwrap_iterator( const const_iterator it ) noexcept
		{
			// Only called with iterators into a specific container being modified, so it is safe to const_cast
			return const_cast<iterator>( it );
		}

		void reallocate( const size_type new_capacity )
		{
			uninitialized_unique_ptr new_data = allocate_uninitialized( new_capacity );

			if constexpr (
				std::is_nothrow_move_constructible_v<value_type> || !std::is_copy_constructible_v<value_type>
			)
			{
				std::uninitialized_move( begin(), end(), new_data.get() );
			}
			else
			{
				std::uninitialized_copy( cbegin(), cend(), new_data.get() );
			}

			set_data( new_data.release(), new_capacity, m_size );
		}

		template <std::forward_iterator It>
		[[nodiscard]] static size_type checked_range_size( const It& first, const It& last, const size_type limit )
		{
			const auto dist = std::ranges::distance( first, last );
			if ( dist < 0 || dist > static_cast<std::int64_t>( limit ) ) [[unlikely]]
			{
				throw std::length_error( "New size would be greater than max_size" );
			}
			return static_cast<size_type>( dist );
		}

		[[nodiscard]] size_type calculate_new_capacity( const size_type new_size ) const noexcept
		{
			const size_type old_capacity = m_capacity;
			const size_type max_capacity = max_size();
			const size_type half = old_capacity / 2;

			// Growing by 1.5x would overflow
			if ( old_capacity > max_capacity - half ) [[unlikely]]
			{
				return max_capacity;
			}

			const size_type new_capacity = static_cast<size_type>( old_capacity + half );
			return std::max( new_capacity, new_size );
		}

		template <typename TInsertCallback>
			requires( std::is_invocable_r_v<void, TInsertCallback, pointer> )
		iterator insert_reallocate( const_iterator pos, const size_type count, TInsertCallback insert_callback )
		{
			if ( count > max_size() - m_size ) [[unlikely]]
			{
				throw std::length_error( "New size would be greater than max_size" );
			}

			const size_type new_size = m_size + count;
			const size_type new_capacity = calculate_new_capacity( new_size );

			const iterator insert_pos = unwrap_iterator( pos );
			const size_type where_index = static_cast<size_type>( std::distance( begin(), insert_pos ) );

			uninitialized_unique_ptr new_owned_data = allocate_uninitialized( new_capacity );
			const pointer new_data = new_owned_data.get();
			const pointer first_new_element = new_data + where_index;
			uninitialized_range_guard uninit_range{ first_new_element + count };

			insert_callback( first_new_element );
			uninit_range.set_begin( first_new_element );

			if constexpr (
				std::is_nothrow_move_constructible_v<value_type> || !std::is_copy_constructible_v<value_type>
			)
			{
				if ( insert_pos == end() )
				{
					std::uninitialized_move( begin(), end(), new_data );
				}
				else
				{
					std::uninitialized_move( begin(), insert_pos, new_data );
					uninit_range.set_begin( new_data );
					std::uninitialized_move( insert_pos, end(), uninit_range.end() );
				}
			}
			else
			{
				if ( insert_pos == end() )
				{
					std::uninitialized_copy( cbegin(), cend(), new_data );
				}
				else
				{
					std::uninitialized_copy( cbegin(), pos, new_data );
					uninit_range.set_begin( new_data );
					std::uninitialized_copy( pos, cend(), uninit_range.end() );
				}
			}

			uninit_range.release();
			set_data( new_owned_data.release(), new_capacity, new_size );
			return first_new_element;
		}

		template <typename... Args>
		[[nodiscard]] iterator emplace_reallocate( const_iterator pos, Args&&... args )
		{
			MCLO_DEBUG_ASSERT( m_size == m_capacity, "No unused capacity" );

			return insert_reallocate( pos, 1, [ & ]( const pointer ptr ) {
				std::construct_at( ptr, std::forward<Args>( args )... );
			} );
		}

		template <typename U>
		void resize_reallocate( const size_type new_size, const U& value )
		{
			const size_type amount_to_add = new_size - m_size;
			insert_reallocate( end(), amount_to_add, [ & ]( const pointer ptr ) {
				if constexpr ( std::is_same_v<U, detail::value_initialize_tag> )
				{
					std::uninitialized_value_construct_n( ptr, amount_to_add );
				}
				else
				{
					std::uninitialized_fill_n( ptr, amount_to_add, value );
				}
			} );
		}

		template <typename... Args>
		reference emplace_back_no_allocate( Args&&... args )
		{
			asan_grow_guard guard( this, m_size + 1 );
			pointer ptr = std::construct_at( end(), std::forward<Args>( args )... );
			guard.release();
			++m_size;
			return *ptr;
		}

		template <typename U>
		void resize_internal( const size_type amount, const U& value )
		{
			const size_type old_size = m_size;

			if ( amount < old_size )
			{
				// Shrink
				std::destroy( begin() + amount, end() );
				m_size = amount;
				annotate_contiguous_container( old_size, amount );
			}
			else if ( amount > old_size )
			{
				// Grow
				if ( amount > m_capacity )
				{
					resize_reallocate( amount, value );
					return;
				}

				const size_type amount_to_add = amount - old_size;

				asan_grow_guard guard( this, amount );
				if constexpr ( std::is_same_v<U, detail::value_initialize_tag> )
				{
					std::uninitialized_value_construct_n( end(), amount_to_add );
				}
				else
				{
					std::uninitialized_fill_n( end(), amount_to_add, value );
				}
				guard.release();

				m_size = amount;
			}
		}

		template <typename It>
		void insert_sized( const_iterator pos, It first, const size_type count )
		{
			if ( count == 0 )
			{
				return;
			}

			const size_type free_capacity = m_capacity - m_size;

			if ( count > free_capacity )
			{
				insert_reallocate( pos, count, [ count, first = std::move( first ) ]( const pointer ptr ) {
					std::uninitialized_copy_n( std::move( first ), count, ptr );
				} );
				return;
			}

			const iterator insert_pos = unwrap_iterator( pos );
			const iterator old_end = end();

			using source_reference = std::iter_reference_t<It>;
			if constexpr (
				!std::same_as<std::remove_cvref_t<source_reference>, value_type>
				&& !std::is_nothrow_constructible_v<value_type, source_reference>
			)
			{
				// Finish potentially throwing conversions before displacing any existing elements.
				{
					asan_grow_guard guard( this, m_size + count );
					std::uninitialized_copy_n( std::move( first ), count, old_end );
					guard.release();
					m_size += count;
				}
				std::rotate( insert_pos, old_end, end() );
			}
			else
			{
				const size_type existing_modified = static_cast<size_type>( std::distance( insert_pos, old_end ) );

				if ( count < existing_modified )
				{
					// Assign over existing elements without leaving uninitialized holes on throw
					{
						asan_grow_guard guard( this, m_size + count );
						std::uninitialized_move( old_end - count, old_end, old_end );
						guard.release();
						m_size += count;
					}

					std::move_backward( insert_pos, old_end - count, old_end );
				}
				else
				{
					// Construct suffix past old_end first, move tail past new elements, then assign prefix
					It mid = first;
					std::advance( mid, existing_modified );

					const size_type suffix_count = count - existing_modified;
					{
						asan_grow_guard guard( this, m_size + suffix_count );
						std::uninitialized_copy_n( std::move( mid ), suffix_count, old_end );
						guard.release();
						m_size += suffix_count;
					}

					{
						asan_grow_guard guard( this, m_size + existing_modified );
						std::uninitialized_move( insert_pos, old_end, insert_pos + count );
						guard.release();
						m_size += existing_modified;
					}
				}

				const size_type prefix_count = std::min( count, existing_modified );
				if constexpr ( std::is_assignable_v<reference, source_reference> )
				{
					std::copy_n( std::move( first ), prefix_count, insert_pos );
				}
				else
				{
					for ( size_type index = 0; index < prefix_count; ++index, ++first )
					{
						insert_pos[ index ] = value_type( *first );
					}
				}
			}
		}

		template <
			std::invocable<pointer, size_type> UninitializedFunc,
			std::invocable<pointer, size_type> InitializedFunc>
		void assign_internal(
			const size_type count, UninitializedFunc uninitialized_func, InitializedFunc initialized_func
		)
		{
			if ( count > m_capacity )
			{
				const size_type new_capacity = calculate_new_capacity( count );
				uninitialized_unique_ptr new_data = allocate_uninitialized( new_capacity );
				uninitialized_func( new_data.get(), count );
				set_data( new_data.release(), new_capacity, count );
				return;
			}

			if ( count > m_size )
			{
				initialized_func( begin(), m_size );
				asan_grow_guard guard( this, count );
				uninitialized_func( end(), count - m_size );
				guard.release();
				m_size = count;
				return;
			}

			const size_type old_size = m_size;
			const pointer new_end = initialized_func( begin(), count );
			std::destroy( new_end, end() );
			m_size = count;
			annotate_contiguous_container( old_size, count );
		}

		void swap_with_larger( small_vector_base& larger )
		{
			MCLO_DEBUG_ASSERT( m_size < larger.m_size, "larger should actually be larger" );
			const size_type overlap_size = m_size;
			std::swap_ranges( begin(), begin() + overlap_size, larger.begin() );

			const auto larger_remainder_start = larger.begin() + overlap_size;
			{
				asan_grow_guard guard( this, larger.m_size );
				std::uninitialized_move( larger_remainder_start, larger.end(), end() );
				guard.release();
				m_size = larger.m_size;
			}

			const size_type old_larger_size = larger.m_size;
			std::destroy( larger_remainder_start, larger.end() );
			larger.m_size = overlap_size;
			larger.annotate_contiguous_container( old_larger_size, overlap_size );
		}

		void adopt_external_data(
			std::byte* const external_data, const size_type external_capacity, const size_type external_size
		) noexcept
		{
			std::destroy( begin(), end() );
			annotate_unpoison_all();
			if ( !is_internal() )
			{
				raw_deallocate( this->m_data, this->m_capacity );
			}
			this->m_data = external_data;
			this->m_capacity = external_capacity;
			this->m_size = external_size;
		}

		// When T is std::byte, pointer is already std::byte* and this overload would be identical to the one below,
		// so it is constrained away to leave a single set_data and let small_vector<std::byte> compile.
		void set_data( const pointer new_data, const size_type new_capacity, const size_type new_size ) noexcept
			requires( !std::same_as<pointer, std::byte*> )
		{
			set_data( reinterpret_cast<std::byte*>( new_data ), new_capacity, new_size );
		}

		void set_data( std::byte* const new_data, const size_type new_capacity, const size_type new_size ) noexcept
		{
			adopt_external_data( new_data, new_capacity, new_size );
			annotate_new_buffer();
		}

		[[nodiscard]] static consteval std::size_t inline_offset() noexcept
		{
			return offsetof( detail::small_vector_offset_helper<T>, m_data );
		}
	};

	template <typename T>
	[[nodiscard]] bool operator==( const small_vector_base<T>& lhs, const small_vector_base<T>& rhs )
	{
		return lhs.size() == rhs.size() && std::equal( lhs.begin(), lhs.end(), rhs.begin() );
	}

	template <typename T>
	[[nodiscard]] mclo::synth_three_way_result<T> operator<=>(
		const small_vector_base<T>& lhs, const small_vector_base<T>& rhs
	)
	{
		return std::lexicographical_compare_three_way(
			lhs.begin(), lhs.end(), rhs.begin(), rhs.end(), mclo::synth_three_way{}
		);
	}

	namespace detail
	{
		template <typename T>
		constexpr std::size_t default_inline_capacity_bytes =
			std::hardware_destructive_interference_size - sizeof( small_vector_header );

		template <typename T>
		constexpr std::uint32_t default_inline_capacity = [] {
			static_assert(
				sizeof( T ) <= 256,
				"You are trying to use a default number of inlined elements for "
				"`small_vector<T>` but `sizeof(T)` is really big! Please use an "
				"explicit number of inlined elements with `small_vector<T, N>` to make "
				"sure you really want that much inline storage."
			);
			// Give capacity for at least one element as long as static assert passes
			// Allows a small_vector<small_vector<T>> to have at least one element which is
			// not an unreasonable case. Any larger requires manual sizes so you think about it.
			return std::max<std::uint32_t>( 1, default_inline_capacity_bytes<T> / sizeof( T ) );
		}();
	}

	MCLO_DISABLE_WARNINGS( MCLO_WARNING_ALIGNMENT_PADDING )
	/// @brief small_vector stores Capacity elements inline on the stack but can grow and allocate on the heap
	/// additional, mirrors std::vector API
	/// @details small_vector_base<T> provides a size erased type that provides all the same functions for code generic
	/// over size
	/// @tparam T Type of objects stored
	/// @tparam Capacity Number of elements to store inline, if not provided defaults to try and keep the overall stack
	/// size to one cache line (64 bytes)
	template <typename T, std::uint32_t Capacity = detail::default_inline_capacity<T>>
	class small_vector : public small_vector_base<T>
	{
		using base = small_vector_base<T>;

	public:
		static_assert( Capacity > 0, "Inline capacity must be larger than zero" );

		using typename base::const_iterator;
		using typename base::const_pointer;
		using typename base::const_reference;
		using typename base::const_reverse_iterator;
		using typename base::difference_type;
		using typename base::iterator;
		using typename base::pointer;
		using typename base::reference;
		using typename base::reverse_iterator;
		using typename base::size_type;
		using typename base::value_type;

		MCLO_DISABLE_WARNINGS( MCLO_WARNING_UNINITIALIZED_MEMBER )
		small_vector() noexcept
			: base( Capacity )
		{
			MCLO_DEBUG_ASSERT( base::get_first_element() == m_buffer, "Inline buffer offset mismatch" );
		}
		MCLO_RESTORE_WARNINGS

		small_vector( const small_vector& other )
			requires std::is_copy_constructible_v<T>
			: small_vector()
		{
			base::construct_from_range( other.begin(), other.end() );
		}

		small_vector( small_vector&& other ) noexcept( std::is_nothrow_move_constructible_v<T> )
			: small_vector()
		{
			other.restore_internal_if_null( Capacity );
			const bool was_heap = !other.is_internal();
			base::construct_move_from( std::move( other ) );
			if ( was_heap )
			{
				other.reset_to_internal( Capacity );
			}
		}

		small_vector& operator=( const small_vector& other )
			requires( std::is_copy_constructible_v<T> && std::is_copy_assignable_v<T> )
		{
			base::operator=( other );
			return *this;
		}

		small_vector& operator=( std::initializer_list<value_type> init_list )
		{
			base::assign( init_list );
			return *this;
		}

		small_vector& operator=(
			small_vector&& other
		) noexcept( std::is_nothrow_move_constructible_v<T> && std::is_nothrow_move_assignable_v<T> )
		{
			if ( this != &other )
			{
				base::restore_internal_if_null( Capacity );
				other.restore_internal_if_null( Capacity );
				const bool was_heap = !other.is_internal();
				if ( !was_heap && other.size() > base::capacity() )
				{
					// A size-erased shrink or move can leave a heap buffer smaller than Capacity.
					base::reset_to_internal( Capacity );
				}
				base::operator=( std::move( other ) );
				if ( was_heap )
				{
					other.reset_to_internal( Capacity );
				}
			}
			return *this;
		}

		explicit small_vector( const size_type count )
			: small_vector()
		{
			base::resize( count );
		}

		small_vector( const size_type count, const_reference value )
			: small_vector()
		{
			base::resize( count, value );
		}

		template <std::input_iterator It>
		small_vector( It first, It last )
			: small_vector()
		{
			base::construct_from_range( std::move( first ), std::move( last ) );
		}

		small_vector( std::initializer_list<value_type> init_list )
			: small_vector()
		{
			base::construct_from_range( init_list.begin(), init_list.end() );
		}

		void shrink_to_fit()
		{
			if ( !base::is_internal() && base::size() <= Capacity )
			{
				base::shrink_to_internal( Capacity );
				return;
			}
			base::shrink_to_fit();
		}

		void swap(
			small_vector& other
		) noexcept( std::is_nothrow_move_constructible_v<T> && std::is_nothrow_swappable_v<T> )
		{
			if ( this == &other )
			{
				return;
			}
			base::restore_internal_if_null( Capacity );
			other.restore_internal_if_null( Capacity );
			if ( base::is_internal() && !other.is_internal() )
			{
				base::swap_internal_with_external( other, Capacity );
				return;
			}
			if ( !base::is_internal() && other.is_internal() )
			{
				other.swap_internal_with_external( *this, Capacity );
				return;
			}
			base::swap( other );
		}

		friend void swap( small_vector& lhs, small_vector& rhs ) noexcept( noexcept( lhs.swap( rhs ) ) )
		{
			lhs.swap( rhs );
		}

		~small_vector() = default;

	private:
		alignas( T ) std::byte m_buffer[ sizeof( T ) * Capacity ];
	};
	MCLO_RESTORE_WARNINGS
}

namespace std
{
	/// @brief Erases all elements equal to @p value from @p vec.
	/// @return Number of elements removed.
	template <typename T, typename U = T>
	auto erase( mclo::small_vector_base<T>& vec, const U& value )
	{
		const auto old_size = vec.size();
		auto last = vec.end();
		vec.erase( std::remove( vec.begin(), last, value ), last );
		return old_size - vec.size();
	}

	/// @brief Erases all elements satisfying @p pred from @p vec.
	/// @return Number of elements removed.
	template <typename T, typename Predicate>
	auto erase_if( mclo::small_vector_base<T>& vec, Predicate pred )
	{
		const auto old_size = vec.size();
		auto last = vec.end();
		vec.erase( std::remove_if( vec.begin(), last, pred ), last );
		return old_size - vec.size();
	}
}
