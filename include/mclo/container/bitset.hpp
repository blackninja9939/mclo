#pragma once

#include "mclo/container/detail/bitset_base.hpp"
#include "mclo/numeric/standard_integer_type.hpp"
#include "mclo/utility/constexpr_hash.hpp"

#include <array>
#include <functional>

namespace mclo
{
	namespace detail
	{
		template <std::size_t Bits, bitset_word UnderlyingType>
		using fixed_bitset_storage = std::array<UnderlyingType, num_values_for_bits<UnderlyingType>( Bits )>;
	}

	/// @brief Optimized implementation of std::bitset with improved API and performance
	/// @details
	/// - Picks smallest integer type for number of bits by default
	/// - Access to underlying std::array of underlying integer type
	/// @warnings The follow std::bitset functionality is divergent
	/// - Restricted Implicit constructor from integer, only usable if Bits fits into one underlying type, otherwise
	/// must use from std::array constructor
	/// - Restricted to_ulong/ullong, same as above, only usable if number of bits
	/// would fit, provides access to the underlying container instead
	/// @tparam Bits Number of bits in the set
	/// @tparam UnderlyingType Underlying integral type, defaults to smallest integer that represents Bits, if Bits is
	/// greater than maximum single value then stores an array of UnderlyingTpye
	template <std::size_t Bits, detail::bitset_word UnderlyingType = uint_least_t<Bits>>
	class bitset
		: public detail::bitset_base<bitset<Bits, UnderlyingType>, detail::fixed_bitset_storage<Bits, UnderlyingType>>
	{
		using base =
			detail::bitset_base<bitset<Bits, UnderlyingType>, detail::fixed_bitset_storage<Bits, UnderlyingType>>;
		friend base;

	public:
		using underlying_container = typename base::underlying_container;
		using underlying_type = typename base::underlying_type;
		using size_type = typename base::size_type;

		static constexpr std::size_t num_values = detail::num_values_for_bits<UnderlyingType>( Bits );

		constexpr bitset() noexcept = default;

		/// @brief Construct the bitset from a copy underlying container
		/// @details The container will trim set bits outside of the maximum size
		/// @param container to copy from
		constexpr bitset(
			const underlying_container& container
		) noexcept( std::is_nothrow_copy_constructible_v<underlying_container> )
			: base( container )
		{
			derived_trim();
		}

		/// @brief Construct the bitset from a moved from underlying container
		/// @details The container will trim set bits outside of the maximum size
		/// @param container to move from
		constexpr bitset(
			underlying_container&& container
		) noexcept( std::is_nothrow_move_constructible_v<underlying_container> )
			: base( std::move( container ) )
		{
			derived_trim();
		}

		/// @brief Construct from underlying_type, only enabled if Bits fits into one UnderlyingType
		constexpr bitset( const underlying_type value ) noexcept
			requires( num_values == 1 )
			: base( std::array{ value } )
		{
			derived_trim();
		}

		/// @brief Construct from a null-terminated character string of unset_char and set_char
		template <detail::bitset_char_type CharT>
		constexpr explicit bitset(
			const CharT* str, const CharT unset_char = CharT( '0' ), const CharT set_char = CharT( '1' )
		)
		{
			base::init_from_string( std::basic_string_view<CharT>( str ), unset_char, set_char );
		}

		/// @brief Construct from a string like type of unset_char and set_char
		template <typename StringLike, typename CharT = typename StringLike::value_type>
			requires std::
				convertible_to<const StringLike&, std::basic_string_view<CharT, typename StringLike::traits_type>>
			constexpr explicit bitset(
				const StringLike& str, const CharT unset_char = CharT( '0' ), const CharT set_char = CharT( '1' )
			)
		{
			using view = std::basic_string_view<CharT, typename StringLike::traits_type>;
			base::init_from_string( view( str ), unset_char, set_char );
		}

		/// @brief Construct from a range of convertible to bool values
		/// @tparam Range Type of range to construct from
		/// @param range Range to construct from
		template <detail::bitset_convertible_range Range>
			requires( !std::same_as<std::remove_cvref_t<Range>, underlying_container> )
		constexpr explicit bitset( Range&& range )
		{
			base::init_from_range( std::forward<Range>( range ) );
		}

		/// @brief Convert to the underlying type, only enabled if Bits fits into one unsigned long or smaller
		/// @return Bitset underlying value
		[[nodiscard]] constexpr underlying_type to_mask() const noexcept
			requires( num_values == 1 )
		{
			return base::underlying().front();
		}

		[[nodiscard]] constexpr bool operator==( const bitset& other ) const noexcept = default;

	private:
		static constexpr bool last_needs_mask = Bits % base::bits_per_value != 0;
		static constexpr UnderlyingType last_mask = ( base::one << ( Bits % base::bits_per_value ) ) - 1;

		[[nodiscard]] static constexpr size_type derived_size() noexcept
		{
			return Bits;
		}

		[[nodiscard]] static constexpr underlying_type derived_get_last_mask() noexcept
		{
			return last_mask;
		}

		constexpr void derived_trim() noexcept
		{
			if constexpr ( last_needs_mask )
			{
				base::m_container.back() &= last_mask;
			}
		}
	};
}

namespace std
{
	template <std::size_t Bits, mclo::detail::bitset_word UnderlyingType>
	struct hash<mclo::bitset<Bits, UnderlyingType>>
	{
		[[nodiscard]] std::size_t operator()( const mclo::bitset<Bits, UnderlyingType>& value ) const noexcept
		{
			const auto data = value.underlying();
			return mclo::constexpr_hash( data.data(), data.size() );
		}
	};
}
