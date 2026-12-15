#pragma once

#include "mclo/container/detail/packed_int_base.hpp"

#include <initializer_list>
#include <memory>
#include <ranges>
#include <stdexcept>
#include <utility>
#include <vector>

namespace mclo
{
	namespace detail
	{
		template <typename Container, typename Value>
		struct packed_int_vector_allocator
		{
		};

		template <typename Container, typename Value>
			requires requires { typename Container::allocator_type; }
		struct packed_int_vector_allocator<Container, Value>
		{
			using allocator_type =
				typename std::allocator_traits<typename Container::allocator_type>::template rebind_alloc<Value>;
		};
	}

	/// @brief A bit-packed integer vector storing virtual integers of a fixed bit width within physical storage
	/// @details Stores M virtual objects of bit width BitWidth packed contiguously into P physical objects of type
	/// UnderlyingType. Each virtual integer occupies exactly BitWidth bits and may span across physical element
	/// boundaries. All access operations are O(1).
	/// @tparam BitWidth Number of bits per virtual integer, must be in range [1, bits per UnderlyingType]
	/// @tparam UnderlyingType Unqualified standard unsigned integer type used for physical storage
	/// @tparam UnderlyingContainer Vector-like container of UnderlyingType used for storage
	template <
		std::size_t BitWidth,
		detail::packed_int_word UnderlyingType = std::size_t,
		std::ranges::contiguous_range UnderlyingContainer = std::vector<UnderlyingType>>
	class packed_int_vector : public detail::packed_int_vector_allocator<UnderlyingContainer, uint_least_t<BitWidth>>,
							  public detail::packed_int_base<
								  BitWidth,
								  UnderlyingType,
								  typename UnderlyingContainer::size_type,
								  packed_int_vector<BitWidth, UnderlyingType, UnderlyingContainer>>
	{
		using base = detail::packed_int_base<
			BitWidth,
			UnderlyingType,
			typename UnderlyingContainer::size_type,
			packed_int_vector<BitWidth, UnderlyingType, UnderlyingContainer>>;
		friend base;
		using allocator_base = detail::packed_int_vector_allocator<UnderlyingContainer, typename base::value_type>;

		static_assert(
			std::is_same_v<UnderlyingType, typename UnderlyingContainer::value_type>,
			"UnderlyingType must match the container's value_type"
		);

	public:
		using typename base::size_type;
		using typename base::underlying_type;
		using typename base::value_type;
		using underlying_container = UnderlyingContainer;

		using base::bit_width;
		using base::max_value;

		/// @brief Default construct an empty packed_int_vector
		constexpr packed_int_vector() noexcept( std::is_nothrow_default_constructible_v<UnderlyingContainer> ) =
			default;

		/// @brief Construct an empty vector using the given allocator.
		template <typename C = allocator_base>
		constexpr explicit packed_int_vector( const typename C::allocator_type& alloc ) noexcept(
			noexcept( UnderlyingContainer( typename UnderlyingContainer::allocator_type( alloc ) ) )
		)
			: m_container( typename UnderlyingContainer::allocator_type( alloc ) )
		{
		}

		/// @brief Construct a packed_int_vector with the given number of zero-initialized virtual elements
		/// @param size Number of virtual integers to store
		constexpr explicit packed_int_vector( const size_type size )
		{
			resize( size );
		}

		/// @brief Construct a zero-initialized vector using the given allocator.
		template <typename C = allocator_base>
		constexpr explicit packed_int_vector( const size_type size, const typename C::allocator_type& alloc )
			: packed_int_vector( alloc )
		{
			resize( size );
		}

		/// @brief Construct a packed_int_vector with the given number of virtual elements filled with a value
		/// @param size Number of virtual integers to store
		/// @param value Value to fill each virtual integer with
		constexpr packed_int_vector( const size_type size, const value_type value )
			: packed_int_vector( size )
		{
			this->fill( value );
		}

		/// @brief Construct a filled vector using the given allocator.
		template <typename C = allocator_base>
		constexpr packed_int_vector(
			const size_type size, const value_type value, const typename C::allocator_type& alloc
		)
			: packed_int_vector( size, alloc )
		{
			this->fill( value );
		}

		/// @brief Construct a packed_int_vector from an initializer list of values
		/// @param init List of values to store
		constexpr packed_int_vector( const std::initializer_list<value_type> init )
		{
			*this = init;
		}

		/// @brief Construct a vector from a list using the given allocator.
		template <typename C = allocator_base>
		constexpr packed_int_vector(
			const std::initializer_list<value_type> init, const typename C::allocator_type& alloc
		)
			: packed_int_vector( alloc )
		{
			*this = init;
		}

		/// @brief Copy the vector using the underlying container's allocator selection.
		constexpr packed_int_vector( const packed_int_vector& ) = default;

		/// @brief Copy the vector using the given allocator.
		template <typename C = allocator_base>
		constexpr packed_int_vector( const packed_int_vector& other, const typename C::allocator_type& alloc )
			: m_container( other.m_container, typename UnderlyingContainer::allocator_type( alloc ) )
			, m_size( other.m_size )
		{
		}

		/// @brief Move the vector, leaving the source empty.
		constexpr packed_int_vector(
			packed_int_vector&& other
		) noexcept( std::is_nothrow_move_constructible_v<UnderlyingContainer> )
			requires std::is_move_constructible_v<UnderlyingContainer>
			: m_container( std::move( other.m_container ) )
			, m_size( std::exchange( other.m_size, 0 ) )
		{
		}

		/// @brief Move the vector using the given allocator, leaving the source empty.
		template <typename C = allocator_base>
		constexpr packed_int_vector( packed_int_vector&& other, const typename C::allocator_type& alloc ) noexcept(
			noexcept( UnderlyingContainer(
				std::move( other.m_container ), typename UnderlyingContainer::allocator_type( alloc )
			) )
		)
			: m_container( std::move( other.m_container ), typename UnderlyingContainer::allocator_type( alloc ) )
			, m_size( std::exchange( other.m_size, 0 ) )
		{
		}

		/// @brief Copy the vector, leaving the destination empty if storage assignment throws.
		constexpr packed_int_vector& operator=(
			const packed_int_vector& other
		) noexcept( std::is_nothrow_copy_assignable_v<UnderlyingContainer> )
			requires std::is_copy_assignable_v<UnderlyingContainer>
		{
			if ( this != &other )
			{
				m_size = 0;
				m_container = other.m_container;
				m_size = other.m_size;
			}
			return *this;
		}

		/// @brief Move the vector, leaving the destination empty if storage assignment throws.
		constexpr packed_int_vector& operator=(
			packed_int_vector&& other
		) noexcept( std::is_nothrow_move_assignable_v<UnderlyingContainer> )
			requires std::is_move_assignable_v<UnderlyingContainer>
		{
			if ( this != &other )
			{
				m_size = 0;
				m_container = std::move( other.m_container );
				m_size = std::exchange( other.m_size, 0 );
			}
			return *this;
		}

		/// @brief Replace the values without changing the allocator.
		constexpr packed_int_vector& operator=( const std::initializer_list<value_type> init )
		{
			if ( init.size() > max_size() ) [[unlikely]]
			{
				throw std::length_error( "packed_int_vector size exceeds max_size" );
			}
			resize( static_cast<size_type>( init.size() ) );
			size_type i = 0;
			for ( const auto value : init )
			{
				this->set( i++, value );
			}
			return *this;
		}

		/// @brief Get the allocator rebound to the logical value type.
		[[nodiscard]] constexpr auto get_allocator() const noexcept
			requires requires { typename allocator_base::allocator_type; }
		{
			return typename allocator_base::allocator_type( m_container.get_allocator() );
		}

		/// @brief Append a virtual integer to the end
		/// @param value Value to append, only the lowest BitWidth bits are used
		constexpr void push_back( const value_type value )
		{
			if ( m_size >= max_size() ) [[unlikely]]
			{
				throw std::length_error( "packed_int_vector size exceeds max_size" );
			}

			const size_type current_size = m_container.size();
			const size_type needed = base::required_physical_size( m_size + 1 );
			if ( needed > current_size )
			{
				// Use push_back for amortized O(1) growth via the underlying container's
				// capacity strategy, rather than resize(needed) which allocates exactly.
				// When padding is required and the container is empty, the first allocation
				// needs multiple elements (data + padding), so we fall back to resize.
				if constexpr ( base::padding > 0 )
				{
					if ( current_size == 0 )
					{
						m_container.resize( needed, underlying_type{ 0 } );
					}
					else
					{
						m_container.push_back( underlying_type{ 0 } );
					}
				}
				else
				{
					m_container.push_back( underlying_type{ 0 } );
				}
			}

			++m_size;
			this->set( m_size - 1, value );
		}

		/// @brief Remove the last virtual integer
		constexpr void pop_back() noexcept
		{
			MCLO_DEBUG_ASSERT( !this->empty(), "Container is empty" );
			--m_size;
		}

		/// @brief Get the number of virtual integers that can be held without reallocation
		[[nodiscard]] constexpr size_type capacity() const noexcept
		{
			const auto physical_capacity = m_container.capacity();
			if ( physical_capacity <= base::padding )
			{
				return 0;
			}
			const size_type available = static_cast<size_type>( physical_capacity - base::padding );
			constexpr size_type bits_per_underlying = sizeof( underlying_type ) * CHAR_BIT;
			if ( available > std::numeric_limits<size_type>::max() / bits_per_underlying )
			{
				return max_size();
			}
			return static_cast<size_type>( ( available * bits_per_underlying ) / bit_width );
		}

		/// @brief Get the maximum number of virtual integers this container could hold
		[[nodiscard]] constexpr size_type max_size() const noexcept
		{
			constexpr size_type max_virtual_size = std::numeric_limits<size_type>::max() / bit_width;
			const size_type container_max = m_container.max_size();
			if ( container_max <= base::padding )
			{
				return 0;
			}
			const size_type available_physical = static_cast<size_type>( container_max - base::padding );
			constexpr size_type bits_per_underlying = sizeof( underlying_type ) * CHAR_BIT;
			if ( available_physical > std::numeric_limits<size_type>::max() / bits_per_underlying )
			{
				return max_virtual_size;
			}
			const size_type container_limit =
				static_cast<size_type>( ( available_physical * bits_per_underlying ) / bit_width );
			return max_virtual_size < container_limit ? max_virtual_size : container_limit;
		}

		/// @brief Reserve storage for at least the given number of virtual integers
		/// @param new_cap Minimum virtual capacity to reserve
		constexpr void reserve( const size_type new_cap )
		{
			if ( new_cap > max_size() ) [[unlikely]]
			{
				throw std::length_error( "packed_int_vector capacity exceeds max_size" );
			}
			m_container.reserve( base::required_physical_size( new_cap ) );
		}

		/// @brief Resize the container to hold the given number of virtual integers
		/// @details New elements are zero-initialized. Existing elements are preserved.
		/// @param new_size New number of virtual integers
		constexpr void resize( const size_type new_size )
		{
			if ( new_size > max_size() ) [[unlikely]]
			{
				throw std::length_error( "packed_int_vector size exceeds max_size" );
			}
			const size_type old_size = m_size;
			if ( new_size > old_size )
			{
				const size_type old_physical = m_container.size();
				const size_type needed_physical = base::required_physical_size( new_size );
				if ( needed_physical > old_physical )
				{
					m_container.resize( needed_physical, underlying_type{ 0 } );
				}
				m_size = new_size;

				// Zero any newly exposed slots that may still contain stale bits from a prior shrink/clear/pop_back.
				// Use ceil_divide so an element straddling the boundary of old_physical is also cleared.
				if ( old_physical > 0 )
				{
					constexpr size_type bits_per_underlying = sizeof( underlying_type ) * CHAR_BIT;
					const size_type dirty_limit =
						old_physical > ( std::numeric_limits<size_type>::max() / bits_per_underlying )
						? new_size
						: std::min(
							  new_size,
							  mclo::ceil_divide<size_type>(
								  static_cast<size_type>( old_physical * bits_per_underlying ),
								  static_cast<size_type>( bit_width )
							  )
						  );
					for ( size_type i = old_size; i < dirty_limit; ++i )
					{
						this->set( i, value_type{ 0 } );
					}
				}
			}
			else
			{
				m_size = new_size;
			}
		}

		/// @brief Resize the container filling new elements with the given value
		/// @param new_size New number of virtual integers
		/// @param value Value to fill new elements with
		constexpr void resize( const size_type new_size, const value_type value )
		{
			if ( new_size > max_size() ) [[unlikely]]
			{
				throw std::length_error( "packed_int_vector size exceeds max_size" );
			}
			const size_type old_size = m_size;
			if ( new_size > old_size )
			{
				const size_type needed_physical = base::required_physical_size( new_size );
				if ( needed_physical > m_container.size() )
				{
					m_container.resize( needed_physical, underlying_type{ 0 } );
				}
				m_size = new_size;
				for ( size_type i = old_size; i < m_size; ++i )
				{
					this->set( i, value );
				}
			}
			else
			{
				m_size = new_size;
			}
		}

		/// @brief Reduce physical capacity to fit the current size
		constexpr void shrink_to_fit()
		{
			m_container.resize( base::required_physical_size( m_size ) );
			m_container.shrink_to_fit();
		}

		/// @brief Remove all virtual integers without changing capacity
		constexpr void clear() noexcept
		{
			m_size = 0;
		}

		/// @brief Exchange contents with another vector.
		/// @pre If allocators do not propagate on swap, they must compare equal.
		constexpr void swap( packed_int_vector& other ) noexcept( std::is_nothrow_swappable_v<UnderlyingContainer> )
		{
			if ( this == &other )
			{
				return;
			}

			if constexpr ( requires { typename UnderlyingContainer::allocator_type; } )
			{
				using traits = std::allocator_traits<typename UnderlyingContainer::allocator_type>;
				if constexpr ( !traits::propagate_on_container_swap::value && !traits::is_always_equal::value )
				{
					MCLO_DEBUG_ASSERT(
						m_container.get_allocator() == other.m_container.get_allocator(),
						"containers incompatible for swap"
					);
				}
			}
			using std::swap;
			swap( m_container, other.m_container );
			swap( m_size, other.m_size );
		}

		friend constexpr void swap( packed_int_vector& lhs, packed_int_vector& rhs ) noexcept(
			noexcept( lhs.swap( rhs ) )
		)
		{
			lhs.swap( rhs );
		}

	private:
		// CRTP derived interface
		constexpr underlying_type* derived_data() noexcept
		{
			return m_container.data();
		}
		constexpr const underlying_type* derived_data() const noexcept
		{
			return m_container.data();
		}
		constexpr size_type derived_size() const noexcept
		{
			return m_size;
		}
		constexpr size_type derived_physical_size() const noexcept
		{
			return m_container.size();
		}

		underlying_container m_container;
		size_type m_size = 0;
	};
}
