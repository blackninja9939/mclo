#pragma once

#include "mclo/debug/assert.hpp"
#include "mclo/memory/detail/allocator_traits.hpp"
#include "mclo/numeric/align.hpp"
#include "mclo/numeric/math.hpp"
#include "mclo/numeric/standard_integer_type.hpp"
#include "mclo/platform/attributes.hpp"
#include "mclo/utility/synth_three_way.hpp"

#include <algorithm>
#include <compare>
#include <concepts>
#include <cstddef>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <memory>
#include <memory_resource>
#include <new>
#include <ranges>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace mclo
{
	namespace detail
	{
		template <typename T>
		concept flexible_array_size = standard_unsigned_integral<T> && std::same_as<T, std::remove_cv_t<T>>;
	}

	/// @brief Header stored inline ahead of a @ref flexible_array's elements, holding the element count.
	/// @tparam Size An unqualified standard unsigned integer type used to store the count.
	template <detail::flexible_array_size Size>
	struct flexible_array_header
	{
		Size m_size = 0;
	};

	/// @brief A fixed-size, heap-allocated array storing its size header and elements in a single allocation.
	/// @details Allocates one contiguous block holding a @ref flexible_array_header followed by the elements (a
	/// "flexible array member" layout), so the size and data share one allocation and are always contiguous in memory.
	/// The size is fixed at construction; there is no resizing or capacity beyond the element count. An empty array
	/// performs no allocation.
	/// @tparam T The element type.
	/// @tparam Size An unqualified standard unsigned integer type; smaller types shrink the header overhead.
	/// @tparam Allocator The allocator type. Fancy pointers are not supported.
	template <typename T, detail::flexible_array_size Size = std::size_t, typename Allocator = std::allocator<T>>
	class flexible_array
	{
		using header_type = flexible_array_header<Size>;

		static constexpr std::size_t required_alignment = std::max( alignof( header_type ), alignof( T ) );

		struct alignas( required_alignment ) aligned_buffer
		{
			std::byte buffer[ required_alignment ];
		};

		using alloc_traits = std::allocator_traits<Allocator>;
		using buffer_allocator = typename alloc_traits::template rebind_alloc<aligned_buffer>;
		using buffer_alloc_traits = std::allocator_traits<buffer_allocator>;
		using buffer_size_type = typename buffer_alloc_traits::size_type;

		static_assert(
			std::is_same_v<typename alloc_traits::pointer, T*>, "flexible_array does not support fancy pointers"
		);

	public:
		/// @brief The element type.
		using value_type = T;
		/// @brief The unsigned integer type used for the size.
		using size_type = Size;
		/// @brief Signed type for representing distances between elements.
		using difference_type = std::ptrdiff_t;
		/// @brief Pointer to an element.
		using pointer = T*;
		/// @brief Pointer to a const element.
		using const_pointer = const T*;
		/// @brief Reference to an element.
		using reference = T&;
		/// @brief Reference to a const element.
		using const_reference = const T&;
		/// @brief Random-access iterator over elements.
		using iterator = T*;
		/// @brief Random-access const iterator over elements.
		using const_iterator = const T*;
		/// @brief Reverse iterator over elements.
		using reverse_iterator = std::reverse_iterator<iterator>;
		/// @brief Reverse const iterator over elements.
		using const_reverse_iterator = std::reverse_iterator<const_iterator>;
		/// @brief The allocator type.
		using allocator_type = Allocator;

		/// @brief Constructs an empty array with no allocation.
		flexible_array() noexcept( std::is_nothrow_default_constructible_v<Allocator> ) = default;

		/// @brief Constructs an empty array using @p allocator, performing no allocation.
		explicit flexible_array( const Allocator& allocator ) noexcept
			: m_allocator( allocator )
		{
		}

		/// @brief Constructs an array of @p size value-initialised elements.
		/// @param size The number of elements to allocate and value-initialise.
		/// @param allocator The allocator to use.
		explicit flexible_array( const Size size, const Allocator& allocator = Allocator() )
			requires detail::allocator_constructible<Allocator, T>
			: m_allocator( allocator )
		{
			if ( size > 0 )
			{
				m_header = allocate_and_default_construct( m_allocator, size );
			}
		}

		/// @brief Constructs an array of @p size copies of @p value.
		/// @param size The number of elements to allocate and copy-construct.
		/// @param value The value to copy into each element.
		/// @param allocator The allocator to use.
		flexible_array( const Size size, const T& value, const Allocator& allocator = Allocator() )
			requires detail::allocator_constructible<Allocator, T, const T&>
			: m_allocator( allocator )
		{
			if ( size > 0 )
			{
				m_header = allocate_and_fill( m_allocator, size, value );
			}
		}

		/// @brief Constructs from an initializer list of elements.
		/// @param init The initializer list to copy elements from.
		/// @param allocator The allocator to use.
		flexible_array( const std::initializer_list<T> init, const Allocator& allocator = Allocator() )
			requires detail::allocator_constructible<Allocator, T, const T&>
			: flexible_array( init.begin(), init.end(), allocator )
		{
		}

		/// @brief Constructs from the elements in the iterator range [@p first, @p last).
		/// @param first Iterator to the first element to copy.
		/// @param last Sentinel marking the end of the range.
		/// @param allocator The allocator to use.
		template <std::forward_iterator It, std::sentinel_for<It> Sentinel>
			requires detail::allocator_constructible<Allocator, T, std::iter_reference_t<It>>
		flexible_array( It first, Sentinel last, const Allocator& allocator = Allocator() )
			: m_allocator( allocator )
		{
			const auto dist = std::ranges::distance( first, last );
			MCLO_DEBUG_ASSERT( dist >= 0, "Invalid negative iterator range distance" );
			if ( dist > 0 )
			{
				if constexpr (
					std::numeric_limits<std::iter_difference_t<It>>::digits > std::numeric_limits<Size>::digits
				)
				{
					if ( dist > static_cast<std::iter_difference_t<It>>( max_size() ) )
					{
						throw std::bad_array_new_length();
					}
				}
				m_header = allocate_and_copy( m_allocator, static_cast<Size>( dist ), first );
			}
		}

		/// @brief Constructs from the elements of @p range.
		/// @param range The forward range to copy elements from.
		/// @param allocator The allocator to use.
		template <std::ranges::forward_range Range>
			requires( !std::same_as<std::remove_cvref_t<Range>, flexible_array> )
			&& detail::allocator_constructible<Allocator, T, std::ranges::range_reference_t<Range>>
		flexible_array( Range&& range, const Allocator& allocator = Allocator() )
			: flexible_array( std::ranges::begin( range ), std::ranges::end( range ), allocator )
		{
		}

		/// @brief Copy constructor. Copies @p other's elements into a new allocation.
		flexible_array( const flexible_array& other )
			requires detail::allocator_constructible<Allocator, T, const T&>
			: flexible_array( other, alloc_traits::select_on_container_copy_construction( other.m_allocator ) )
		{
		}

		/// @brief Allocator-extended copy constructor.
		/// @param other The array to copy from.
		/// @param allocator The allocator to use.
		flexible_array( const flexible_array& other, const Allocator& allocator )
			requires detail::allocator_constructible<Allocator, T, const T&>
			: m_allocator( allocator )
		{
			const Size count = other.size();
			if ( count > 0 )
			{
				m_header = allocate_and_copy( m_allocator, count, other.element_data() );
			}
		}

		/// @brief Move constructor. Takes over @p other's allocation, leaving it empty.
		flexible_array( flexible_array&& other ) noexcept
			: m_header( std::exchange( other.m_header, nullptr ) )
			, m_allocator( std::move( other.m_allocator ) )
		{
		}

		/// @brief Allocator-extended move constructor.
		/// @details Steals @p other's allocation when allocators compare equal; otherwise moves elements into a new
		/// allocation using @p allocator.
		/// @param other The array to move from.
		/// @param allocator The allocator to use.
		flexible_array( flexible_array&& other, const Allocator& allocator ) noexcept(
			alloc_traits::is_always_equal::value
		)
			: m_allocator( allocator )
		{
			if constexpr ( alloc_traits::is_always_equal::value )
			{
				m_header = std::exchange( other.m_header, nullptr );
			}
			else if ( m_allocator == other.m_allocator )
			{
				m_header = std::exchange( other.m_header, nullptr );
			}
			else
			{
				const Size count = other.size();
				if ( count > 0 )
				{
					m_header = allocate_and_move( m_allocator, count, other.element_data() );
					other.delete_all();
				}
			}
		}

		/// @brief Copy assignment. Replaces contents with a copy of @p other's elements (strong exception guarantee).
		flexible_array& operator=( const flexible_array& other )
			requires detail::allocator_constructible<Allocator, T, const T&>
		{
			if ( this != std::addressof( other ) )
			{
				constexpr bool update_alloc = alloc_traits::propagate_on_container_copy_assignment::value;
				const Size count = other.size();

				if constexpr ( update_alloc )
				{
					Allocator new_alloc = other.m_allocator;
					header_type* const new_header =
						count > 0 ? allocate_and_copy( new_alloc, count, other.element_data() ) : nullptr;
					delete_all();
					m_allocator = new_alloc;
					m_header = new_header;
				}
				else
				{
					header_type* const new_header =
						count > 0 ? allocate_and_copy( m_allocator, count, other.element_data() ) : nullptr;
					delete_all();
					m_header = new_header;
				}
			}
			return *this;
		}

		/// @brief Move assignment. Transfers ownership when allocators are compatible, or element-wise moves otherwise.
		flexible_array& operator=( flexible_array&& other ) noexcept(
			alloc_traits::propagate_on_container_move_assignment::value || alloc_traits::is_always_equal::value
		)
		{
			if ( this != std::addressof( other ) )
			{
				// An element of the old allocation may own other.
				if constexpr ( alloc_traits::propagate_on_container_move_assignment::value )
				{
					flexible_array old( std::move( *this ) );
					m_allocator = std::move( other.m_allocator );
					m_header = std::exchange( other.m_header, nullptr );
				}
				else
				{
					flexible_array replacement( std::move( other ), m_allocator );
					std::swap( m_header, replacement.m_header );
				}
			}
			return *this;
		}

		/// @brief Destructor. Destroys the elements and frees the allocation.
		~flexible_array()
		{
			delete_all();
		}

		/// @brief Returns a copy of the allocator.
		[[nodiscard]] allocator_type get_allocator() const noexcept
		{
			return m_allocator;
		}

		/// @brief Returns the number of elements.
		[[nodiscard]] size_type size() const noexcept
		{
			return m_header ? m_header->m_size : 0;
		}

		/// @brief Returns true if the array contains no elements.
		[[nodiscard]] bool empty() const noexcept
		{
			return m_header == nullptr;
		}

		/// @brief Returns the maximum number of elements this array can hold without overflowing size calculations.
		[[nodiscard]] static constexpr size_type max_size() noexcept
		{
			const std::size_t max_bytes = std::numeric_limits<std::size_t>::max() - ( sizeof( aligned_buffer ) - 1 );
			const std::size_t byte_limited = ( max_bytes - data_offset ) / sizeof( T );
			return static_cast<size_type>( std::min<std::size_t>( std::numeric_limits<Size>::max(), byte_limited ) );
		}

		/// @brief Returns a pointer to the elements, or @c nullptr if empty.
		[[nodiscard]] T* data() noexcept
		{
			return m_header ? element_data() : nullptr;
		}

		/// @brief Returns a const pointer to the elements, or @c nullptr if empty.
		[[nodiscard]] const T* data() const noexcept
		{
			return m_header ? element_data() : nullptr;
		}

		/// @brief Returns a reference to the element at @p index.
		/// @pre @p index must be less than @ref size().
		[[nodiscard]] reference operator[]( const Size index ) noexcept
		{
			MCLO_DEBUG_ASSERT( index < size(), "flexible_array index out of bounds" );
			return element_data()[ index ];
		}

		/// @brief Returns a const reference to the element at @p index.
		/// @pre @p index must be less than @ref size().
		[[nodiscard]] const_reference operator[]( const Size index ) const noexcept
		{
			MCLO_DEBUG_ASSERT( index < size(), "flexible_array index out of bounds" );
			return element_data()[ index ];
		}

		/// @brief Returns a reference to the element at @p index with bounds checking.
		/// @throws std::out_of_range if @p index >= @ref size().
		[[nodiscard]] reference at( const Size index )
		{
			if ( index >= size() )
			{
				throw std::out_of_range( "flexible_array::at index out of bounds" );
			}
			return element_data()[ index ];
		}

		/// @brief Returns a const reference to the element at @p index with bounds checking.
		/// @throws std::out_of_range if @p index >= @ref size().
		[[nodiscard]] const_reference at( const Size index ) const
		{
			if ( index >= size() )
			{
				throw std::out_of_range( "flexible_array::at index out of bounds" );
			}
			return element_data()[ index ];
		}

		/// @brief Returns a reference to the first element.
		/// @pre The array must not be empty.
		[[nodiscard]] reference front() noexcept
		{
			MCLO_DEBUG_ASSERT( !empty(), "Calling front() on empty flexible_array" );
			return element_data()[ 0 ];
		}

		/// @brief Returns a const reference to the first element.
		/// @pre The array must not be empty.
		[[nodiscard]] const_reference front() const noexcept
		{
			MCLO_DEBUG_ASSERT( !empty(), "Calling front() on empty flexible_array" );
			return element_data()[ 0 ];
		}

		/// @brief Returns a reference to the last element.
		/// @pre The array must not be empty.
		[[nodiscard]] reference back() noexcept
		{
			MCLO_DEBUG_ASSERT( !empty(), "Calling back() on empty flexible_array" );
			return element_data()[ m_header->m_size - 1 ];
		}

		/// @brief Returns a const reference to the last element.
		/// @pre The array must not be empty.
		[[nodiscard]] const_reference back() const noexcept
		{
			MCLO_DEBUG_ASSERT( !empty(), "Calling back() on empty flexible_array" );
			return element_data()[ m_header->m_size - 1 ];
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
			return m_header ? element_data() + m_header->m_size : nullptr;
		}
		/// @brief Returns a const iterator past the last element.
		[[nodiscard]] const_iterator end() const noexcept
		{
			return m_header ? element_data() + m_header->m_size : nullptr;
		}
		/// @brief Returns a const iterator past the last element.
		[[nodiscard]] const_iterator cend() const noexcept
		{
			return end();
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
			return const_reverse_iterator( end() );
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
			return const_reverse_iterator( begin() );
		}

		/// @brief Swaps the contents with @p other.
		void swap( flexible_array& other ) noexcept
		{
			if ( this == std::addressof( other ) )
			{
				return;
			}
			using std::swap;
			if constexpr ( alloc_traits::propagate_on_container_swap::value )
			{
				swap( m_allocator, other.m_allocator );
			}
			else if constexpr ( !alloc_traits::is_always_equal::value )
			{
				MCLO_DEBUG_ASSERT( m_allocator == other.m_allocator, "Containers incompatible for swap" );
			}
			swap( m_header, other.m_header );
		}

		/// @brief Swaps the contents of two arrays.
		friend void swap( flexible_array& lhs, flexible_array& rhs ) noexcept
		{
			lhs.swap( rhs );
		}

		/// @brief Compares two arrays element-wise for equality.
		[[nodiscard]] friend bool operator==( const flexible_array& lhs, const flexible_array& rhs ) noexcept(
			noexcept( bool( std::declval<const T&>() == std::declval<const T&>() ) )
		)
			requires std::equality_comparable<T>
		{
			return std::equal( lhs.begin(), lhs.end(), rhs.begin(), rhs.end() );
		}

		/// @brief Lexicographically compares two arrays.
		[[nodiscard]] friend auto operator<=>( const flexible_array& lhs, const flexible_array& rhs ) noexcept(
			noexcept( mclo::synth_three_way{}( std::declval<const T&>(), std::declval<const T&>() ) )
		)
			requires requires( const T& a, const T& b ) { mclo::synth_three_way{}( a, b ); }
		{
			return std::lexicographical_compare_three_way(
				lhs.begin(), lhs.end(), rhs.begin(), rhs.end(), mclo::synth_three_way{}
			);
		}

	private:
		struct allocation_guard
		{
			Allocator& m_alloc;
			header_type* m_header = nullptr;
			Size m_constructed = 0;

			allocation_guard( Allocator& alloc, const Size size )
				: m_alloc( alloc )
			{
				if ( size > max_size() )
				{
					throw std::bad_array_new_length();
				}
				buffer_allocator buf_alloc( m_alloc );
				const std::size_t count = total_buffer_count( size );
				if ( count > buffer_alloc_traits::max_size( buf_alloc ) )
				{
					throw std::bad_array_new_length();
				}
				aligned_buffer* const memory =
					buffer_alloc_traits::allocate( buf_alloc, static_cast<buffer_size_type>( count ) );
				m_header = new ( memory ) header_type{ size };
			}

			allocation_guard( const allocation_guard& ) = delete;
			allocation_guard& operator=( const allocation_guard& ) = delete;

			~allocation_guard()
			{
				if ( m_header )
				{
					if constexpr ( !detail::allocator_can_skip_destroy<Allocator, T> )
					{
						if ( m_constructed > 0 )
						{
							T* const elements = element_data_for( m_header );
							for ( Size index = m_constructed; index > 0; --index )
							{
								alloc_traits::destroy( m_alloc, elements + ( index - 1 ) );
							}
						}
					}
					deallocate_header( m_alloc, m_header );
				}
			}

			[[nodiscard]] T* elements() noexcept
			{
				// Raw unlaundered pointer into uninitialized storage; std::launder requires objects to already exist.
				return reinterpret_cast<T*>( reinterpret_cast<std::byte*>( m_header ) + data_offset );
			}

			[[nodiscard]] header_type* release() noexcept
			{
				return std::exchange( m_header, nullptr );
			}
		};

		static void deallocate_header( Allocator& allocator, header_type* const header ) noexcept
		{
			const auto count = static_cast<buffer_size_type>( total_buffer_count( header->m_size ) );
			std::destroy_at( header );
			buffer_allocator alloc( allocator );
			buffer_alloc_traits::deallocate( alloc, reinterpret_cast<aligned_buffer*>( header ), count );
		}

		[[nodiscard]] static T* element_data_for( header_type* const header ) noexcept
		{
			return std::launder( reinterpret_cast<T*>( reinterpret_cast<std::byte*>( header ) + data_offset ) );
		}

		[[nodiscard]] static const T* element_data_for( const header_type* const header ) noexcept
		{
			return std::launder(
				reinterpret_cast<const T*>( reinterpret_cast<const std::byte*>( header ) + data_offset )
			);
		}

		[[nodiscard]] T* element_data() noexcept
		{
			return element_data_for( m_header );
		}

		[[nodiscard]] const T* element_data() const noexcept
		{
			return element_data_for( m_header );
		}

		[[nodiscard]] static constexpr std::size_t total_buffer_count( const Size size ) noexcept
		{
			const std::size_t total_bytes = data_offset + ( sizeof( T ) * static_cast<std::size_t>( size ) );
			return mclo::ceil_divide( total_bytes, sizeof( aligned_buffer ) );
		}

		[[nodiscard]] static header_type* allocate_and_default_construct( Allocator& alloc, const Size size )
		{
			allocation_guard guard( alloc, size );
			T* const elements = guard.elements();
			if constexpr ( detail::allocator_can_use_uninitialized_algorithms<Allocator, T> )
			{
				std::uninitialized_value_construct_n( elements, size );
			}
			else
			{
				for ( Size index = 0; index < size; ++index )
				{
					alloc_traits::construct( alloc, elements + index );
					++guard.m_constructed;
				}
			}
			return guard.release();
		}

		[[nodiscard]] static header_type* allocate_and_fill( Allocator& alloc, const Size size, const T& value )
		{
			allocation_guard guard( alloc, size );
			T* const elements = guard.elements();
			if constexpr ( detail::allocator_can_use_uninitialized_algorithms<Allocator, T, const T&> )
			{
				std::uninitialized_fill_n( elements, size, value );
			}
			else
			{
				for ( Size index = 0; index < size; ++index )
				{
					alloc_traits::construct( alloc, elements + index, value );
					++guard.m_constructed;
				}
			}
			return guard.release();
		}

		template <typename It>
		[[nodiscard]] static header_type* allocate_and_copy( Allocator& alloc, const Size size, It first )
		{
			allocation_guard guard( alloc, size );
			T* const elements = guard.elements();
			if constexpr ( detail::allocator_can_use_uninitialized_algorithms<Allocator, T, decltype( *first )> )
			{
				std::uninitialized_copy_n( first, size, elements );
			}
			else
			{
				for ( Size index = 0; index < size; ++index, ++first )
				{
					alloc_traits::construct( alloc, elements + index, *first );
					++guard.m_constructed;
				}
			}
			return guard.release();
		}

		[[nodiscard]] static header_type* allocate_and_move( Allocator& alloc, const Size size, T* const source )
		{
			allocation_guard guard( alloc, size );
			T* const elements = guard.elements();
			if constexpr ( detail::allocator_can_use_uninitialized_algorithms<Allocator, T, T&&> )
			{
				std::uninitialized_move_n( source, size, elements );
			}
			else
			{
				for ( Size index = 0; index < size; ++index )
				{
					alloc_traits::construct( alloc, elements + index, std::move( source[ index ] ) );
					++guard.m_constructed;
				}
			}
			return guard.release();
		}

		void delete_all() noexcept
		{
			if ( header_type* const header = std::exchange( m_header, nullptr ) )
			{
				if constexpr ( !detail::allocator_can_skip_destroy<Allocator, T> )
				{
					T* const elements = element_data_for( header );
					for ( Size index = header->m_size; index > 0; --index )
					{
						alloc_traits::destroy( m_allocator, elements + ( index - 1 ) );
					}
				}
				deallocate_header( m_allocator, header );
			}
		}

		static constexpr std::size_t data_offset = mclo::align_up( sizeof( header_type ), alignof( T ) );

		header_type* m_header = nullptr;
		MCLO_NO_UNIQUE_ADDRESS Allocator m_allocator;
	};

	namespace pmr
	{
		template <typename T, detail::flexible_array_size Size = std::size_t>
		using flexible_array = mclo::flexible_array<T, Size, std::pmr::polymorphic_allocator<T>>;
	}
}
