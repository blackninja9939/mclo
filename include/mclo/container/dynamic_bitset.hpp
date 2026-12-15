
#pragma once

#include "mclo/container/detail/bitset_base.hpp"
#include "mclo/utility/constexpr_hash.hpp"

#include <concepts>
#include <functional>
#include <ranges>
#include <utility>
#include <vector>

namespace mclo
{
	namespace detail
	{
		template <typename Container, typename Word>
		concept dynamic_bitset_storage =
			std::ranges::contiguous_range<Container> && std::ranges::contiguous_range<const Container>
			&& std::ranges::sized_range<const Container> && std::same_as<typename Container::value_type, Word>
			&& requires( Container& storage, const Container& view, typename Container::size_type size ) {
				   storage.resize( size );
				   { storage.clear() } noexcept;
				   { storage.data() } -> std::same_as<Word*>;
				   { view.data() } -> std::same_as<const Word*>;
				   { view.size() } -> std::same_as<typename Container::size_type>;
				   { view.empty() } -> std::convertible_to<bool>;
				   { storage.back() } -> std::same_as<Word&>;
				   { view.back() } -> std::same_as<const Word&>;
				   { storage[ size ] } -> std::same_as<Word&>;
				   { view[ size ] } -> std::same_as<const Word&>;
			   };
	}

	/// @brief Bitset with a dynamic size set at run time
	/// @tparam UnderlyingType Unqualified standard unsigned integer type used to store the bits.
	/// @tparam UnderlyingContainer Resizable, contiguous storage of @p UnderlyingType with vector-like element
	/// access and nonthrowing @c clear(). Default construction must produce empty storage.
	template <
		detail::bitset_word UnderlyingType = std::size_t,
		detail::dynamic_bitset_storage<UnderlyingType> UnderlyingContainer = std::vector<UnderlyingType>>
	class dynamic_bitset
		: public detail::bitset_base<dynamic_bitset<UnderlyingType, UnderlyingContainer>, UnderlyingContainer>
	{
		using base = detail::bitset_base<dynamic_bitset<UnderlyingType, UnderlyingContainer>, UnderlyingContainer>;
		friend base;

	public:
		using underlying_container = typename base::underlying_container;
		using underlying_type = typename base::underlying_type;
		using size_type = typename base::size_type;

		constexpr dynamic_bitset() noexcept( std::is_nothrow_default_constructible_v<underlying_container> ) = default;

		/// @brief Copy the bits and logical size of @p other.
		constexpr dynamic_bitset( const dynamic_bitset& other ) = default;

		/// @brief Move the bits from @p other, leaving it empty.
		constexpr dynamic_bitset(
			dynamic_bitset&& other
		) noexcept( std::is_nothrow_move_constructible_v<underlying_container> )
			requires std::is_move_constructible_v<underlying_container>
		try
			: base( std::move( other.m_container ) )
			, m_size( other.m_size )
		{
			other.clear_storage();
		}
		catch ( ... )
		{
			other.clear_storage();
			throw;
		}

		/// @brief Copy @p other, leaving the destination empty if storage assignment throws.
		constexpr dynamic_bitset& operator=(
			const dynamic_bitset& other
		) noexcept( std::is_nothrow_copy_assignable_v<underlying_container> )
			requires std::is_copy_assignable_v<underlying_container>
		{
			if ( this != &other )
			{
				assign_storage( other.m_container, other.m_size );
			}
			return *this;
		}

		/// @brief Move from @p other, leaving it empty unless assigning to itself.
		/// @details If storage assignment throws, both bitsets are left empty.
		constexpr dynamic_bitset& operator=(
			dynamic_bitset&& other
		) noexcept( std::is_nothrow_move_assignable_v<underlying_container> )
			requires std::is_move_assignable_v<underlying_container>
		{
			if ( this != &other )
			{
				struct [[nodiscard]] clear_on_exit
				{
					dynamic_bitset& source;

					constexpr ~clear_on_exit() noexcept
					{
						source.clear_storage();
					}
				} guard{ other };

				assign_storage( std::move( other.m_container ), other.m_size );
			}
			return *this;
		}

		/// @brief Construct the bitset from a copy underlying container
		/// @details The container will trim set bits outside of the maximum size
		/// @param size how many bits in the container are used, that is set or unset, must be <= container size *
		/// CHAR_BIT
		/// @param container to copy from
		constexpr dynamic_bitset( const size_type size, const underlying_container& container )
			: base( container )
			, m_size( size )
		{
			MCLO_DEBUG_ASSERT(
				m_size <= base::m_container.size() * base::bits_per_value,
				"Size greater than max bits per value in container"
			);
			base::m_container.resize( ceil_divide<size_type>( m_size, base::bits_per_value ) );
			derived_trim();
		}

		/// @brief Construct the bitset from a moved from underlying container
		/// @details The container will trim set bits outside of the maximum size
		/// @param size how many bits in the container are used, that is set or unset, must be <= container size *
		/// CHAR_BIT
		/// @param container to move from
		constexpr dynamic_bitset( const size_type size, underlying_container&& container )
			: base( std::move( container ) )
			, m_size( size )
		{
			MCLO_DEBUG_ASSERT(
				m_size <= base::m_container.size() * base::bits_per_value,
				"Size greater than max bits per value in container"
			);
			base::m_container.resize( ceil_divide<size_type>( m_size, base::bits_per_value ) );
			derived_trim();
		}

		/// @brief Construct the bitset with capacity for size bits
		/// @param size Number of bits to allocate space for
		constexpr explicit dynamic_bitset( const size_type size )
		{
			resize( size );
		}

		/// @brief Construct from a null-terminated character string of unset_char and set_char
		template <detail::bitset_char_type CharT>
		constexpr explicit dynamic_bitset(
			const CharT* str, const CharT unset_char = CharT( '0' ), const CharT set_char = CharT( '1' )
		)
			: dynamic_bitset( std::basic_string_view<CharT>( str ), unset_char, set_char )
		{
		}

		/// @brief Construct from a string like type of unset_char and set_char
		/// @throws std::length_error If the view length does not fit in @c size_type.
		template <typename StringLike, typename CharT = typename StringLike::value_type>
			requires std::
				convertible_to<const StringLike&, std::basic_string_view<CharT, typename StringLike::traits_type>>
			constexpr explicit dynamic_bitset(
				const StringLike& str, const CharT unset_char = CharT( '0' ), const CharT set_char = CharT( '1' )
			)
		{
			const std::basic_string_view<CharT, typename StringLike::traits_type> view( str );
			resize( checked_size( view.size() ) );
			base::init_from_string( view, unset_char, set_char );
		}

		/// @brief Construct from a range of convertible to bool values
		/// @tparam Range Type of range to construct from, must be a sized range
		/// @param range Range to construct from
		/// @throws std::length_error If the range size does not fit in @c size_type.
		template <detail::bitset_convertible_range Range>
			requires std::ranges::sized_range<Range>
		constexpr explicit dynamic_bitset( Range&& range )
			: dynamic_bitset( checked_size( std::ranges::size( range ) ) )
		{
			base::init_from_range( std::forward<Range>( range ) );
		}

		/// @brief Resize and allocate space for size bits, will grow or shrink size
		/// @details New bits are unset. Resizing to smaller does not free allocated memory.
		/// @param size Number of bits to allocate space for
		/// @return This set
		constexpr dynamic_bitset& resize( const size_type size )
		{
			const size_type num_values = ceil_divide<size_type>( size, base::bits_per_value );
			if constexpr ( requires { base::m_container.resize( num_values, base::zero ); } )
			{
				base::m_container.resize( num_values, base::zero );
			}
			else
			{
				const size_type old_size = base::m_container.size();
				base::m_container.resize( num_values );
				if ( num_values > old_size )
				{
					std::fill( base::m_container.begin() + old_size, base::m_container.end(), base::zero );
				}
			}
			m_size = size;
			derived_trim();
			return *this;
		}

		/// @brief Request that the underlying container release unused capacity, if supported.
		/// @return This set.
		constexpr dynamic_bitset& shrink_to_fit()
			requires requires( underlying_container& storage ) { storage.shrink_to_fit(); }
		{
			base::m_container.shrink_to_fit();
			return *this;
		}

		[[nodiscard]] constexpr bool operator==( const dynamic_bitset& other ) const noexcept = default;

	private:
		[[nodiscard]] static constexpr size_type checked_size( const auto size )
		{
			if ( size > base::npos )
			{
				throw std::length_error( "dynamic_bitset size exceeds size_type" );
			}
			return static_cast<size_type>( size );
		}

		constexpr void clear_storage() noexcept
		{
			base::m_container.clear();
			m_size = 0;
		}

		template <typename Container>
		constexpr void assign_storage( Container&& container, const size_type size )
		{
			try
			{
				base::m_container = std::forward<Container>( container );
			}
			catch ( ... )
			{
				clear_storage();
				throw;
			}
			m_size = size;
		}

		[[nodiscard]] constexpr size_type derived_size() const noexcept
		{
			return m_size;
		}

		[[nodiscard]] constexpr underlying_type derived_get_last_mask() const noexcept
		{
			return ( base::one << ( m_size % base::bits_per_value ) ) - 1;
		}

		constexpr void derived_trim() noexcept
		{
			const size_type last_bits_used = m_size % base::bits_per_value;
			if ( last_bits_used != 0 )
			{
				const underlying_type last_mask = ( base::one << last_bits_used ) - 1;
				base::m_container.back() &= last_mask;
			}
		}

		size_type m_size = 0;
	};
}

namespace std
{
	template <mclo::detail::bitset_word UnderlyingType, typename UnderlyingContainer>
	struct hash<mclo::dynamic_bitset<UnderlyingType, UnderlyingContainer>>
	{
		[[nodiscard]] std::size_t operator()(
			const mclo::dynamic_bitset<UnderlyingType, UnderlyingContainer>& value
		) const noexcept
		{
			const auto data = value.underlying();
			return mclo::constexpr_hash( data.data(), data.size(), value.size() );
		}
	};
}
