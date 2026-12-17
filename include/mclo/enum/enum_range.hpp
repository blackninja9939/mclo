#pragma once

#include "mclo/debug/assert.hpp"
#include "mclo/enum/enum_size.hpp"
#include "mclo/utility/to_underlying.hpp"

#include <compare>
#include <cstddef>
#include <iterator>
#include <limits>
#include <ranges>
#include <type_traits>

namespace mclo
{
	/// @brief A random-access iterator yielding successive enumerators of @p TEnum.
	/// @details Traverses an enumeration by incrementing its underlying integer value, allowing enums to be used as a
	/// range. Dereferencing returns the enumerator by value. Used by @ref enum_range.
	/// @tparam TEnum The enumeration type to iterate over.
	template <typename TEnum>
	class enum_iterator
	{
		using underlying_type = std::underlying_type_t<TEnum>;
		using unsigned_type = std::make_unsigned_t<std::common_type_t<underlying_type, std::ptrdiff_t>>;

	public:
		static_assert( std::is_enum_v<TEnum>, "TEnum must be an enumeration type" );

		using iterator_category = std::input_iterator_tag;
		using iterator_concept = std::random_access_iterator_tag;
		using difference_type = std::ptrdiff_t;
		using value_type = TEnum;
		using reference = TEnum;

		/// @brief Constructs an iterator referring to the value-initialised enumerator.
		constexpr enum_iterator() noexcept = default;

		/// @brief Constructs an iterator referring to @p value.
		/// @param value The enumerator the iterator points at.
		constexpr explicit enum_iterator( const TEnum value ) noexcept
			: m_value( mclo::to_underlying( value ) )
		{
		}

		/// @brief Returns the current enumerator.
		[[nodiscard]] constexpr reference operator*() const noexcept
		{
			return static_cast<TEnum>( m_value );
		}

		/// @brief Returns the enumerator @p diff positions away from the current one.
		/// @param diff The signed offset to apply.
		[[nodiscard]] constexpr reference operator[]( const difference_type diff ) const noexcept
		{
			return *( *this + diff );
		}

		/// @brief Advances to the next enumerator.
		constexpr enum_iterator& operator++() noexcept
		{
			return *this += 1;
		}

		/// @brief Advances to the next enumerator, returning the previous position.
		constexpr enum_iterator operator++( int ) noexcept
		{
			enum_iterator copy( *this );
			++*this;
			return copy;
		}

		/// @brief Retreats to the previous enumerator.
		constexpr enum_iterator& operator--() noexcept
		{
			return *this -= 1;
		}

		/// @brief Retreats to the previous enumerator, returning the previous position.
		constexpr enum_iterator operator--( int ) noexcept
		{
			enum_iterator copy( *this );
			--*this;
			return copy;
		}

		/// @brief Advances the iterator by @p diff enumerators.
		constexpr enum_iterator& operator+=( const difference_type diff ) noexcept
		{
			MCLO_DEBUG_ASSERT( can_offset( diff, false ), "Addition would overflow" );
			m_value = static_cast<underlying_type>(
				static_cast<unsigned_type>( m_value ) + static_cast<unsigned_type>( diff )
			);
			return *this;
		}

		/// @brief Retreats the iterator by @p diff enumerators.
		constexpr enum_iterator& operator-=( const difference_type diff ) noexcept
		{
			MCLO_DEBUG_ASSERT( can_offset( diff, true ), "Subtraction would overflow" );
			m_value = static_cast<underlying_type>(
				static_cast<unsigned_type>( m_value ) - static_cast<unsigned_type>( diff )
			);
			return *this;
		}

		/// @brief Orders two iterators by the enumerator they refer to.
		[[nodiscard]] constexpr std::strong_ordering operator<=>( const enum_iterator& other ) const noexcept = default;

		/// @brief Returns an iterator advanced @p diff enumerators from @p it.
		[[nodiscard]] constexpr friend enum_iterator operator+(
			const enum_iterator& it, const difference_type diff
		) noexcept
		{
			auto temp = it;
			temp += diff;
			return temp;
		}
		/// @brief Returns an iterator advanced @p diff enumerators from @p it.
		[[nodiscard]] constexpr friend enum_iterator operator+(
			const difference_type diff, const enum_iterator& it
		) noexcept
		{
			return it + diff;
		}
		/// @brief Returns an iterator retreated @p diff enumerators from @p it.
		[[nodiscard]] constexpr friend enum_iterator operator-(
			const enum_iterator& it, const difference_type diff
		) noexcept
		{
			auto temp = it;
			temp -= diff;
			return temp;
		}
		/// @brief Returns the number of enumerators between @p lhs and @p rhs.
		/// @pre The distance must be representable by @c difference_type.
		[[nodiscard]] constexpr friend difference_type operator-(
			const enum_iterator& lhs, const enum_iterator& rhs
		) noexcept
		{
			return static_cast<difference_type>(
				static_cast<unsigned_type>( lhs.m_value ) - static_cast<unsigned_type>( rhs.m_value )
			);
		}

	private:
		[[nodiscard]] constexpr bool can_offset( const difference_type diff, const bool subtract ) const noexcept
		{
			using limits = std::numeric_limits<underlying_type>;
			const unsigned_type value = static_cast<unsigned_type>( m_value );
			const unsigned_type offset = static_cast<unsigned_type>( diff );
			const unsigned_type magnitude = diff < 0 ? unsigned_type{ 0 } - offset : offset;
			if ( ( diff < 0 ) != subtract )
			{
				return magnitude <= value - static_cast<unsigned_type>( limits::min() );
			}
			return magnitude <= static_cast<unsigned_type>( limits::max() ) - value;
		}

		underlying_type m_value{};
	};

	/// @brief Tag type selecting the exclusive-upper-bound constructor of @ref enum_range.
	struct exclusive_enum_range_t
	{
		explicit exclusive_enum_range_t() = default;
	};

	/// @brief Tag constant for constructing an @ref enum_range with an exclusive upper bound.
	inline constexpr exclusive_enum_range_t exclusive_enum_range;

	/// @brief A view over a contiguous span of enumerators of @p TEnum.
	/// @details Models @c std::ranges::view, yielding each enumerator in turn via @ref enum_iterator. By default it
	/// covers every enumerator of an enumeration that opts in through @ref enum_size.
	/// @tparam TEnum The enumeration type to range over; must be an enumeration.
	template <typename TEnum>
	class enum_range : public std::ranges::view_interface<enum_range<TEnum>>
	{
	public:
		static_assert( std::is_enum_v<TEnum>, "TEnum must be an enumeration type" );

		using value_type = TEnum;
		using iterator = enum_iterator<TEnum>;
		using const_iterator = iterator;
		using difference_type = std::ptrdiff_t;
		using size_type = std::size_t;

		/// @brief Constructs a range spanning every enumerator, from @c 0 up to (but excluding) @ref enum_size.
		/// @details Only available when @p TEnum opts in via @ref enum_size.
		constexpr enum_range() noexcept
			requires mclo::has_enum_size<TEnum>
			: enum_range( exclusive_enum_range, static_cast<TEnum>( 0 ), enum_size<TEnum> )
		{
		}

		/// @brief Constructs a range over the inclusive interval [@p first, @p last].
		/// @param first The first enumerator in the range.
		/// @param last The last enumerator in the range, included.
		/// @pre @p last must be strictly less than the maximum representable value of @p TEnum's underlying type.
		/// @warning This constructor is inclusive, so passing @ref enum_size as @p last includes the sentinel value;
		/// prefer the default or @ref exclusive_enum_range constructor in that case.
		constexpr enum_range( const TEnum first, const TEnum last ) noexcept
			: m_begin( first )
			, m_end( iterator( last ) + 1 )
		{
			MCLO_DEBUG_ASSERT( m_begin <= m_end, "Iterators must form a valid range" );
			if constexpr ( mclo::has_enum_size<TEnum> )
			{
				MCLO_DEBUG_ASSERT(
					mclo::to_underlying( last ) != mclo::to_underlying( enum_size<TEnum> ),
					"This constructor is inclusive to its arguments, so passing in EnumSize will include it in the "
					"range, this is likely an error, either use the default or exclusive_enum_range constructor"
				);
			}
		}

		/// @brief Constructs a range over the half-open interval [@p first, @p last).
		/// @param first The first enumerator in the range.
		/// @param last One past the last enumerator in the range.
		constexpr enum_range( exclusive_enum_range_t, const TEnum first, const TEnum last ) noexcept
			: m_begin( first )
			, m_end( last )
		{
			MCLO_DEBUG_ASSERT( m_begin <= m_end, "Iterators must form a valid range" );
		}

		/// @brief Returns an iterator to the first enumerator in the range.
		[[nodiscard]] constexpr iterator begin() const noexcept
		{
			return m_begin;
		}
		/// @brief Returns an iterator one past the last enumerator in the range.
		[[nodiscard]] constexpr iterator end() const noexcept
		{
			return m_end;
		}

	private:
		iterator m_begin;
		iterator m_end;
	};
}

namespace std::ranges
{
	template <typename TEnum>
	inline constexpr bool enable_borrowed_range<mclo::enum_range<TEnum>> = true;
}
