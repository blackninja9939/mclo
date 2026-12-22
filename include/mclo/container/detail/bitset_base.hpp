#pragma once

#include "mclo/concepts/any_of_type.hpp"
#include "mclo/container/span.hpp"
#include "mclo/debug/assert.hpp"
#include "mclo/numeric/math.hpp"
#include "mclo/numeric/standard_integer_type.hpp"

#include <algorithm>
#include <bit>
#include <climits>
#include <concepts>
#include <cstring>
#include <functional>
#include <iterator>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>

namespace mclo::detail
{
	template <typename T>
	concept bitset_word = standard_unsigned_integral<T> && std::same_as<T, std::remove_cv_t<T>>;

	template <typename T>
	concept bitset_char_type = mclo::any_of_type<
		std::remove_cv_t<T>,
		char,
		wchar_t,
#ifdef __cpp_char8_t
		char8_t,
#endif
		char16_t,
		char32_t>;

	template <typename T>
	concept bitset_convertible_range = std::ranges::input_range<T> && !bitset_char_type<std::ranges::range_value_t<T>>
		&& std::convertible_to<std::ranges::range_reference_t<T>, bool>;

	template <typename UnderlyingType>
	[[nodiscard]] constexpr std::size_t num_values_for_bits( const std::size_t num_bits ) noexcept
	{
		return ceil_divide( num_bits, CHAR_BIT * sizeof( UnderlyingType ) );
	}

	/// @brief Optimized implementation of std::bitset with improved API and performance
	/// @details
	/// - Access to container of underlying integer type
	/// - Usable at compile time if container is
	/// - Exception safe querying and modification of the set, only container growth can throw if the container can be
	/// resized
	/// - Supports fast iteration via for_each_set
	/// - Supports fast iteration via find_first_set/unset including starting offset
	/// - test_set in one function
	/// @warnings The follow std::bitset functionality is divergent
	/// - No mutable operator[], in std::bitset it returns a proxy reference which indirectly calls set, less efficient
	/// and less safe
	/// compared to explicitly using set/reset
	/// - All of the string constructor overloads, I've just done a simple one for string_view since it can convert
	/// all and you can use its substr function for offsets
	/// @brief Core bitset API implemented ontop of a Derived type implementing the derived API
	/// @tparam Derived Derived type implementing the bitset, must implement:
	/// constexpr size_type derived_size() const noexept;
	/// constexpr underlying_type derived_get_last_mask() const noexept;
	/// constexpr void derived_trim() noexept;
	/// @tparam UnderlyingContainer The underlying container storing the bits
	template <typename Derived, std::ranges::contiguous_range UnderlyingContainer>
	class bitset_base
	{
	public:
		using underlying_container = UnderlyingContainer;
		using underlying_type = typename underlying_container::value_type;
		using size_type = typename underlying_container::size_type;
		static constexpr size_type npos = std::numeric_limits<size_type>::max();

	private:
		static constexpr bool nothrow_copy_and_move =
			std::is_nothrow_copy_constructible_v<Derived> && std::is_nothrow_move_constructible_v<Derived>;

		constexpr Derived& as_derived() noexcept
		{
			return static_cast<Derived&>( *this );
		}
		constexpr const Derived& as_derived() const noexcept
		{
			return static_cast<const Derived&>( *this );
		}

		[[nodiscard]] constexpr underlying_type get_last_mask() const noexcept
		{
			return as_derived().derived_get_last_mask();
		}

	protected:
		static constexpr std::size_t bits_per_value = CHAR_BIT * sizeof( underlying_type );

		static constexpr underlying_type zero = underlying_type{ 0 };
		static constexpr underlying_type one = underlying_type{ 1 };

		template <typename CharT, typename Traits>
		constexpr void init_from_string(
			std::basic_string_view<CharT, Traits> str, const CharT unset_char, const CharT set_char
		)
		{
			if ( const size_type max_size = this->size(); str.size() > max_size )
			{
				for ( std::size_t index = max_size; index < str.size(); ++index )
				{
					const CharT c = str[ index ];
					if ( !Traits::eq( c, unset_char ) && !Traits::eq( c, set_char ) )
					{
						throw std::invalid_argument( "invalid bitset char" );
					}
				}
				str = str.substr( 0, max_size );
			}

			size_type page = 0;
			size_type index_in_underlying = 0;
			underlying_type current = zero;

			for ( auto first = str.crbegin(), last = str.crend(); first != last; ++first )
			{
				const CharT c = *first;
				const bool is_set = !Traits::eq( c, unset_char );

				if ( is_set && !Traits::eq( c, set_char ) )
				{
					throw std::invalid_argument( "invalid bitset char" );
				}

				current |= static_cast<underlying_type>( is_set ) << index_in_underlying;

				if ( ++index_in_underlying == bits_per_value )
				{
					m_container[ page++ ] = current;
					current = zero;
					index_in_underlying = 0;
				}
			}

			if ( index_in_underlying != 0 )
			{
				m_container[ page ] = current;
			}
		}

		template <bitset_convertible_range Range>
		constexpr void init_from_range( Range&& range )
		{
			size_type remaining = this->size();
			if ( remaining == 0 )
			{
				return;
			}

			size_type page = 0;
			size_type index_in_underlying = 0;
			underlying_type current = zero;

			auto first = std::ranges::begin( range );
			const auto last = std::ranges::end( range );

			for ( ; first != last; ++first )
			{
				current |= static_cast<underlying_type>( static_cast<bool>( *first ) ) << index_in_underlying;

				if ( ++index_in_underlying == bits_per_value )
				{
					m_container[ page++ ] = current;
					current = zero;
					index_in_underlying = 0;
				}

				if ( --remaining == 0 )
				{
					break;
				}
			}

			if ( index_in_underlying != 0 )
			{
				m_container[ page ] = current;
			}
		}

	public:
		/// @brief Construct the bitset with no set bits
		constexpr bitset_base() noexcept( std::is_nothrow_default_constructible_v<underlying_container> ) = default;

		/// @brief Gets the total number of bits in the bitset
		/// @return Number of bits
		[[nodiscard]] constexpr size_type size() const noexcept
		{
			return as_derived().derived_size();
		}

		/// @brief Test if the bit at pos is set
		/// @warning Do not use in a loop, prefer for_each_set or find_first_set/unset, they are much faster
		/// @param pos Position to check, must be < size()
		/// @return If the bit is set
		[[nodiscard]] constexpr bool test( const size_type pos ) const noexcept
		{
			const size_type bit_count = size();
			MCLO_ASSUME( pos < bit_count, "Pos out of range of bitset" );
			const size_type page = pos / bits_per_value;
			const underlying_type bit_value = one << ( pos % bits_per_value );
			return ( m_container[ page ] & bit_value ) != 0;
		}

		/// @brief Test if the bit at pos is set, then set it to value
		/// @warning Do not use in a loop to test, prefer for_each_set or find_first_set/unset, they are much faster
		/// @param pos Position to check, must be < size()
		/// @param value Value to set the bit
		/// @return If the bit was set
		[[nodiscard]] constexpr bool test_set( const size_type pos, const bool value = true ) noexcept
		{
			const size_type bit_count = size();
			MCLO_ASSUME( pos < bit_count, "Pos out of range of bitset" );
			const size_type page = pos / bits_per_value;
			const underlying_type bit_value = one << ( pos % bits_per_value );
			underlying_type& data = m_container[ page ];

			const bool old_value = data & bit_value;

			if ( value )
			{
				data |= bit_value;
			}
			else
			{
				data &= ~bit_value;
			}

			return old_value;
		}

		/// @brief Check if all bits are set
		/// @return If all are set
		[[nodiscard]] constexpr bool all() const noexcept
		{
			const underlying_type last_mask = get_last_mask();
			const size_type end = m_container.size() - static_cast<size_type>( last_mask != 0 );
			for ( size_type index = 0; index < end; ++index )
			{
				if ( m_container[ index ] != static_cast<underlying_type>( ~zero ) )
				{
					return false;
				}
			}
			if ( last_mask != 0 )
			{
				return m_container.back() == last_mask;
			}
			else
			{
				return true;
			}
		}

		/// @brief Check if any bits are set
		/// @return If any are set
		[[nodiscard]] constexpr bool any() const noexcept
		{
			for ( const underlying_type value : m_container )
			{
				if ( value != 0 )
				{
					return true;
				}
			}
			return false;
		}

		/// @brief Check if no bits are set
		/// @return If none are set
		[[nodiscard]] constexpr bool none() const noexcept
		{
			return !any();
		}

		/// @brief Count the number of set bits
		/// @return The number of set bits
		[[nodiscard]] constexpr size_type count() const noexcept
		{
			size_type total_set = 0;
			for ( const underlying_type value : m_container )
			{
				total_set = static_cast<size_type>( total_set + std::popcount( value ) );
			}
			return total_set;
		}

		/// @brief Set every bit
		/// @return Reference to the set
		constexpr Derived& set() noexcept
		{
			if ( !m_container.empty() )
			{
				if ( std::is_constant_evaluated() )
				{
					std::fill( m_container.begin(), m_container.end(), static_cast<underlying_type>( -1 ) );
				}
				else
				{
					std::memset( m_container.data(), -1, m_container.size() * sizeof( underlying_type ) );
				}
				trim();
			}
			return as_derived();
		}

		/// @brief Set the bit at pos
		/// @param pos Position to set, must be < size()
		/// @return Reference to the set
		constexpr Derived& set( const size_type pos ) noexcept
		{
			return set_internal<true>( pos );
		}

		/// @brief Set the bit at pos to value
		/// @param pos Position to set, must be < size()
		/// @return Reference to the set
		constexpr Derived& set( const size_type pos, const bool value ) noexcept
		{
			return value ? set( pos ) : reset( pos );
		}

		/// @brief Clear every bit in the set
		/// @return Reference to the set
		constexpr Derived& reset() noexcept
		{
			if ( !m_container.empty() )
			{
				if ( std::is_constant_evaluated() )
				{
					std::fill( m_container.begin(), m_container.end(), static_cast<underlying_type>( 0 ) );
				}
				else
				{
					std::memset( m_container.data(), 0, m_container.size() * sizeof( underlying_type ) );
				}
			}
			return as_derived();
		}

		/// @brief Clear the bit at pos
		/// @param pos Position to clear, must be < size()
		/// @return Reference to the set
		constexpr Derived& reset( const size_type pos ) noexcept
		{
			return set_internal<false>( pos );
		}

		/// @brief Flip ever bit
		/// @return Reference to the set
		constexpr Derived& flip() noexcept
		{
			for ( underlying_type& value : m_container )
			{
				value = static_cast<underlying_type>( ~value );
			}
			trim();
			return as_derived();
		}

		/// @brief Flip the bit at pos
		/// @param pos Position to flip, must be < size()
		/// @return Reference to the set
		constexpr Derived& flip( const size_type pos ) noexcept
		{
			const size_type bit_count = size();
			MCLO_ASSUME( pos < bit_count, "Pos out of range of bitset" );
			const size_type page = pos / bits_per_value;
			const size_type index = pos % bits_per_value;
			m_container[ page ] ^= one << index;
			return as_derived();
		}

		/// @brief Find the first set bit starting from start_pos
		/// @param start_pos Position to start searching from
		/// @return Position of the first set bit, or npos if none set
		[[nodiscard]] constexpr size_type find_first_set( const size_type start_pos = 0 ) const noexcept
		{
			if ( start_pos >= size() )
			{
				return npos;
			}

			const size_type end = m_container.size();
			const size_type start_page = start_pos / bits_per_value;
			size_type start_index = start_pos % bits_per_value;

			for ( size_type page = start_page; page < end; ++page )
			{
				const int bit_index =
					std::countr_zero( static_cast<underlying_type>( m_container[ page ] >> start_index ) );
				if ( bit_index != bits_per_value )
				{
					return ( page * bits_per_value ) + start_index + bit_index;
				}
				start_index = 0; // Moved off of partial page, no need to adjust now
			}

			return npos;
		}

		/// @brief Find the first unset bit starting from start_pos
		/// @param start_pos Position to start searching from
		/// @return Position of the first unset bit, or npos if none unset
		[[nodiscard]] constexpr size_type find_first_unset( const size_type start_pos = 0 ) const noexcept
		{
			if ( start_pos >= size() )
			{
				return npos;
			}

			const underlying_type last_mask = get_last_mask();
			const size_type end = m_container.size() - static_cast<size_type>( last_mask != 0 );

			const size_type start_page = start_pos / bits_per_value;
			const size_type start_index = start_pos % bits_per_value;
			underlying_type mask = static_cast<underlying_type>( ( one << start_index ) - 1 );

			for ( size_type page = start_page; page < end; ++page )
			{
				const int bit_index = std::countr_one( static_cast<underlying_type>( m_container[ page ] | mask ) );
				if ( bit_index != bits_per_value )
				{
					return ( page * bits_per_value ) + bit_index;
				}
				mask = 0; // Moved off of partial page
			}

			if ( last_mask != 0 )
			{
				const int bit_index =
					std::countr_one( static_cast<underlying_type>( m_container.back() | mask | ~last_mask ) );
				if ( bit_index != bits_per_value )
				{
					return ( end * bits_per_value ) + bit_index;
				}
			}

			return npos;
		}

		/// @brief Iterate over every set bit and call func with the position
		/// @details Optimized for fast looping vs find_first_set or test loops
		/// @param func Callable that takes the size_type position
		/// @pre @p func must not resize the bitset or otherwise invalidate its storage during iteration.
		template <typename Func>
			requires std::invocable<Func&, size_type>
		constexpr void for_each_set( Func func ) const noexcept( std::is_nothrow_invocable_v<Func&, size_type> )
		{
			for ( size_type page = 0, end = m_container.size(); page < end; ++page )
			{
				underlying_type value = m_container[ page ];
				while ( value )
				{
					const int bit_index = std::countr_zero( value );
					std::invoke( func, static_cast<size_type>( ( page * bits_per_value ) + bit_index ) );
					value &= value - 1; // Clear rightmost set bit
				}
			}
		}

		/// @brief Get a const span over the underlying container
		/// @return Const span of the container
		[[nodiscard]] constexpr auto underlying() const noexcept
		{
			return mclo::span( m_container );
		}

		/// @brief Get a mutable span over the underlying container
		/// @return Mutable span of the container
		/// @warning Expert use only. The caller must keep unused high bits of the last word zero.
		/// Violating this invariant can cause out-of-bounds accesses, including in @c to_string().
		[[nodiscard]] constexpr auto underlying() noexcept
		{
			return mclo::span( m_container );
		}

		/// @brief Check that all set bits in other are the same as this
		/// @param other Bitset to check against
		/// @return If all bits are the same
		[[nodiscard]] constexpr bool operator==( const bitset_base& other ) const noexcept
		{
			const size_type size = m_container.size();
			if ( size != other.m_container.size() )
			{
				return false;
			}
			if ( size == 0 )
			{
				return true;
			}
			if ( std::is_constant_evaluated() )
			{
				for ( size_type page = 0; page < size; ++page )
				{
					if ( m_container[ page ] != other.m_container[ page ] )
					{
						return false;
					}
				}
				return true;
			}
			else
			{
				return std::memcmp( m_container.data(), other.m_container.data(), size * sizeof( underlying_type ) )
					== 0;
			}
		}

		/// @brief Bitwise &= of this set with other, performs &= on every bit
		/// @param other The set to & with
		/// @return This set
		constexpr Derived& operator&=( const Derived& other ) noexcept
		{
			const size_type common = std::min( m_container.size(), other.m_container.size() );
			for ( size_type page = 0; page < common; ++page )
			{
				m_container[ page ] &= other.m_container[ page ];
			}
			for ( size_type page = common; page < m_container.size(); ++page )
			{
				m_container[ page ] = zero;
			}
			return as_derived();
		}

		/// @brief Bitwise & of lhs with rhs, performs & on every bit
		/// @param lhs Left set to &
		/// @param rhs Right set to &
		/// @return New set with the & of every bit
		[[nodiscard]] friend constexpr Derived operator&( const Derived& lhs, const Derived& rhs ) noexcept(
			nothrow_copy_and_move
		)
		{
			Derived result = lhs;
			result &= rhs;
			return result;
		}

		/// @brief Bitwise |= of this set with other, performs |= on every bit
		/// @param other The set to | with
		/// @return This set
		constexpr Derived& operator|=( const Derived& other ) noexcept
		{
			for ( size_type page = 0, size = std::min( m_container.size(), other.m_container.size() ); page < size;
				  ++page )
			{
				m_container[ page ] |= other.m_container[ page ];
			}
			trim();
			return as_derived();
		}

		/// @brief Bitwise | of lhs with rhs, performs | on every bit
		/// @param lhs Left set to |
		/// @param rhs Right set to |
		/// @return New set with the | of every bit
		[[nodiscard]] friend constexpr Derived operator|( const Derived& lhs, const Derived& rhs ) noexcept(
			nothrow_copy_and_move
		)
		{
			Derived result = lhs;
			result |= rhs;
			return result;
		}

		/// @brief Bitwise ^= of this set with other, performs ^= on every bit
		/// @param other The set to ^ with
		/// @return This set
		constexpr Derived& operator^=( const Derived& other ) noexcept
		{
			for ( size_type page = 0, size = std::min( m_container.size(), other.m_container.size() ); page < size;
				  ++page )
			{
				m_container[ page ] ^= other.m_container[ page ];
			}
			trim();
			return as_derived();
		}

		/// @brief Bitwise ^ of lhs with rhs, performs & on every bit
		/// @param lhs Left set to ^
		/// @param rhs Right set to ^
		/// @return New set with the ^ of every bit
		[[nodiscard]] friend constexpr Derived operator^( const Derived& lhs, const Derived& rhs ) noexcept(
			nothrow_copy_and_move
		)
		{
			Derived result = lhs;
			result ^= rhs;
			return result;
		}

		/// @brief Flip every set bit and return the new set
		/// @return new set with the ~ of every bit
		[[nodiscard]] constexpr Derived operator~() const noexcept( nothrow_copy_and_move )
		{
			Derived result = as_derived();
			result.flip();
			return result;
		}

		/// @brief Left shift this set by pos bits
		/// @param pos Amount to shift by
		/// @return This set
		constexpr Derived& operator<<=( size_type pos ) noexcept
		{
			if ( m_container.empty() )
			{
				return as_derived();
			}
			if ( pos >= size() )
			{
				return reset();
			}

			const auto last_index = static_cast<std::ptrdiff_t>( m_container.size() - 1 );
			const size_type value_shift = pos / bits_per_value;

			// Shift whole values
			if ( value_shift != 0 )
			{
				for ( std::ptrdiff_t index = last_index; 0 <= index; --index )
				{
					const size_type type_index = static_cast<size_type>( index );
					m_container[ type_index ] = static_cast<std::ptrdiff_t>( value_shift ) <= index
						? m_container[ type_index - value_shift ]
						: zero;
				}
			}

			// Shift by bits
			if ( ( pos %= bits_per_value ) != 0 )
			{
				for ( std::ptrdiff_t index = last_index; 0 < index; --index )
				{
					const size_type type_index = static_cast<size_type>( index );
					m_container[ type_index ] = static_cast<underlying_type>(
						( m_container[ type_index ] << pos )
						| ( m_container[ type_index - 1 ] >> ( bits_per_value - pos ) )
					);
				}

				m_container[ 0 ] = static_cast<underlying_type>( m_container[ 0 ] << pos );
			}

			trim();
			return as_derived();
		}

		/// @brief Right shift this set by pos bits
		/// @param pos Amount to shift by
		/// @return This set
		constexpr Derived& operator>>=( size_type pos ) noexcept
		{
			if ( m_container.empty() )
			{
				return as_derived();
			}
			if ( pos >= size() )
			{
				return reset();
			}

			const auto last_index = static_cast<std::ptrdiff_t>( m_container.size() - 1 );
			const size_type value_shift = pos / bits_per_value;

			// Shift whole values
			if ( value_shift != 0 )
			{
				for ( std::ptrdiff_t index = 0; index <= last_index; ++index )
				{
					const size_type type_index = static_cast<size_type>( index );
					m_container[ type_index ] = static_cast<std::ptrdiff_t>( value_shift ) <= last_index - index
						? m_container[ type_index + value_shift ]
						: zero;
				}
			}

			// Shift by bits
			if ( ( pos %= bits_per_value ) != 0 )
			{
				for ( std::ptrdiff_t index = 0; index < last_index; ++index )
				{
					const size_type type_index = static_cast<size_type>( index );
					m_container[ type_index ] = static_cast<underlying_type>(
						( m_container[ type_index ] >> pos )
						| ( m_container[ type_index + 1 ] << ( bits_per_value - pos ) )
					);
				}

				m_container[ static_cast<size_type>( last_index ) ] =
					static_cast<underlying_type>( m_container[ static_cast<size_type>( last_index ) ] >> pos );
			}

			return as_derived();
		}

		/// @brief Left shifted copy of the set by pos bits
		/// @param pos Amount to shift by
		/// @return The new shifted set
		[[nodiscard]] constexpr Derived operator<<( const size_type pos ) const noexcept( nothrow_copy_and_move )
		{
			Derived copy( as_derived() );
			copy <<= pos;
			return copy;
		}

		/// @brief Right shifted copy of the set by pos bits
		/// @param pos Amount to shift by
		/// @return The new shifted set
		[[nodiscard]] constexpr Derived operator>>( const size_type pos ) const noexcept( nothrow_copy_and_move )
		{
			Derived copy( as_derived() );
			copy >>= pos;
			return copy;
		}

		/// @brief Format the bitset into a std::basic_string
		/// @tparam CharT Character type to format string of, defaults to char
		/// @tparam Traits Character traits for the string, defaults to std::char_traits<CharT>
		/// @tparam Allocator Allocator for the string, defaults to std::allocator<CharT>
		/// @param unset_char Character for unset bits, defaults to CharT( '0' )
		/// @param set_char Character for set bits, defaults to CharT( '1' )
		/// @return std::basic_string<CharT, Traits, Allocator> of size(), with each character being unset_char or
		/// set_char for every position in the set
		template <
			typename CharT = char,
			typename Traits = std::char_traits<CharT>,
			typename Allocator = std::allocator<CharT>>
		[[nodiscard]] constexpr std::basic_string<CharT, Traits, Allocator> to_string(
			CharT unset_char = CharT( '0' ), CharT set_char = CharT( '1' )
		) const
		{
			const size_type length = size();
			std::basic_string<CharT, Traits, Allocator> result( length, unset_char );
			for_each_set( [ & ]( const size_type index ) { result[ length - 1 - index ] = set_char; } );
			return result;
		}

	private:
		template <bool value>
		[[nodiscard]] constexpr Derived& set_internal( const size_type pos ) noexcept
		{
			const size_type bit_count = size();
			MCLO_ASSUME( pos < bit_count, "Pos out of range of bitset" );
			const size_type page = pos / bits_per_value;
			const underlying_type bit_value = one << ( pos % bits_per_value );
			underlying_type& data = m_container[ page ];
			if constexpr ( value )
			{
				data |= bit_value;
			}
			else
			{
				data &= ~bit_value;
			}
			return as_derived();
		}

		constexpr void trim() noexcept
		{
			as_derived().derived_trim();
		}

	protected:
		// Construct from undelying container, no trimming is performed, derived class should expose
		// with its own trimming logic

		constexpr bitset_base(
			const underlying_container& container
		) noexcept( std::is_nothrow_copy_constructible_v<underlying_container> )
			: m_container( container )
		{
		}

		constexpr bitset_base(
			underlying_container&& container
		) noexcept( std::is_nothrow_move_constructible_v<underlying_container> )
			: m_container( std::move( container ) )
		{
		}

		underlying_container m_container{};
	};
}
