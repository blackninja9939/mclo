#pragma once

#include "mclo/concepts/any_of_type.hpp"
#include "mclo/container/slot_map_handle.hpp"
#include "mclo/debug/assert.hpp"
#include "mclo/memory/detail/allocator_traits.hpp"
#include "mclo/numeric/align.hpp"
#include "mclo/numeric/math.hpp"
#include "mclo/platform/attributes.hpp"

#include <algorithm>
#include <climits>
#include <iterator>
#include <limits>
#include <memory>
#include <memory_resource>
#include <new>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

namespace mclo
{
	namespace detail
	{
		template <typename Allocator>
		class [[nodiscard]] uninitialized_alloc_guard
		{
			using traits = std::allocator_traits<Allocator>;

		public:
			using pointer = typename traits::pointer;
			using size_type = typename traits::size_type;

			uninitialized_alloc_guard( Allocator& alloc, const size_type count )
				: m_allocator( alloc )
				, m_value( traits::allocate( alloc, count ) )
				, m_count( count )
			{
			}

			uninitialized_alloc_guard( const uninitialized_alloc_guard& ) = delete;
			uninitialized_alloc_guard& operator=( const uninitialized_alloc_guard& ) = delete;

			~uninitialized_alloc_guard()
			{
				if ( m_value )
				{
					traits::deallocate( m_allocator, m_value, m_count );
				}
			}

			[[nodiscard]] pointer value() const noexcept
			{
				return m_value;
			}

			void release() noexcept
			{
				m_value = nullptr;
				m_count = 0;
			}

		private:
			Allocator& m_allocator;
			pointer m_value = nullptr;
			size_type m_count = 0;
		};

		/// @brief Underlying data storage for dense slot map, it allocates the values and reverse map in one allocation
		/// to reduce allocations
		template <typename Value, auto MaxSize, typename Allocator>
		class dense_slot_map_data
		{
			using alloc_traits = std::allocator_traits<Allocator>;

		public:
			using value_type = Value;
			using size_type = decltype( MaxSize );
			using allocator_type = Allocator;
			using reference = value_type&;
			using const_reference = const value_type&;
			using pointer = value_type*;
			using const_pointer = const value_type*;
			using difference_type = std::ptrdiff_t;

		private:
			static constexpr std::size_t buffer_alignment = std::max( alignof( value_type ), alignof( size_type ) );

			struct alignas( buffer_alignment ) aligned_buffer
			{
				std::byte buffer[ buffer_alignment ];
			};

			using buffer_allocator_type = typename alloc_traits::template rebind_alloc<aligned_buffer>;
			using buffer_alloc_traits = std::allocator_traits<buffer_allocator_type>;
			using buffer_pointer = typename buffer_alloc_traits::pointer;
			using buffer_size_type = typename buffer_alloc_traits::size_type;

			using size_allocator_type = typename alloc_traits::template rebind_alloc<size_type>;
			using size_alloc_traits = std::allocator_traits<size_allocator_type>;
			using size_pointer = typename size_alloc_traits::pointer;

		public:
			dense_slot_map_data() noexcept( std::is_nothrow_default_constructible_v<allocator_type> ) = default;

			explicit dense_slot_map_data( const allocator_type& allocator ) noexcept
				: m_allocator( allocator )
			{
			}

			dense_slot_map_data( const dense_slot_map_data& other, const allocator_type& allocator )
				: dense_slot_map_data( allocator )
			{
				reserve( other.m_size, max_size() );
				reverse_map_guard indices( m_allocator, m_data_reverse_map );
				indices.copy_from( other.m_data_reverse_map, other.m_size );
				uninitialized_copy_values( other.values(), other.m_size, values() );
				indices.release();
				m_size = other.m_size;
			}

			dense_slot_map_data( dense_slot_map_data&& other ) noexcept
				: m_buffer( std::exchange( other.m_buffer, nullptr ) )
				, m_data_reverse_map( std::exchange( other.m_data_reverse_map, nullptr ) )
				, m_size( std::exchange( other.m_size, 0 ) )
				, m_capacity( std::exchange( other.m_capacity, 0 ) )
				, m_allocator( std::move( other.m_allocator ) )
			{
			}

			dense_slot_map_data( dense_slot_map_data&& other, const allocator_type& allocator )
				: dense_slot_map_data( allocator )
			{
				if ( m_allocator == other.m_allocator )
				{
					m_buffer = std::exchange( other.m_buffer, nullptr );
					m_data_reverse_map = std::exchange( other.m_data_reverse_map, nullptr );
					m_size = std::exchange( other.m_size, 0 );
					m_capacity = std::exchange( other.m_capacity, 0 );
				}
				else
				{
					move_from( other );
				}
			}

			void take_copy( dense_slot_map_data& copy ) noexcept
			{
				if constexpr ( alloc_traits::propagate_on_container_copy_assignment::value )
				{
					clear();
					deallocate_buffer();
					m_allocator = copy.m_allocator;
				}
				swap_storage( copy );
			}

			dense_slot_map_data& operator=( dense_slot_map_data&& other ) noexcept(
				alloc_traits::propagate_on_container_move_assignment::value || alloc_traits::is_always_equal::value
			)
			{
				if ( this == &other )
				{
					return *this;
				}
				clear();
				if constexpr ( alloc_traits::propagate_on_container_move_assignment::value )
				{
					deallocate_buffer();
					m_allocator = std::move( other.m_allocator );
					m_buffer = std::exchange( other.m_buffer, nullptr );
					m_data_reverse_map = std::exchange( other.m_data_reverse_map, nullptr );
					m_size = std::exchange( other.m_size, 0 );
					m_capacity = std::exchange( other.m_capacity, 0 );
				}
				else if ( m_allocator == other.m_allocator )
				{
					deallocate_buffer();
					m_buffer = std::exchange( other.m_buffer, nullptr );
					m_data_reverse_map = std::exchange( other.m_data_reverse_map, nullptr );
					m_size = std::exchange( other.m_size, 0 );
					m_capacity = std::exchange( other.m_capacity, 0 );
				}
				else
				{
					move_from( other );
				}
				return *this;
			}

			~dense_slot_map_data()
			{
				clear();
				deallocate_buffer();
			}

			void swap( dense_slot_map_data& other ) noexcept
			{
				if ( this == &other )
				{
					return;
				}
				using std::swap;
				if constexpr ( alloc_traits::propagate_on_container_swap::value )
				{
					swap( m_allocator, other.m_allocator );
				}
				else
				{
					MCLO_DEBUG_ASSERT( m_allocator == other.m_allocator, "containers incompatible for swap" );
				}
				swap_storage( other );
			}

			friend void swap( dense_slot_map_data& lhs, dense_slot_map_data& rhs ) noexcept
			{
				lhs.swap( rhs );
			}

			[[nodiscard]] size_type capacity() const noexcept
			{
				return m_capacity;
			}

			[[nodiscard]] size_type size() const noexcept
			{
				return m_size;
			}

			[[nodiscard]] size_type max_size() const noexcept
			{
				const buffer_allocator_type allocator( m_allocator );
				const std::size_t max_buffers = std::min<std::size_t>(
					buffer_alloc_traits::max_size( allocator ),
					std::numeric_limits<std::size_t>::max() / sizeof( aligned_buffer )
				);
				// Rounding the total to a whole buffer also covers padding before the reverse map.
				const std::size_t max_elements =
					max_buffers * sizeof( aligned_buffer ) / ( sizeof( value_type ) + sizeof( size_type ) );
				return static_cast<size_type>( std::min<std::size_t>( MaxSize, max_elements ) );
			}

			[[nodiscard]] allocator_type get_allocator() const noexcept
			{
				return m_allocator;
			}

			[[nodiscard]] pointer values() const noexcept
			{
				return m_buffer ? std::launder( reinterpret_cast<pointer>( std::to_address( m_buffer ) ) ) : nullptr;
			}
			[[nodiscard]] size_pointer data_reverse_map() const noexcept
			{
				return m_data_reverse_map;
			}

			template <typename... Args>
			void emplace_back( const size_type index, const size_type max_capacity, Args&&... args )
			{
				if ( m_size == m_capacity ) [[unlikely]]
				{
					emplace_back_reallocate( index, max_capacity, std::forward<Args>( args )... );
					return;
				}
				reverse_map_guard indices( m_allocator, m_data_reverse_map + m_size );
				indices.append( index );
				alloc_traits::construct( m_allocator, values() + m_size, std::forward<Args>( args )... );
				indices.release();
				++m_size;
			}

			void pop_back() noexcept
			{
				MCLO_DEBUG_ASSERT( m_size > size_type( 0 ), "Size should be greater than 0" );
				--m_size;
				alloc_traits::destroy( m_allocator, values() + m_size );
				size_allocator_type size_allocator( m_allocator );
				size_alloc_traits::destroy( size_allocator, std::to_address( m_data_reverse_map + m_size ) );
			}

			void clear() noexcept
			{
				destroy_elements();
				m_size = 0;
			}

			void reserve( const size_type num_objects, const size_type max_capacity )
			{
				if ( num_objects <= m_capacity )
				{
					return;
				}
				if ( num_objects > max_capacity ) [[unlikely]]
				{
					throw std::length_error( "dense_slot_map exceeds max_size" );
				}

				const size_type new_capacity = calculate_new_capacity( num_objects, max_capacity );
				const buffer_size_type buffer_count = size_in_aligned_buffers( new_capacity );
				buffer_allocator_type buffer_allocator( m_allocator );
				uninitialized_alloc_guard alloc_guard( buffer_allocator, buffer_count );

				const auto [ new_data, new_data_reverse_map ] = start_arrays( alloc_guard.value(), new_capacity );

				reverse_map_guard indices( m_allocator, new_data_reverse_map );
				indices.copy_from( m_data_reverse_map, m_size );
				relocate_values( new_data );
				indices.release();

				destroy_elements();
				deallocate_buffer();

				m_buffer = alloc_guard.value();
				alloc_guard.release();
				m_data_reverse_map = new_data_reverse_map;
				m_capacity = new_capacity;
			}

		private:
			[[nodiscard]] static std::pair<pointer, size_pointer> start_arrays(
				const buffer_pointer buffer, const size_type capacity
			)
			{
				// Starting byte-array storage implicitly creates the value array, not its non-trivial elements.
				const std::size_t offset = reverse_map_byte_offset( capacity );
				auto* bytes = ::new ( std::to_address( buffer ) ) std::byte[ offset + sizeof( size_type ) * capacity ];
				auto* indices = ::new ( bytes + offset ) size_type[ capacity ];
				return {
					std::launder( reinterpret_cast<pointer>( bytes ) ),
					std::pointer_traits<size_pointer>::pointer_to( *indices )
				};
			}

			void swap_storage( dense_slot_map_data& other ) noexcept
			{
				using std::swap;
				swap( m_buffer, other.m_buffer );
				swap( m_data_reverse_map, other.m_data_reverse_map );
				swap( m_size, other.m_size );
				swap( m_capacity, other.m_capacity );
			}

			void move_from( dense_slot_map_data& other )
			{
				reserve( other.m_size, max_size() );
				reverse_map_guard indices( m_allocator, m_data_reverse_map );
				indices.copy_from( other.m_data_reverse_map, other.m_size );
				uninitialized_move_values( other.values(), other.m_size, values() );
				indices.release();
				m_size = other.m_size;
				other.clear();
			}

			template <typename... Args>
			void emplace_back_reallocate( const size_type index, const size_type max_capacity, Args&&... args )
			{
				const size_type new_capacity =
					calculate_new_capacity( static_cast<size_type>( m_size + 1 ), max_capacity );
				const buffer_size_type buffer_count = size_in_aligned_buffers( new_capacity );
				buffer_allocator_type buffer_allocator( m_allocator );
				uninitialized_alloc_guard alloc_guard( buffer_allocator, buffer_count );

				const auto [ new_data, new_data_reverse_map ] = start_arrays( alloc_guard.value(), new_capacity );

				reverse_map_guard indices( m_allocator, new_data_reverse_map );
				indices.copy_from( m_data_reverse_map, m_size );
				indices.append( index );

				// Construct the new element before relocating existing elements so args may alias into *this.
				alloc_traits::construct( m_allocator, new_data + m_size, std::forward<Args>( args )... );

				struct new_element_guard
				{
					allocator_type& alloc;
					value_type* elem;

					~new_element_guard()
					{
						if ( elem )
						{
							alloc_traits::destroy( alloc, elem );
						}
					}
				};
				new_element_guard elem_guard{ m_allocator, new_data + m_size };

				relocate_values( new_data );
				elem_guard.elem = nullptr;
				indices.release();
				destroy_elements();
				deallocate_buffer();

				m_buffer = alloc_guard.value();
				alloc_guard.release();
				m_data_reverse_map = new_data_reverse_map;
				m_capacity = new_capacity;
				++m_size;
			}

			class reverse_map_guard
			{
			public:
				reverse_map_guard( allocator_type& allocator, size_pointer destination ) noexcept
					: m_allocator( allocator )
					, m_destination( destination )
				{
				}

				reverse_map_guard( const reverse_map_guard& ) = delete;
				reverse_map_guard& operator=( const reverse_map_guard& ) = delete;

				~reverse_map_guard()
				{
					destroy_indices( m_allocator, m_destination, m_count );
				}

				void copy_from( const size_pointer source, const size_type count )
				{
					if constexpr (
						detail::allocator_has_default_construct<size_allocator_type, size_type, const size_type&>
					)
					{
						std::uninitialized_copy_n( source, count, m_destination );
						m_count = count;
					}
					else
					{
						while ( m_count < count )
						{
							append( source[ m_count ] );
						}
					}
				}

				void append( const size_type index )
				{
					size_alloc_traits::construct( m_allocator, std::to_address( m_destination + m_count ), index );
					++m_count;
				}

				void release() noexcept
				{
					m_count = 0;
				}

			private:
				size_allocator_type m_allocator;
				size_pointer m_destination;
				size_type m_count = 0;
			};

			void relocate_values( pointer destination )
			{
				if constexpr (
					std::is_nothrow_move_constructible_v<value_type> || !std::is_copy_constructible_v<value_type>
				)
				{
					uninitialized_move_values( values(), m_size, destination );
				}
				else
				{
					uninitialized_copy_values( values(), m_size, destination );
				}
			}

			void uninitialized_copy_values( const_pointer source, const size_type count, pointer destination )
			{
				if constexpr (
					detail::allocator_has_default_construct<allocator_type, value_type, const value_type&>
					&& detail::allocator_has_default_destroy<allocator_type, value_type>
				)
				{
					std::uninitialized_copy_n( source, count, destination );
				}
				else
				{
					size_type constructed = 0;
					try
					{
						for ( ; constructed < count; ++constructed )
						{
							alloc_traits::construct( m_allocator, destination + constructed, source[ constructed ] );
						}
					}
					catch ( ... )
					{
						if constexpr ( !detail::allocator_can_skip_destroy<allocator_type, value_type> )
						{
							for ( size_type index = constructed; index > 0; --index )
							{
								alloc_traits::destroy( m_allocator, destination + ( index - 1 ) );
							}
						}
						throw;
					}
				}
			}

			void uninitialized_move_values( pointer source, const size_type count, pointer destination )
			{
				if constexpr (
					detail::allocator_has_default_construct<allocator_type, value_type, value_type&&>
					&& detail::allocator_has_default_destroy<allocator_type, value_type>
				)
				{
					std::uninitialized_move_n( source, count, destination );
				}
				else
				{
					size_type constructed = 0;
					try
					{
						for ( ; constructed < count; ++constructed )
						{
							alloc_traits::construct(
								m_allocator, destination + constructed, std::move( source[ constructed ] )
							);
						}
					}
					catch ( ... )
					{
						if constexpr ( !detail::allocator_can_skip_destroy<allocator_type, value_type> )
						{
							for ( size_type index = constructed; index > 0; --index )
							{
								alloc_traits::destroy( m_allocator, destination + ( index - 1 ) );
							}
						}
						throw;
					}
				}
			}

			void destroy_elements() noexcept
			{
				if constexpr ( !detail::allocator_can_skip_destroy<allocator_type, value_type> )
				{
					for ( size_type index = m_size; index > 0; --index )
					{
						alloc_traits::destroy( m_allocator, values() + ( index - 1 ) );
					}
				}
				if constexpr ( !detail::allocator_can_skip_destroy<size_allocator_type, size_type> )
				{
					size_allocator_type size_allocator( m_allocator );
					destroy_indices( size_allocator, m_data_reverse_map, m_size );
				}
			}

			static void destroy_indices(
				size_allocator_type& allocator, size_pointer indices, size_type count
			) noexcept
			{
				if constexpr ( !detail::allocator_can_skip_destroy<size_allocator_type, size_type> )
				{
					while ( count > 0 )
					{
						size_alloc_traits::destroy( allocator, std::to_address( indices + --count ) );
					}
				}
			}

			void deallocate_buffer() noexcept
			{
				if ( m_buffer )
				{
					buffer_allocator_type buffer_allocator( m_allocator );
					buffer_alloc_traits::deallocate(
						buffer_allocator, m_buffer, size_in_aligned_buffers( m_capacity )
					);
					m_buffer = nullptr;
					m_data_reverse_map = nullptr;
					m_capacity = 0;
				}
			}

			[[nodiscard]] static constexpr std::size_t reverse_map_byte_offset( const size_type num_objects ) noexcept
			{
				return mclo::align_up(
					sizeof( value_type ) * static_cast<std::size_t>( num_objects ), alignof( size_type )
				);
			}

			[[nodiscard]] static constexpr buffer_size_type size_in_aligned_buffers(
				const size_type num_objects
			) noexcept
			{
				const std::size_t data_reverse_map_size = sizeof( size_type ) * static_cast<std::size_t>( num_objects );
				const std::size_t data_size = reverse_map_byte_offset( num_objects ) + data_reverse_map_size;
				return static_cast<buffer_size_type>( mclo::ceil_divide( data_size, sizeof( aligned_buffer ) ) );
			}

			[[nodiscard]] size_type calculate_new_capacity(
				const size_type new_size, const size_type max_capacity
			) const noexcept
			{
				const size_type old_capacity = m_capacity;
				const size_type half = old_capacity / 2;

				// Growing by 1.5x would overflow
				if ( old_capacity > max_capacity - half ) [[unlikely]]
				{
					return max_capacity;
				}

				const size_type new_capacity = static_cast<size_type>( old_capacity + half );
				return std::max( new_capacity, new_size );
			}

			/// @brief Original allocation pointer for the combined value and reverse-map storage.
			buffer_pointer m_buffer = nullptr;

			/// @brief Indirection array, lookup from index in data -> public handles
			/// @details Array of indexes that let an entry in the data array know what handle in the public handles is
			/// referring to it.
			/// Used so that upon erasure we can update the indirection to refer to an object's new location in data
			size_pointer m_data_reverse_map = nullptr;

			/// @brief Number of objects in the slot map
			size_type m_size = 0;

			/// @brief Number of objects the slot map can hold before reallocation
			size_type m_capacity = 0;

			/// @brief Allocator used for the backing data
			MCLO_NO_UNIQUE_ADDRESS allocator_type m_allocator{};
		};
	} // namespace detail

	/// @brief A slot map storing contiguous data and provides stable weak references in the form of handles
	/// @details A slot map provides weak references that can be queried if they are valid and upon using return
	/// nullptrs. The object handles have a customizable amount of data to use for number of objects and object
	/// generation.
	///
	/// This contiguous slot map is designed for iteration speed at the cost of an extra lookup indirection, all the
	/// objects are stored in contiguous memory and re-shuffled on erasure for best iteration speed.
	///
	/// Pros:
	/// * Can iterate over objects in contiguous memory
	/// * Backing of a vector means amortized growth costs and low memory overhead
	/// * All operations perform in a constant time unless reallocating
	///
	/// Cons:
	/// * Lookup is two indirections, one from public handle to indirection list, then indirection list to object
	/// * When allocations are needed it can be a slowdown spikes as its moves all objects into the new block
	///		* This can be somewhat mitigated with up front reserves
	///		* This can be somewhat mitigated with a custom allocator
	///		* For large objects or objects with slow moves they can be wrapped with a smart pointer indirection
	///
	/// @tparam T The type of objects to store
	/// @tparam HandleTotalBits Total number of bits for the handle type to use (at most 64), smallest integer type to
	/// fit these bits will be the handle representation type, defaults to a std::uint32_t. More bits = larger max size
	/// & generation but larger handle.
	/// @tparam GenerationBits Number of the total bits in the handle representation type used for generation checking,
	/// defaults to 1/4 of the total bits. More bits = lower max size but higher generation before wrapping
	/// @tparam Allocator The allocator and its handle rebind must agree on move assignment and swap propagation.
	template <
		typename T,
		std::size_t HandleTotalBits = sizeof( std::uint32_t ) * CHAR_BIT,
		std::size_t GenerationBits = HandleTotalBits / 4,
		typename Allocator = std::allocator<T>>
	class dense_slot_map
	{
	public:
		using handle_type = slot_map_handle<T, HandleTotalBits, GenerationBits>;

	private:
		using underlying_container = detail::dense_slot_map_data<
			T,
			static_cast<typename handle_type::representation_type>( handle_type::max_index + 1 ),
			Allocator>;

		using alloc_traits = std::allocator_traits<Allocator>;
		using indirection_alloc = typename alloc_traits::template rebind_alloc<handle_type>;
		using indirection_traits = std::allocator_traits<indirection_alloc>;
		using indirection_vector = std::vector<handle_type, indirection_alloc>;

		static_assert(
			alloc_traits::propagate_on_container_move_assignment::value
				== indirection_traits::propagate_on_container_move_assignment::value,
			"Allocator and handle rebind must agree on move assignment propagation"
		);
		static_assert(
			alloc_traits::propagate_on_container_swap::value == indirection_traits::propagate_on_container_swap::value,
			"Allocator and handle rebind must agree on swap propagation"
		);

		static constexpr bool is_nothrow_lookup =
			noexcept( std::pointer_traits<typename alloc_traits::pointer>::pointer_to( std::declval<T&>() ) );

	public:
		using value_type = typename underlying_container::value_type;
		using allocator_type = Allocator;
		using reference = value_type&;
		using const_reference = const value_type&;
		using pointer = typename alloc_traits::pointer;
		using const_pointer = typename alloc_traits::const_pointer;
		using difference_type = std::ptrdiff_t;
		// We can't have more items than our index represents anyway
		using size_type = typename underlying_container::size_type;
		// Not using pointer alias as it may be a fancy pointer
		using iterator = value_type*;
		using const_iterator = const value_type*;
		using reverse_iterator = std::reverse_iterator<iterator>;
		using const_reverse_iterator = std::reverse_iterator<const_iterator>;

		static_assert(
			std::is_object_v<value_type>,
			"The C++ Standard forbids containers of non-object types "
			"because of [container.requirements]."
		);

		dense_slot_map() noexcept( std::is_nothrow_default_constructible_v<allocator_type> )
			: dense_slot_map( allocator_type() )
		{
		}

		explicit dense_slot_map( const allocator_type& allocator ) noexcept
			: m_data( allocator )
			, m_slot_indirection( indirection_alloc( allocator ) )
		{
		}

		explicit dense_slot_map( const size_type slot_count, const allocator_type& allocator = allocator_type() )
			: dense_slot_map( allocator )
		{
			reserve_slots( slot_count );
		}

		dense_slot_map( const dense_slot_map& other )
			: dense_slot_map( other, alloc_traits::select_on_container_copy_construction( other.get_allocator() ) )
		{
		}

		dense_slot_map( const dense_slot_map& other, const allocator_type& allocator )
			: m_data( other.m_data, allocator )
			, m_slot_indirection( other.m_slot_indirection, indirection_alloc( allocator ) )
			, m_free_list_head( other.m_free_list_head )
			, m_free_list_tail( other.m_free_list_tail )
		{
		}

		dense_slot_map( dense_slot_map&& other ) noexcept
			: m_data( std::move( other.m_data ) )
			, m_slot_indirection( std::move( other.m_slot_indirection ) )
			, m_free_list_head( std::exchange( other.m_free_list_head, 0 ) )
			, m_free_list_tail( std::exchange( other.m_free_list_tail, 0 ) )
		{
		}

		dense_slot_map( dense_slot_map&& other, const allocator_type& allocator )
			: m_data( allocator )
			, m_slot_indirection(
				  allocator == other.get_allocator()
					  ? indirection_vector( std::move( other.m_slot_indirection ), indirection_alloc( allocator ) )
					  : indirection_vector( other.m_slot_indirection, indirection_alloc( allocator ) )
			  )
		{
			m_data = underlying_container( std::move( other.m_data ), allocator );
			m_free_list_head = std::exchange( other.m_free_list_head, 0 );
			m_free_list_tail = std::exchange( other.m_free_list_tail, 0 );
			other.m_slot_indirection.clear();
		}

		dense_slot_map& operator=( const dense_slot_map& other )
		{
			if ( this == &other )
			{
				return *this;
			}

			constexpr bool propagate = alloc_traits::propagate_on_container_copy_assignment::value;
			dense_slot_map copy( other, propagate ? other.get_allocator() : get_allocator() );
			m_data.take_copy( copy.m_data );
			if constexpr ( propagate )
			{
				// POCCA need not imply POCS or POCMA. Move construction adopts the staged allocator without throwing.
				std::destroy_at( std::addressof( m_slot_indirection ) );
				std::construct_at( std::addressof( m_slot_indirection ), std::move( copy.m_slot_indirection ) );
			}
			else
			{
				m_slot_indirection.swap( copy.m_slot_indirection );
			}
			m_free_list_head = copy.m_free_list_head;
			m_free_list_tail = copy.m_free_list_tail;
			return *this;
		}

		dense_slot_map& operator=( dense_slot_map&& other ) noexcept(
			alloc_traits::propagate_on_container_move_assignment::value || alloc_traits::is_always_equal::value
		)
		{
			if ( this != &other )
			{
				if constexpr (
					alloc_traits::propagate_on_container_move_assignment::value || alloc_traits::is_always_equal::value
				)
				{
					m_data = std::move( other.m_data );
					m_slot_indirection = std::move( other.m_slot_indirection );
					m_free_list_head = std::exchange( other.m_free_list_head, 0 );
					m_free_list_tail = std::exchange( other.m_free_list_tail, 0 );
				}
				else if ( get_allocator() == other.get_allocator() )
				{
					m_data = std::move( other.m_data );
					m_slot_indirection = std::move( other.m_slot_indirection );
					m_free_list_head = std::exchange( other.m_free_list_head, 0 );
					m_free_list_tail = std::exchange( other.m_free_list_tail, 0 );
				}
				else
				{
					indirection_vector new_indirection( other.m_slot_indirection, m_slot_indirection.get_allocator() );
					underlying_container new_data( std::move( other.m_data ), m_data.get_allocator() );

					m_data.swap( new_data );
					m_slot_indirection.swap( new_indirection );
					m_free_list_head = std::exchange( other.m_free_list_head, 0 );
					m_free_list_tail = std::exchange( other.m_free_list_tail, 0 );
					other.m_slot_indirection.clear();
				}
			}
			return *this;
		}

		/// @brief Result of creating an object containing a reference to it and its handle
		struct emplace_result
		{
			/// @brief Reference to the created object itself
			reference object;

			/// @brief handle to the created object
			handle_type handle;
		};

		/// @brief Emplace an entry into the slot map constructed from arguments
		/// @tparam ...Args Type of arguments to construct from
		/// @param ...arguments Arguments to construct from
		/// @return Result containing a reference to the created entry and the handle to it
		/// @post On failure no entry is added. Existing values may be moved from if a non-copyable value's move
		/// throws, allocator construction fails during relocation, or arguments move from existing entries.
		template <typename... Args>
		[[nodiscard]] emplace_result emplace_and_get( Args&&... arguments )
		{
			const size_type slot_index = m_free_list_head;
			const size_type data_index = size();
			const size_type max_capacity = max_size();
			if ( data_index >= max_capacity ) [[unlikely]]
			{
				throw_too_big();
			}
			const bool needs_new_slot = slot_index == slot_count();
			if ( needs_new_slot )
			{
				m_slot_indirection.push_back( handle_type{ data_index, {} } );
			}

			try
			{
				m_data.emplace_back( slot_index, max_capacity, std::forward<Args>( arguments )... );
			}
			catch ( ... )
			{
				if ( needs_new_slot )
				{
					m_slot_indirection.pop_back();
				}
				throw;
			}

			handle_type& handle = m_slot_indirection[ slot_index ];
			if ( slot_index == m_free_list_tail )
			{
				m_free_list_tail = m_free_list_head = slot_count();
			}
			else
			{
				m_free_list_head = handle.index;
			}
			handle.index = data_index;
			return { m_data.values()[ data_index ], { slot_index, handle.generation } };
		}

		/// @brief Emplace an entry into the slot map constructed from arguments
		/// @tparam ...Args Type of arguments to construct from
		/// @param ...arguments Arguments to construct from
		/// @return handle to the created entry
		/// @post Same exception guarantee as @c emplace_and_get.
		template <typename... Args>
		[[nodiscard]] handle_type emplace( Args&&... arguments )
		{
			return emplace_and_get( std::forward<Args>( arguments )... ).handle;
		}

		/// @brief Insert a copy into the slot map
		/// @param object Reference to the object to copy into the slot map
		/// @return handle to the created entry
		/// @post Same exception guarantee as @c emplace_and_get.
		[[nodiscard]] handle_type insert( const_reference object )
		{
			return emplace( object );
		}

		/// @brief Insert a move into the slot map
		/// @param object Reference to the object to move into the slot map
		/// @return handle to the created entry
		/// @post Same exception guarantee as @c emplace_and_get.
		[[nodiscard]] handle_type insert( value_type&& object )
		{
			return emplace( std::move( object ) );
		}

		/// @brief Reserve space for amount slots
		/// @post Provides a basic exception guarantee, if an exception is thrown invariants are held and no leaks occur
		/// @details Beneficial as allocating more slots than values causes the generations to increase
		/// more evenly distributed across the slots compared to recycling the same slots forever.
		/// @param amount The number of slots to reserve for
		void reserve_slots( const size_type amount )
		{
			if ( amount > max_size() ) [[unlikely]]
			{
				throw_too_big();
			}

			m_slot_indirection.reserve( static_cast<typename indirection_vector::size_type>( amount ) );

			const size_type old_num_slots = slot_count();

			// If we reserved more slots then link into the free list
			// This links the new slots in reverse order and inserts them as the new head, this is because
			// they have fresh generation counters so we want to use them up first instead of ones with
			// potentially higher and uneven distribution of generations
			if ( old_num_slots < amount )
			{
				try
				{
					// Link in the first item as pointing to the current head
					m_slot_indirection.push_back( handle_type{ m_free_list_head, {} } );

					const size_type last_new_slot = amount - 1;
					size_type newest_slot = old_num_slots;

					// Chain together all the other slots
					while ( newest_slot != last_new_slot )
					{
						m_slot_indirection.push_back( handle_type{ newest_slot++, {} } );
					}

					// Make the end of our new slots the new head
					m_free_list_head = newest_slot;
				}
				catch ( ... )
				{
					m_slot_indirection.resize( static_cast<typename indirection_vector::size_type>( old_num_slots ) );
					throw;
				}
			}
		}

		/// @brief Reserve capacity for elements and slots in the slot map
		/// @post Provides a basic exception guarantee, if an exception is thrown invariants are held and no leaks occur
		/// @param amount Number of elements to reserve size for
		void reserve( const size_type amount )
		{
			reserve_slots( amount );
			m_data.reserve( amount, max_size() );
		}

		/// @brief Erase an entry in the slot map from its handle
		/// @param handle The handle to the object to erase
		void erase( handle_type handle ) noexcept( std::is_nothrow_move_assignable_v<T> )
		{
			if ( is_valid( handle ) ) [[likely]]
			{
				erase_valid_handle( handle );
			}
		}

		/// @brief Erase an entry in the slot map from its iterator
		/// @param pos The iterator to the object to erase
		/// @return Iterator to the next element after the erased one
		template <mclo::any_of_type<iterator, const_iterator> It>
		iterator erase( const It pos ) noexcept( std::is_nothrow_move_assignable_v<T> )
		{
			if ( pos == end() ) [[unlikely]]
			{
				return end();
			}
			const size_type data_index = static_cast<size_type>( pos - cbegin() );
			erase_valid_handle( get_valid_handle_at( data_index ) );
			return begin() + data_index;
		}

		/// @brief Erase the element at the handle if it exists returning the data it contained, else return an empty
		/// optional
		/// @param handle The handle to move the data from then erase
		/// @return Contains the data at the handle's location, else an empty optional
		[[nodiscard]] std::optional<value_type> pop( const handle_type handle ) noexcept(
			is_nothrow_lookup && std::is_nothrow_move_constructible_v<T> && std::is_nothrow_move_assignable_v<T>
		)
		{
			const pointer ptr = lookup( handle );
			if ( !ptr ) [[unlikely]]
			{
				return std::nullopt;
			}

			std::optional<value_type> object( std::in_place, std::move( *ptr ) );
			erase_valid_handle( handle );
			return object;
		}

		/// @brief Erase the element at the handle if it exists returning the data it contained, else return an empty
		/// optional
		/// @param pos The iterator to move the data from then erase
		/// @return Contains the data at the iterator's location, else an empty optional
		template <mclo::any_of_type<iterator, const_iterator> It>
		[[nodiscard]] std::optional<value_type> pop(
			const It pos
		) noexcept( std::is_nothrow_move_constructible_v<T> && std::is_nothrow_move_assignable_v<T> )
		{
			if ( pos == end() ) [[unlikely]]
			{
				return std::nullopt;
			}

			const size_type data_index = static_cast<size_type>( pos - cbegin() );
			std::optional<value_type> object( std::in_place, std::move( m_data.values()[ data_index ] ) );
			erase_valid_handle( get_valid_handle_at( data_index ) );
			return object;
		}

		/// @brief Destroy all active elements and put all slots back into the free list
		/// @details Increases the generation counter of all slots, so existing handles are valid to use
		/// @warning Doing this frequently can cause your slots to increase in version faster than via normal
		/// use, if you want to clear everything out and have no old handles you'll want to use Reset instead
		void clear() noexcept
		{
			m_data.clear();

			const size_type num_slots = slot_count();
			if ( num_slots == 0 )
			{
				m_free_list_head = 0;
				m_free_list_tail = 0;
				return;
			}

			// Start from the first again
			m_free_list_head = 0;

			// Chain all following elements to the end
			for ( size_type index = 0; index < num_slots; ++index )
			{
				handle_type& handle = m_slot_indirection[ index ];
				handle.index = index + 1;
				increment_generation( handle );
			}

			// Set the last element as the tail and refer to itself as the end point
			m_free_list_tail = num_slots - 1;
			m_slot_indirection[ m_free_list_tail ].index = m_free_list_tail;
		}

		/// @brief Destroy all active elements and clear all slots
		/// @warning This invalidates all existing handles as it resets generation counters, be sure none in use else
		/// it'll lead to collisions
		void reset() noexcept
		{
			m_data.clear();
			m_slot_indirection.clear();
			m_free_list_head = 0;
			m_free_list_tail = 0;
		}

		/// @brief Check if a handle is a valid entry into the slot map
		/// @param handle The handle to check
		/// @return If the handle refers to a valid entry in the slot map
		[[nodiscard]] bool is_valid( const handle_type handle ) const noexcept
		{
			return valid_data_index( handle ) != size();
		}

		/// @brief Lookup an entry in the slot map
		/// @param handle The handle to lookup
		/// @return Const pointer to the object the handle refers to, or nullptr if an invalid handle
		[[nodiscard]] const_pointer lookup( const handle_type handle ) const noexcept( is_nothrow_lookup )
		{
			const size_type index = valid_data_index( handle );
			if ( index == size() ) [[unlikely]]
			{
				return nullptr;
			}
			return std::pointer_traits<pointer>::pointer_to( m_data.values()[ index ] );
		}

		/// @brief Lookup an entry in the slot map
		/// @param handle The handle to lookup
		/// @return Mutable pointer to the object the handle refers to, or nullptr if an invalid handle
		[[nodiscard]] pointer lookup( const handle_type handle ) noexcept( is_nothrow_lookup )
		{
			const size_type index = valid_data_index( handle );
			if ( index == size() ) [[unlikely]]
			{
				return nullptr;
			}
			return std::pointer_traits<pointer>::pointer_to( m_data.values()[ index ] );
		}

		/// @brief Get the handle for the entry the iterator refers to
		/// @param pos The iterator to get the handle for
		/// @return The handle to the entry for the iterator, or null handle if end iterator
		[[nodiscard]] handle_type get_handle( const const_iterator pos ) const noexcept
		{
			if ( pos == end() ) [[unlikely]]
			{
				return {};
			}
			const size_type data_index = static_cast<size_type>( std::distance( cbegin(), pos ) );
			return get_valid_handle_at( data_index );
		}

		/// @brief Get the number of active objects
		[[nodiscard]] size_type size() const noexcept
		{
			return static_cast<size_type>( m_data.size() );
		}

		/// @brief Get the total capacity of the objects
		[[nodiscard]] size_type capacity() const noexcept
		{
			return static_cast<size_type>( m_data.capacity() );
		}

		/// @brief Is the slot map empty
		[[nodiscard]] bool empty() const noexcept
		{
			return size() == 0;
		}

		/// @brief Get the number of slots, guaranteed >= size()
		[[nodiscard]] size_type slot_count() const noexcept
		{
			return static_cast<size_type>( m_slot_indirection.size() );
		}

		/// @brief Get the maximum number of objects
		[[nodiscard]] size_type max_size() const noexcept
		{
			return static_cast<size_type>( std::min<std::size_t>( m_data.max_size(), m_slot_indirection.max_size() ) );
		}

		/// @brief Get the allocator used
		[[nodiscard]] allocator_type get_allocator() const noexcept
		{
			return m_data.get_allocator();
		}

		[[nodiscard]] reference front() noexcept
		{
			MCLO_DEBUG_ASSERT( !empty(), "Should not be empty" );
			return *data();
		}
		[[nodiscard]] reference back() noexcept
		{
			MCLO_DEBUG_ASSERT( !empty(), "Should not be empty" );
			return data()[ size() - 1 ];
		}

		[[nodiscard]] const_reference front() const noexcept
		{
			MCLO_DEBUG_ASSERT( !empty(), "Should not be empty" );
			return *data();
		}
		[[nodiscard]] const_reference back() const noexcept
		{
			MCLO_DEBUG_ASSERT( !empty(), "Should not be empty" );
			return data()[ size() - 1 ];
		}

		[[nodiscard]] value_type* data() noexcept
		{
			return m_data.values();
		}
		[[nodiscard]] const value_type* data() const noexcept
		{
			return m_data.values();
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
			return data() + size();
		}
		[[nodiscard]] const_iterator end() const noexcept
		{
			return data() + size();
		}
		[[nodiscard]] const_iterator cend() const noexcept
		{
			return data() + size();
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

		/// @brief Swap this with Other
		/// @param Other The target of the swap
		void swap( dense_slot_map& other ) noexcept
		{
			using std::swap;
			swap( m_data, other.m_data );
			swap( m_slot_indirection, other.m_slot_indirection );
			swap( m_free_list_head, other.m_free_list_head );
			swap( m_free_list_tail, other.m_free_list_tail );
		}

		friend void swap( dense_slot_map& lhs, dense_slot_map& rhs ) noexcept
		{
			lhs.swap( rhs );
		}

	private:
		[[noreturn]] void throw_too_big() const
		{
			throw std::length_error( "Slot map too large for maximum handle index" );
		}

		static void increment_generation( handle_type& handle ) noexcept
		{
			handle.generation = ( static_cast<size_type>( handle.generation ) + 1u ) & handle_type::max_generation;
		}

		[[nodiscard]] size_type valid_data_index( const handle_type handle ) const noexcept
		{
			if ( handle.index >= slot_count() )
			{
				return size();
			}
			const handle_type entry = m_slot_indirection[ handle.index ];
			// A free slot can have the expected generation but its index is a free-list link.
			if ( entry.generation != handle.generation || entry.index >= size()
				 || m_data.data_reverse_map()[ entry.index ] != handle.index )
			{
				return size();
			}
			return entry.index;
		}

		/// @brief Erase an entry in the slot map from its handle
		/// @param handle The handle to the object to erase
		/// @warning Assumes the handle passes is_valid
		void erase_valid_handle( handle_type handle ) noexcept( std::is_nothrow_move_assignable_v<T> )
		{
			const size_type handle_index = handle.index;
			const size_type data_index = m_slot_indirection[ handle_index ].index;
			const size_type data_last_index = size() - 1;

			// Perform the potentially-throwing move assignment first so invariants stay intact if it throws
			if ( data_index != data_last_index ) [[likely]]
			{
				const auto values = m_data.values();
				const auto data_reverse_map = m_data.data_reverse_map();

				// Overwrite our object with tail to maintain a contiguous array of data
				values[ data_index ] = std::move( values[ data_last_index ] );
				data_reverse_map[ data_index ] = std::move( data_reverse_map[ data_last_index ] );

				// Use data we overwrote with to find and update its indirection array link with the data for our new
				// location
				m_slot_indirection[ data_reverse_map[ data_index ] ].index = data_index;
			}

			// Increment generation, now remaining handles will mismatch on usage
			increment_generation( m_slot_indirection[ handle_index ] );

			// We pop the tail as that is either us directly or what we moved from to overwrite ourselves
			m_data.pop_back();

			// Start free list if empty or chain into existing free list
			if ( m_free_list_head == slot_count() )
			{
				m_free_list_head = handle_index;
			}
			else
			{
				m_slot_indirection[ m_free_list_tail ].index = handle_index;
			}

			// Is always the new tail of the free list
			m_free_list_tail = handle_index;
		}

		/// @brief Get the handle for the entry the iterator refers to
		/// @param pos The iterator to get the handle for
		/// @return The handle to the entry for the iterator, or null handle if end iterator
		[[nodiscard]] handle_type get_valid_handle_at( const size_type data_index ) const noexcept
		{
			const size_type indirection_index = m_data.data_reverse_map()[ data_index ];
			const size_type generation = m_slot_indirection[ indirection_index ].generation;
			return handle_type{ indirection_index, generation };
		}

		/// @brief Underlying container containing the data and reverse map
		underlying_container m_data;

		/// @brief Indirection array, lookup from handle.index -> m_data
		/// @details Handles returned by the API provide indexes into this array, which is stable, to then index into
		/// the actual data.
		/// The handle's indexes are also an in built free list, if an entry is in the free list its index points to the
		/// next entry in this array that is part of the free list.
		/// If the index is itself then it is the end of the free list.
		indirection_vector m_slot_indirection;

		/// @brief index into slot array for the start of the free list
		/// @details Is either equal to m_free_list_tail and slot_count() when empty
		/// Or is > 0 and < slot_count() and points to start of free list, with each slot pointing to the
		/// next entry in the free list until m_free_list_tail.
		/// Tail can be equal to head if there is only one free slot.
		size_type m_free_list_head = 0;

		/// @brief index into slot array for the end of the free list
		size_type m_free_list_tail = 0;
	};

	namespace pmr
	{
		template <
			typename T,
			std::size_t HandleTotalBits = sizeof( std::uint32_t ) * CHAR_BIT,
			std::size_t GenerationBits = HandleTotalBits / 4>
		using dense_slot_map =
			mclo::dense_slot_map<T, HandleTotalBits, GenerationBits, std::pmr::polymorphic_allocator<T>>;
	}
}

namespace std
{
	template <
		typename T,
		std::size_t HandleTotalBits,
		std::size_t GenerationBits,
		typename Allocator,
		typename Predicate>
	auto erase_if( mclo::dense_slot_map<T, HandleTotalBits, GenerationBits, Allocator>& map, Predicate pred )
	{
		auto first = map.begin();
		const auto old_size = map.size();
		while ( first != map.end() )
		{
			if ( pred( *first ) )
			{
				first = map.erase( first );
			}
			else
			{
				++first;
			}
		}
		return old_size - map.size();
	}
}
