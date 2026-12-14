#pragma once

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

			uninitialized_alloc_guard( Allocator& alloc, const std::size_t count )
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
			std::size_t m_count = 0;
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
			using pointer = typename alloc_traits::pointer;
			using const_pointer = typename alloc_traits::const_pointer;
			using difference_type = std::ptrdiff_t;

		private:
			static constexpr std::size_t buffer_alignment = std::max( alignof( value_type ), alignof( size_type ) );

			struct alignas( buffer_alignment ) aligned_buffer
			{
				std::byte buffer[ buffer_alignment ];
			};

			using void_pointer = typename alloc_traits::void_pointer;

			using byte_allocator_type = typename alloc_traits::template rebind_alloc<std::byte>;
			using byte_pointer = typename std::allocator_traits<byte_allocator_type>::pointer;

			using buffer_allocator_type = typename alloc_traits::template rebind_alloc<aligned_buffer>;
			using buffer_alloc_traits = std::allocator_traits<buffer_allocator_type>;
			using buffer_pointer = typename buffer_alloc_traits::pointer;

			using size_allocator_type = typename alloc_traits::template rebind_alloc<size_type>;
			using size_alloc_traits = std::allocator_traits<size_allocator_type>;
			using size_pointer = typename size_alloc_traits::pointer;

		public:
			dense_slot_map_data() noexcept( std::is_nothrow_default_constructible_v<allocator_type> ) = default;

			explicit dense_slot_map_data( const allocator_type& allocator ) noexcept
				: m_allocator( allocator )
			{
			}

			dense_slot_map_data( const dense_slot_map_data& other )
				: m_allocator( alloc_traits::select_on_container_copy_construction( other.m_allocator ) )
			{
				copy_from( other );
			}

			dense_slot_map_data( const dense_slot_map_data& other, const allocator_type& allocator )
				: m_allocator( allocator )
			{
				copy_from( other );
			}

			dense_slot_map_data( dense_slot_map_data&& other ) noexcept
				: m_data( std::exchange( other.m_data, nullptr ) )
				, m_data_reverse_map( std::exchange( other.m_data_reverse_map, nullptr ) )
				, m_size( std::exchange( other.m_size, 0 ) )
				, m_capacity( std::exchange( other.m_capacity, 0 ) )
				, m_allocator( std::move( other.m_allocator ) )
			{
			}

			dense_slot_map_data( dense_slot_map_data&& other, const allocator_type& allocator )
				: m_allocator( allocator )
			{
				if ( m_allocator == other.m_allocator )
				{
					m_data = std::exchange( other.m_data, nullptr );
					m_data_reverse_map = std::exchange( other.m_data_reverse_map, nullptr );
					m_size = std::exchange( other.m_size, 0 );
					m_capacity = std::exchange( other.m_capacity, 0 );
				}
				else if ( other.m_size > 0 )
				{
					reserve( other.m_size );
					uninitialized_move_values( other.m_data, other.m_size, m_data );
					uninitialized_move_reverse_map( other.m_data_reverse_map, other.m_size, m_data_reverse_map );
					m_size = other.m_size;
					other.clear();
				}
			}

			dense_slot_map_data& operator=( const dense_slot_map_data& other )
			{
				if ( this == &other )
				{
					return *this;
				}
				clear();
				if constexpr ( alloc_traits::propagate_on_container_copy_assignment::value )
				{
					if ( m_allocator != other.m_allocator )
					{
						deallocate_buffer();
					}
					m_allocator = other.m_allocator;
				}
				copy_from( other );
				return *this;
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
					m_data = std::exchange( other.m_data, nullptr );
					m_data_reverse_map = std::exchange( other.m_data_reverse_map, nullptr );
					m_size = std::exchange( other.m_size, 0 );
					m_capacity = std::exchange( other.m_capacity, 0 );
				}
				else if ( m_allocator == other.m_allocator )
				{
					deallocate_buffer();
					m_data = std::exchange( other.m_data, nullptr );
					m_data_reverse_map = std::exchange( other.m_data_reverse_map, nullptr );
					m_size = std::exchange( other.m_size, 0 );
					m_capacity = std::exchange( other.m_capacity, 0 );
				}
				else
				{
					if ( other.m_size > 0 )
					{
						reserve( other.m_size );
						uninitialized_move_values( other.m_data, other.m_size, m_data );
						uninitialized_move_reverse_map( other.m_data_reverse_map, other.m_size, m_data_reverse_map );
						m_size = other.m_size;
					}
					other.clear();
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
				swap( m_data, other.m_data );
				swap( m_data_reverse_map, other.m_data_reverse_map );
				swap( m_size, other.m_size );
				swap( m_capacity, other.m_capacity );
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
				return MaxSize;
			}

			[[nodiscard]] allocator_type get_allocator() const noexcept
			{
				return m_allocator;
			}

			[[nodiscard]] pointer values() const noexcept
			{
				return m_data;
			}
			[[nodiscard]] size_pointer data_reverse_map() const noexcept
			{
				return m_data_reverse_map;
			}

			template <typename... Args>
			void emplace_back( const size_type index, Args&&... args )
			{
				if ( m_size == m_capacity ) [[unlikely]]
				{
					emplace_back_reallocate( index, std::forward<Args>( args )... );
					return;
				}
				alloc_traits::construct(
					m_allocator, std::to_address( m_data + m_size ), std::forward<Args>( args )...
				);
				size_allocator_type size_allocator( m_allocator );
				size_alloc_traits::construct( size_allocator, std::to_address( m_data_reverse_map + m_size ), index );
				++m_size;
			}

			void pop_back() noexcept
			{
				MCLO_DEBUG_ASSERT( m_size > size_type( 0 ), "Size should be greater than 0" );
				--m_size;
				alloc_traits::destroy( m_allocator, std::to_address( m_data + m_size ) );
				size_allocator_type size_allocator( m_allocator );
				size_alloc_traits::destroy( size_allocator, std::to_address( m_data_reverse_map + m_size ) );
			}

			void clear() noexcept
			{
				destroy_elements();
				m_size = 0;
			}

			void reserve( const size_type num_objects )
			{
				if ( num_objects <= m_capacity )
				{
					return;
				}
				if ( num_objects > max_size() ) [[unlikely]]
				{
					throw std::length_error( "dense_slot_map exceeds max_size" );
				}

				const size_type new_capacity = calculate_new_capacity( num_objects );
				const std::size_t buffer_count = checked_size_in_aligned_buffers( new_capacity );
				buffer_allocator_type buffer_allocator( m_allocator );
				uninitialized_alloc_guard alloc_guard( buffer_allocator, buffer_count );

				const auto new_bytes = static_cast<byte_pointer>( static_cast<void_pointer>( alloc_guard.value() ) );
				const auto new_data = static_cast<pointer>( static_cast<void_pointer>( alloc_guard.value() ) );
				const auto new_data_reverse_map = static_cast<size_pointer>(
					static_cast<void_pointer>( new_bytes + reverse_map_byte_offset( new_capacity ) )
				);

				if constexpr (
					std::is_nothrow_move_constructible_v<value_type> || !std::is_copy_constructible_v<value_type>
				)
				{
					uninitialized_move_values( m_data, m_size, new_data );
				}
				else
				{
					uninitialized_copy_values( m_data, m_size, new_data );
				}

				static_assert(
					std::is_nothrow_move_constructible_v<size_type>,
					"Moving size does not throw exceptions, if it does we need a guard object for our "
					"constructed objects"
				);
				uninitialized_move_reverse_map( m_data_reverse_map, m_size, new_data_reverse_map );

				destroy_elements();
				deallocate_buffer();

				alloc_guard.release();

				m_data = new_data;
				m_data_reverse_map = new_data_reverse_map;
				m_capacity = new_capacity;
			}

		private:
			template <typename... Args>
			void emplace_back_reallocate( const size_type index, Args&&... args )
			{
				if ( m_size >= max_size() ) [[unlikely]]
				{
					throw std::length_error( "dense_slot_map exceeds max_size" );
				}

				const size_type new_capacity = calculate_new_capacity( static_cast<size_type>( m_size + 1 ) );
				const std::size_t buffer_count = checked_size_in_aligned_buffers( new_capacity );
				buffer_allocator_type buffer_allocator( m_allocator );
				uninitialized_alloc_guard alloc_guard( buffer_allocator, buffer_count );

				const auto new_bytes = static_cast<byte_pointer>( static_cast<void_pointer>( alloc_guard.value() ) );
				const auto new_data = static_cast<pointer>( static_cast<void_pointer>( alloc_guard.value() ) );
				const auto new_data_reverse_map = static_cast<size_pointer>(
					static_cast<void_pointer>( new_bytes + reverse_map_byte_offset( new_capacity ) )
				);

				// Construct the new element before relocating existing elements so args may alias into *this.
				alloc_traits::construct(
					m_allocator, std::to_address( new_data + m_size ), std::forward<Args>( args )...
				);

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
				new_element_guard elem_guard{ m_allocator, std::to_address( new_data + m_size ) };

				if constexpr (
					std::is_nothrow_move_constructible_v<value_type> || !std::is_copy_constructible_v<value_type>
				)
				{
					uninitialized_move_values( m_data, m_size, new_data );
				}
				else
				{
					uninitialized_copy_values( m_data, m_size, new_data );
				}

				static_assert(
					std::is_nothrow_move_constructible_v<size_type>,
					"Moving size does not throw exceptions, if it does we need a guard object for our "
					"constructed objects"
				);
				uninitialized_move_reverse_map( m_data_reverse_map, m_size, new_data_reverse_map );
				size_allocator_type size_allocator( m_allocator );
				size_alloc_traits::construct( size_allocator, std::to_address( new_data_reverse_map + m_size ), index );

				elem_guard.elem = nullptr;
				destroy_elements();
				deallocate_buffer();

				alloc_guard.release();

				m_data = new_data;
				m_data_reverse_map = new_data_reverse_map;
				m_capacity = new_capacity;
				++m_size;
			}

			void uninitialized_copy_reverse_map(
				const size_pointer source, const size_type count, const size_pointer destination
			)
			{
				if constexpr (
					detail::allocator_has_default_construct<size_allocator_type, size_type, const size_type&>
				)
				{
					std::uninitialized_copy_n( source, count, destination );
				}
				else
				{
					size_allocator_type size_allocator( m_allocator );
					for ( size_type i = 0; i < count; ++i )
					{
						size_alloc_traits::construct( size_allocator, std::to_address( destination + i ), source[ i ] );
					}
				}
			}

			void uninitialized_move_reverse_map(
				const size_pointer source, const size_type count, const size_pointer destination
			)
			{
				if constexpr ( detail::allocator_has_default_construct<size_allocator_type, size_type, size_type&&> )
				{
					std::uninitialized_move_n( source, count, destination );
				}
				else
				{
					size_allocator_type size_allocator( m_allocator );
					for ( size_type i = 0; i < count; ++i )
					{
						size_alloc_traits::construct(
							size_allocator, std::to_address( destination + i ), std::move( source[ i ] )
						);
					}
				}
			}

			void uninitialized_copy_values( const_pointer source, const size_type count, pointer destination )
			{
				if constexpr ( detail::allocator_has_default_construct<allocator_type, value_type, const value_type&> )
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
							alloc_traits::construct(
								m_allocator, std::to_address( destination + constructed ), source[ constructed ]
							);
						}
					}
					catch ( ... )
					{
						if constexpr ( !detail::allocator_can_skip_destroy<allocator_type, value_type> )
						{
							for ( size_type index = constructed; index > 0; --index )
							{
								alloc_traits::destroy( m_allocator, std::to_address( destination + ( index - 1 ) ) );
							}
						}
						throw;
					}
				}
			}

			void uninitialized_move_values( pointer source, const size_type count, pointer destination )
			{
				if constexpr ( detail::allocator_has_default_construct<allocator_type, value_type, value_type&&> )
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
								m_allocator,
								std::to_address( destination + constructed ),
								std::move( source[ constructed ] )
							);
						}
					}
					catch ( ... )
					{
						if constexpr ( !detail::allocator_can_skip_destroy<allocator_type, value_type> )
						{
							for ( size_type index = constructed; index > 0; --index )
							{
								alloc_traits::destroy( m_allocator, std::to_address( destination + ( index - 1 ) ) );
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
						alloc_traits::destroy( m_allocator, std::to_address( m_data + ( index - 1 ) ) );
					}
				}
				if constexpr ( !detail::allocator_can_skip_destroy<size_allocator_type, size_type> )
				{
					size_allocator_type size_allocator( m_allocator );
					for ( size_type index = m_size; index > 0; --index )
					{
						size_alloc_traits::destroy(
							size_allocator, std::to_address( m_data_reverse_map + ( index - 1 ) )
						);
					}
				}
			}

			void deallocate_buffer() noexcept
			{
				if ( m_data )
				{
					buffer_allocator_type buffer_allocator( m_allocator );
					buffer_alloc_traits::deallocate(
						buffer_allocator,
						static_cast<buffer_pointer>( static_cast<void_pointer>( m_data ) ),
						size_in_aligned_buffers( m_capacity )
					);
					m_data = nullptr;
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

			[[nodiscard]] static constexpr std::size_t size_in_aligned_buffers( const size_type num_objects ) noexcept
			{
				const std::size_t data_reverse_map_size = sizeof( size_type ) * static_cast<std::size_t>( num_objects );
				const std::size_t data_size = reverse_map_byte_offset( num_objects ) + data_reverse_map_size;
				return mclo::ceil_divide( data_size, sizeof( aligned_buffer ) );
			}

			[[nodiscard]] static std::size_t checked_size_in_aligned_buffers( const size_type num_objects )
			{
				constexpr std::size_t max_bytes =
					std::numeric_limits<std::size_t>::max() - ( sizeof( aligned_buffer ) - 1 );
				constexpr std::size_t per_element = sizeof( value_type ) + sizeof( size_type );
				const std::size_t count = static_cast<std::size_t>( num_objects );
				if ( count > ( max_bytes - ( alignof( size_type ) - 1 ) ) / per_element ) [[unlikely]]
				{
					throw std::bad_array_new_length();
				}
				return size_in_aligned_buffers( num_objects );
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

			void copy_from( const dense_slot_map_data& other )
			{
				MCLO_DEBUG_ASSERT( m_size == size_type( 0 ), "Size should be 0" );
				reserve( other.m_size );
				uninitialized_copy_values( other.m_data, other.m_size, m_data );
				static_assert(
					std::is_nothrow_copy_constructible_v<size_type>,
					"Copying size does not throw exceptions, if it does we need a guard object for our "
					"constructed objects"
				);
				uninitialized_copy_reverse_map( other.m_data_reverse_map, other.m_size, m_data_reverse_map );
				m_size = other.m_size;
			}

			/// @brief Contiguous array of data for fast iteration over all elements
			/// @details Order will be changed upon erasure
			pointer m_data = nullptr;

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
	/// @tparam HandleTotalBits Total number of bits for the handle type to use, smallest integer type to fit these bits
	/// will be the handle representation type, defaults to a std::uint32_t. More bits = larger max size & generation
	/// but larger handle.
	/// @tparam GenerationBits Number of the total bits in the handle representation type used for generation checking,
	/// defaults to 1/4 of the total bits. More bits = lower max size but higher generation before wrapping
	/// @tparam Allocator The allocator used by the backing vectors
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

		class [[nodiscard]] emplace_guard
		{
		public:
			explicit emplace_guard( underlying_container& map ) noexcept
				: ptr( &map )
			{
			}

			emplace_guard( const emplace_guard& ) = delete;
			emplace_guard& operator=( const emplace_guard& ) = delete;

			~emplace_guard()
			{
				if ( ptr ) [[unlikely]]
				{
					ptr->pop_back();
				}
			}

			void release() noexcept
			{
				ptr = nullptr;
			}

		private:
			underlying_container* ptr = nullptr;
		};

		struct [[nodiscard]] noop_guard
		{
			explicit noop_guard( const underlying_container& ) noexcept
			{
			}

			void release() noexcept
			{
			}
		};

		using alloc_traits = std::allocator_traits<Allocator>;
		using indirection_alloc = typename alloc_traits::template rebind_alloc<handle_type>;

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

		dense_slot_map() noexcept( std::is_nothrow_default_constructible_v<allocator_type> ) = default;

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

		dense_slot_map( const dense_slot_map& ) = default;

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
					  ? std::vector<handle_type, indirection_alloc>(
							std::move( other.m_slot_indirection ), indirection_alloc( allocator )
						)
					  : std::vector<handle_type, indirection_alloc>(
							other.m_slot_indirection, indirection_alloc( allocator )
						)
			  )
		{
			m_data = underlying_container( std::move( other.m_data ), allocator );
			m_free_list_head = std::exchange( other.m_free_list_head, 0 );
			m_free_list_tail = std::exchange( other.m_free_list_tail, 0 );
			other.m_slot_indirection.clear();
		}

		dense_slot_map& operator=( const dense_slot_map& ) = default;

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
					std::vector<handle_type, indirection_alloc> new_indirection(
						other.m_slot_indirection, m_slot_indirection.get_allocator()
					);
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
		/// @post Provides a strong exception guarantee, if an exception is thrown no change to the container is made
		/// @tparam ...Args Type of arguments to construct from
		/// @param ...arguments Arguments to construct from
		/// @return Result containing a reference to the created entry and the handle to it
		template <typename... Args>
		[[nodiscard]] emplace_result emplace_and_get( Args&&... arguments )
		{
			const size_type current_size = size();
			if ( current_size >= max_size() ) [[unlikely]]
			{
				throw_too_big();
			}
			if ( current_size < slot_count() )
			{
				return emplace_and_get_with_guard<noop_guard>( std::forward<Args>( arguments )... );
			}
			MCLO_DEBUG_ASSERT( current_size == slot_count(), "Size should be less than or equal to slot_count" );
			return emplace_and_get_with_guard<emplace_guard>( std::forward<Args>( arguments )... );
		}

		/// @brief Emplace an entry into the slot map constructed from arguments
		/// @post Provides a strong exception guarantee, if an exception is thrown no change to the container is made
		/// @tparam ...Args Type of arguments to construct from
		/// @param ...arguments Arguments to construct from
		/// @return handle to the created entry
		template <typename... Args>
		[[nodiscard]] handle_type emplace( Args&&... arguments )
		{
			return emplace_and_get( std::forward<Args>( arguments )... ).handle;
		}

		/// @brief Insert a copy into the slot map
		/// @post Provides a strong exception guarantee, if an exception is thrown no change to the container is made
		/// @param object Reference to the object to copy into the slot map
		/// @return handle to the created entry
		[[nodiscard]] handle_type insert( const_reference object )
		{
			return emplace( object );
		}

		/// @brief Insert a move into the slot map
		/// @post Provides a strong exception guarantee, if an exception is thrown no change to the container is made
		/// @param object Reference to the object to move into the slot map
		/// @return handle to the created entry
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

			m_slot_indirection.reserve( amount );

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
					m_slot_indirection.resize( old_num_slots );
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
			m_data.reserve( amount );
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
		iterator erase( const const_iterator pos ) noexcept( std::is_nothrow_move_assignable_v<T> )
		{
			if ( pos == end() ) [[unlikely]]
			{
				return end();
			}
			const size_type data_index = static_cast<size_type>( std::distance( cbegin(), pos ) );
			erase_valid_handle( get_valid_handle_at( data_index ) );
			return begin() + data_index;
		}

		/// @brief Erase the element at the handle if it exists returning the data it contained, else return an empty
		/// optional
		/// @param handle The handle to move the data from then erase
		/// @return Contains the data at the handle's location, else an empty optional
		[[nodiscard]] std::optional<value_type> pop(
			const handle_type handle
		) noexcept( std::is_nothrow_move_constructible_v<T> && std::is_nothrow_move_assignable_v<T> )
		{
			const pointer ptr = lookup( handle );
			if ( !ptr ) [[unlikely]]
			{
				return std::nullopt;
			}

			T object( std::move( *ptr ) );
			erase_valid_handle( handle );
			return object;
		}

		/// @brief Erase the element at the handle if it exists returning the data it contained, else return an empty
		/// optional
		/// @param pos The iterator to move the data from then erase
		/// @return Contains the data at the iterator's location, else an empty optional
		[[nodiscard]] std::optional<value_type> pop(
			const const_iterator pos
		) noexcept( std::is_nothrow_move_constructible_v<T> && std::is_nothrow_move_assignable_v<T> )
		{
			if ( pos == end() ) [[unlikely]]
			{
				return std::nullopt;
			}

			const size_type data_index = static_cast<size_type>( std::distance( cbegin(), pos ) );
			T object( std::move( m_data.values()[ data_index ] ) );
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
				++handle.generation;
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
			// index is in bounds and matching generation, if slot re-used and our handle is out of date generation
			// mismatches
			return handle.index < slot_count() && m_slot_indirection[ handle.index ].generation == handle.generation;
		}

		/// @brief Lookup an entry in the slot map
		/// @param handle The handle to lookup
		/// @return Const pointer to the object the handle refers to, or nullptr if an invalid handle
		[[nodiscard]] const_pointer lookup( const handle_type handle ) const noexcept
		{
			if ( handle.index >= slot_count() ) [[unlikely]]
			{
				return nullptr;
			}

			const handle_type indirection_handle = m_slot_indirection[ handle.index ];
			if ( indirection_handle.generation != handle.generation )
			{
				return nullptr;
			}

			return m_data.values() + indirection_handle.index;
		}

		/// @brief Lookup an entry in the slot map
		/// @param handle The handle to lookup
		/// @return Mutable pointer to the object the handle refers to, or nullptr if an invalid handle
		[[nodiscard]] pointer lookup( const handle_type handle ) noexcept
		{
			if ( handle.index >= slot_count() ) [[unlikely]]
			{
				return nullptr;
			}

			const handle_type indirection_handle = m_slot_indirection[ handle.index ];
			if ( indirection_handle.generation != handle.generation )
			{
				return nullptr;
			}

			return m_data.values() + indirection_handle.index;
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
			return m_data.max_size();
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
			return std::to_address( m_data.values() );
		}
		[[nodiscard]] const value_type* data() const noexcept
		{
			return std::to_address( m_data.values() );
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

		/// @brief Emplace an entry into the slot map constructed from arguments
		/// @post Provides a strong exception guarantee, if an exception is thrown no change to the container is made
		/// @tparam ...Args Type of arguments to construct from
		/// @param ...arguments Arguments to construct from
		/// @return Result containing a reference to the created entry and the handle to it
		template <typename GuardType, typename... Args>
		[[nodiscard]] emplace_result emplace_and_get_with_guard( Args&&... arguments )
		{
			const size_type slot_index = m_free_list_head;

			// Insert our data, if this throws we've no clean up needed so we do it first since it is most possible to
			// throw due to user constructors
			m_data.emplace_back( slot_index, std::forward<Args>( arguments )... );

			GuardType guard( m_data );

			const size_type old_num_slots = slot_count();

			// Free list empty so we add a new index
			const bool needs_new_index = m_free_list_head == old_num_slots;

			// Free list empty or last in free list, we need to update the head + tail to the new sentinel size
			const bool mark_empty_free_list = needs_new_index || m_free_list_head == m_free_list_tail;

			const size_type new_num_slots = old_num_slots + static_cast<size_type>( needs_new_index );

			if ( needs_new_index )
			{
				// If this throws we've not modified the free list head or tail yet
				m_slot_indirection.push_back( handle_type{ new_num_slots, {} } );
			}

			MCLO_DEBUG_ASSERT( new_num_slots == slot_count(), "New num slots should equal slot_count" );

			// We're safe now to return without cleanup, remaining changes are noexcept
			guard.release();

			// Our re-used handle for this object
			handle_type& handle = m_slot_indirection[ slot_index ];

			if ( mark_empty_free_list )
			{
				m_free_list_tail = m_free_list_head = new_num_slots;
			}
			else // Advance free list
			{
				m_free_list_head = handle.index;
			}

			// Set handle's index to point to that
			const size_type data_index = m_data.size() - 1;
			handle.index = data_index;

			// We return the original slot index and the generation, generation will be changed in erasure for
			// invalidating existing handles
			return { m_data.values()[ data_index ], { slot_index, handle.generation } };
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
				const pointer values = m_data.values();
				const auto data_reverse_map = m_data.data_reverse_map();

				// Overwrite our object with tail to maintain a contiguous array of data
				values[ data_index ] = std::move( values[ data_last_index ] );
				data_reverse_map[ data_index ] = std::move( data_reverse_map[ data_last_index ] );

				// Use data we overwrote with to find and update its indirection array link with the data for our new
				// location
				m_slot_indirection[ data_reverse_map[ data_index ] ].index = data_index;
			}

			// Increment generation, now remaining handles will mismatch on usage
			++m_slot_indirection[ handle_index ].generation;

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
		std::vector<handle_type, indirection_alloc> m_slot_indirection;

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
