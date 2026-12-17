#pragma once

#include "mclo/container/arrow_proxy.hpp"
#include "mclo/container/span.hpp"
#include "mclo/debug/assert.hpp"
#include "mclo/enum/enum_size.hpp"
#include "mclo/utility/array.hpp"
#include "mclo/utility/to_underlying.hpp"

#include <array>
#include <compare>
#include <concepts>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <ranges>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace mclo
{
	namespace detail
	{
		template <typename Range>
		struct enum_map_input
		{
			static constexpr bool move_elements =
				!std::ranges::borrowed_range<Range> && !std::ranges::view<std::remove_cvref_t<Range>>;
			using iterator = std::conditional_t<
				move_elements,
				std::move_iterator<std::ranges::iterator_t<Range>>,
				std::ranges::iterator_t<Range>>;
			using sentinel = std::conditional_t<
				move_elements,
				std::move_sentinel<std::ranges::sentinel_t<Range>>,
				std::ranges::sentinel_t<Range>>;
			using reference = std::iter_reference_t<iterator>;

			static constexpr iterator begin( Range& range )
			{
				return iterator( std::ranges::begin( range ) );
			}

			static constexpr sentinel end( Range& range )
			{
				return sentinel( std::ranges::end( range ) );
			}
		};
	}

	/// @brief A random-access iterator over an @ref enum_map, yielding key/value pairs.
	/// @details Adapts an underlying value-container iterator, pairing each element with the enumerator whose index it
	/// occupies. Dereferencing produces a @c std::pair of the enumerator key and a reference to the value.
	/// @tparam TWrappedIterator The underlying contiguous-container iterator being adapted.
	/// @tparam TEnum The enumeration key type.
	template <typename TWrappedIterator, typename TEnum>
	class enum_map_iterator
	{
		template <typename, typename>
		friend class enum_map_iterator;

		using wrapped_traits = std::iterator_traits<TWrappedIterator>;

	public:
		using iterator_category = std::input_iterator_tag;
		using iterator_concept = std::random_access_iterator_tag;
		using difference_type = typename wrapped_traits::difference_type;
		using key_type = TEnum;
		using value_type = std::pair<const key_type, typename wrapped_traits::value_type>;
		using reference = std::pair<const key_type, typename wrapped_traits::reference>;
		using pointer = arrow_proxy<reference>;

		/// @brief Constructs a singular iterator.
		constexpr enum_map_iterator() noexcept = default;

		/// @brief Converting constructor allowing @c iterator to convert to @c const_iterator.
		template <typename OtherWrappedIterator>
			requires( !std::same_as<OtherWrappedIterator, TWrappedIterator>
					  && std::convertible_to<OtherWrappedIterator, TWrappedIterator> )
		constexpr enum_map_iterator( const enum_map_iterator<OtherWrappedIterator, TEnum>& other ) noexcept
			: m_it( other.m_it )
			, m_index( other.m_index )
		{
		}

		/// @brief Constructs an iterator wrapping @p it at logical position @p index.
		/// @param it The underlying value-container iterator.
		/// @param index The index, used to reconstruct the enumerator key.
		constexpr enum_map_iterator( TWrappedIterator it, const difference_type index ) noexcept
			: m_it( std::move( it ) )
			, m_index( index )
		{
		}

		/// @brief Returns the current key/value pair.
		[[nodiscard]] constexpr reference operator*() const noexcept
		{
			return reference{ static_cast<key_type>( m_index ), *m_it };
		}

		/// @brief Returns a proxy granting member access to the current key/value pair.
		[[nodiscard]] constexpr pointer operator->() const noexcept
		{
			return { operator*() };
		}

		/// @brief Returns the key/value pair @p diff positions away.
		[[nodiscard]] constexpr reference operator[]( const difference_type diff ) const noexcept
		{
			return reference{ static_cast<key_type>( m_index + diff ), m_it[ diff ] };
		}

		/// @brief Advances to the next entry.
		constexpr enum_map_iterator& operator++() noexcept
		{
			++m_it;
			++m_index;
			return *this;
		}

		/// @brief Advances to the next entry, returning the previous position.
		constexpr enum_map_iterator operator++( int ) noexcept
		{
			enum_map_iterator copy( *this );
			++*this;
			return copy;
		}

		/// @brief Retreats to the previous entry.
		constexpr enum_map_iterator& operator--() noexcept
		{
			--m_it;
			--m_index;
			return *this;
		}

		/// @brief Retreats to the previous entry, returning the previous position.
		constexpr enum_map_iterator operator--( int ) noexcept
		{
			enum_map_iterator copy( *this );
			--*this;
			return copy;
		}

		/// @brief Advances the iterator by @p diff entries.
		constexpr enum_map_iterator& operator+=( const difference_type diff ) noexcept
		{
			m_it += diff;
			m_index += diff;
			return *this;
		}

		/// @brief Retreats the iterator by @p diff entries.
		constexpr enum_map_iterator& operator-=( const difference_type diff ) noexcept
		{
			m_it -= diff;
			m_index -= diff;
			return *this;
		}

		/// @brief Returns an iterator advanced @p diff entries from @p it.
		[[nodiscard]] constexpr friend enum_map_iterator operator+(
			const enum_map_iterator& it, const difference_type diff
		) noexcept
		{
			auto temp = it;
			temp += diff;
			return temp;
		}
		/// @brief Returns an iterator advanced @p diff entries from @p it.
		[[nodiscard]] constexpr friend enum_map_iterator operator+(
			const difference_type diff, const enum_map_iterator& it
		) noexcept
		{
			return it + diff;
		}
		/// @brief Returns an iterator retreated @p diff entries from @p it.
		[[nodiscard]] constexpr friend enum_map_iterator operator-(
			const enum_map_iterator& it, const difference_type diff
		) noexcept
		{
			auto temp = it;
			temp -= diff;
			return temp;
		}

		[[nodiscard]] constexpr difference_type index() const noexcept
		{
			return m_index;
		}

	private:
		TWrappedIterator m_it{};
		difference_type m_index = 0;
	};

	/// @brief Orders two @ref enum_map_iterator instances by their position.
	template <typename LhsIt, typename RhsIt, typename TEnum>
	[[nodiscard]] constexpr std::strong_ordering operator<=>(
		const enum_map_iterator<LhsIt, TEnum>& lhs, const enum_map_iterator<RhsIt, TEnum>& rhs
	) noexcept
	{
		return lhs.index() <=> rhs.index();
	}

	/// @brief Compares two @ref enum_map_iterator instances for equality by position.
	template <typename LhsIt, typename RhsIt, typename TEnum>
	[[nodiscard]] constexpr bool operator==(
		const enum_map_iterator<LhsIt, TEnum>& lhs, const enum_map_iterator<RhsIt, TEnum>& rhs
	) noexcept
	{
		return lhs.index() == rhs.index();
	}

	/// @brief Returns the number of entries between @p lhs and @p rhs.
	template <typename LhsIt, typename RhsIt, typename TEnum>
	[[nodiscard]] constexpr auto operator-(
		const enum_map_iterator<LhsIt, TEnum>& lhs, const enum_map_iterator<RhsIt, TEnum>& rhs
	) noexcept
	{
		return lhs.index() - rhs.index();
	}

	/// @brief A fixed-size associative container mapping every enumerator of @p TEnum to a value.
	/// @details Backed by a @c std::array indexed directly by the enumerator's underlying value, giving O(1) access
	/// with no hashing or allocation. Every key in [0, @p SizeEnum) always has a value, so there is no insertion or
	/// erasure; it behaves like an array keyed by an enumeration.
	/// If a range element converts to both a key/value pair and a mapped value, it is treated as a pair.
	/// @tparam TEnum The enumeration key type; must be an enumeration.
	/// @tparam TValue The mapped value type.
	/// @tparam SizeEnum The number of keys, defaulting to @ref enum_size for @p TEnum.
	template <typename TEnum, typename TValue, TEnum SizeEnum = enum_size<TEnum>>
	class enum_map
	{
		static_assert( mclo::to_underlying( SizeEnum ) > 0, "SizeEnum should be a positive value" );
		static constexpr std::size_t max_size = static_cast<std::size_t>( SizeEnum );
		using container_type = std::array<TValue, max_size>;

	public:
		static_assert( std::is_enum_v<TEnum>, "TEnum must be an enumeration type" );

		using key_type = TEnum;
		using value_type = TValue;
		using size_type = typename container_type::size_type;
		using difference_type = typename container_type::difference_type;
		using reference = typename container_type::reference;
		using const_reference = typename container_type::const_reference;
		using pointer = typename container_type::pointer;
		using const_pointer = typename container_type::const_pointer;
		using iterator = enum_map_iterator<typename container_type::iterator, key_type>;
		using const_iterator = enum_map_iterator<typename container_type::const_iterator, key_type>;
		using reverse_iterator = std::reverse_iterator<iterator>;
		using const_reverse_iterator = std::reverse_iterator<const_iterator>;
		using pair_type = std::pair<key_type, value_type>;

	private:
		template <typename From>
		static constexpr bool accepts_pair = std::is_default_constructible_v<value_type>
			&& ( std::is_move_assignable_v<value_type> || std::is_copy_assignable_v<value_type> )
			&& std::convertible_to<From, pair_type>;

		template <typename From>
		static constexpr bool accepts_value = !accepts_pair<From> && std::is_default_constructible_v<value_type>
			&& std::convertible_to<From, value_type> && std::is_assignable_v<reference, From>;

	public:
		/// @brief Constructs a map with every value default-initialised.
		constexpr enum_map() = default;

		constexpr enum_map( const enum_map& other ) = default;
		constexpr enum_map( enum_map&& other ) = default;

		constexpr enum_map& operator=( const enum_map& other ) = default;
		constexpr enum_map& operator=( enum_map&& other ) = default;

		/// @brief Constructs a map with every value initialised to a copy of @p fill_value.
		/// @details A single mapped value is treated as a fill value even when it is itself a range.
		/// @param fill_value The value broadcast to every key.
		constexpr explicit enum_map(
			const_reference fill_value
		) noexcept( std::is_nothrow_copy_constructible_v<value_type> )
			requires( max_size != 1 )
			: m_container( mclo::broadcast_array<max_size, value_type>( fill_value ) )
		{
		}

		/// @brief Constructs a map from a range of key/value pairs, assigning each value to its key.
		/// @param first Iterator to the first pair.
		/// @param last Sentinel marking the end of the pairs.
		template <std::input_iterator It, std::sentinel_for<It> Sentinel>
			requires accepts_pair<std::iter_reference_t<It>>
		constexpr enum_map( It first, Sentinel last )
		{
			for ( ; first != last; ++first )
			{
				pair_type pair = *first;
				if constexpr ( std::is_move_assignable_v<value_type> )
				{
					operator[]( pair.first ) = std::move( pair.second );
				}
				else
				{
					operator[]( pair.first ) = std::as_const( pair.second );
				}
			}
		}

		/// @brief Constructs a map from an initializer list of key/value pairs.
		/// @param init_list The pairs to assign.
		constexpr enum_map( const std::initializer_list<pair_type> init_list )
			requires accepts_pair<const pair_type&>
			: enum_map( init_list.begin(), init_list.end() )
		{
		}

		/// @brief Constructs a map by copying values, in key order, from a range.
		/// @param first Iterator to the first value.
		/// @param last Sentinel marking the end of the values.
		/// @pre The range must contain no more than @ref size() values.
		template <std::input_iterator It, std::sentinel_for<It> Sentinel>
			requires accepts_value<std::iter_reference_t<It>>
		constexpr enum_map( It first, Sentinel last )
		{
			if constexpr ( std::sized_sentinel_for<Sentinel, It> )
			{
				MCLO_DEBUG_ASSERT(
					static_cast<size_type>( last - first ) <= max_size,
					"Iterator pair is over a range larger than this container's max size"
				);
			}
			size_type index = 0;
			for ( ; first != last; ++first, ++index )
			{
				MCLO_DEBUG_ASSERT( index < max_size, "Range size is larger than this container's max size" );
				m_container[ index ] = *first;
			}
		}

		/// @brief Constructs a map from a range of key/value pairs, assigning each value to its key.
		/// @details Lvalues, views and borrowed ranges preserve the iterator's reference category.
		/// Other rvalue ranges are consumed through move iterators.
		/// @param range The range of pairs.
		template <std::ranges::input_range Range>
			requires(
				!std::same_as<std::remove_cvref_t<Range>, enum_map>
				&& !std::same_as<std::remove_cvref_t<Range>, std::remove_cv_t<value_type>>
				&& accepts_pair<typename detail::enum_map_input<Range>::reference>
			)
		constexpr explicit enum_map( Range&& range )
			: enum_map( detail::enum_map_input<Range>::begin( range ), detail::enum_map_input<Range>::end( range ) )
		{
		}

		/// @brief Constructs a map from a range of values in key order.
		/// @details Lvalues, views and borrowed ranges preserve the iterator's reference category.
		/// Other rvalue ranges are consumed through move iterators.
		/// @param range The range of values.
		/// @pre The range must contain no more than @ref size() values.
		template <std::ranges::input_range Range>
			requires(
				!std::same_as<std::remove_cvref_t<Range>, enum_map>
				&& !std::same_as<std::remove_cvref_t<Range>, std::remove_cv_t<value_type>>
				&& accepts_value<typename detail::enum_map_input<Range>::reference>
			)
		constexpr explicit enum_map( Range&& range )
			: enum_map( detail::enum_map_input<Range>::begin( range ), detail::enum_map_input<Range>::end( range ) )
		{
		}

		/// @brief Constructs a map from exactly one value per key, in key order.
		/// @param args One argument for each key, used to construct the corresponding value.
		template <typename... Ts>
			requires(
				sizeof...( Ts ) == max_size
				&& ( max_size != 1 || ( !std::same_as<std::remove_cvref_t<Ts>, enum_map> && ... ) )
				&& ( std::constructible_from<value_type, Ts> && ... )
			)
		constexpr enum_map( Ts&&... args ) noexcept( ( std::is_nothrow_constructible_v<value_type, Ts> && ... ) )
			: m_container{ static_cast<value_type>( std::forward<Ts>( args ) )... }
		{
		}

		/// @brief Accesses the value mapped to @p key.
		/// @param key The enumerator whose value to access.
		/// @return A reference to the mapped value.
		[[nodiscard]] constexpr reference operator[]( const key_type key ) noexcept
		{
			return index_direct( static_cast<size_type>( key ) );
		}
		/// @copydoc operator[](const key_type)
		[[nodiscard]] constexpr const_reference operator[]( const key_type key ) const noexcept
		{
			return index_direct( static_cast<size_type>( key ) );
		}

		/// @brief Accesses the value mapped to @p key with bounds checking.
		/// @param key The enumerator whose value to access.
		/// @return A reference to the mapped value.
		/// @throws std::out_of_range If @p key is outside [0, @ref size()).
		[[nodiscard]] constexpr reference at( const key_type key )
		{
			const size_type index = static_cast<size_type>( key );
			if ( index >= max_size )
			{
				throw std::out_of_range( "Enum key out of range" );
			}
			return m_container[ index ];
		}
		/// @copydoc at(const key_type)
		[[nodiscard]] constexpr const_reference at( const key_type key ) const
		{
			const size_type index = static_cast<size_type>( key );
			if ( index >= max_size )
			{
				throw std::out_of_range( "Enum key out of range" );
			}
			return m_container[ index ];
		}

		/// @brief Accesses the value at the raw underlying @p index, bypassing the enumerator cast.
		/// @param index The zero-based index into the backing array.
		/// @return A reference to the value at that index.
		[[nodiscard]] constexpr reference index_direct( const size_type index ) noexcept
		{
			MCLO_DEBUG_ASSERT( index < max_size, "Index out of bounds" );
			return m_container[ index ];
		}
		/// @copydoc index_direct(const size_type)
		[[nodiscard]] constexpr const_reference index_direct( const size_type index ) const noexcept
		{
			MCLO_DEBUG_ASSERT( index < max_size, "Index out of bounds" );
			return m_container[ index ];
		}

		/// @brief Assigns @p value to every key.
		/// @param value The value copied into each entry.
		constexpr void fill( const_reference value ) noexcept( std::is_nothrow_copy_assignable_v<value_type> )
		{
			m_container.fill( value );
		}

		/// @brief Swaps the contents of this map with @p other.
		constexpr void swap( enum_map& other ) noexcept( std::is_nothrow_swappable_v<value_type> )
		{
			if ( this != std::addressof( other ) )
			{
				m_container.swap( other.m_container );
			}
		}

		/// @brief Swaps the contents of @p lhs and @p rhs.
		friend constexpr void swap( enum_map& lhs, enum_map& rhs ) noexcept( std::is_nothrow_swappable_v<value_type> )
		{
			lhs.swap( rhs );
		}

		/// @brief Returns a span over the mapped values in key order.
		[[nodiscard]] constexpr mclo::span<value_type, max_size> as_span() noexcept
		{
			return m_container;
		}

		/// @copydoc as_span()
		[[nodiscard]] constexpr mclo::span<const value_type, max_size> as_span() const noexcept
		{
			return m_container;
		}

		/// @brief Returns @c false (an @ref enum_map always contains @p SizeEnum > 0 entries).
		[[nodiscard]] static constexpr bool empty() noexcept
		{
			return false;
		}

		/// @brief Returns the number of keys, which is always @p SizeEnum.
		[[nodiscard]] static constexpr size_type size() noexcept
		{
			return max_size;
		}

		/// @brief Returns a pointer to the underlying contiguous value array.
		[[nodiscard]] constexpr pointer data() noexcept
		{
			return m_container.data();
		}
		/// @copydoc data()
		[[nodiscard]] constexpr const_pointer data() const noexcept
		{
			return m_container.data();
		}

		/// @brief Returns a reference to the value of the first key.
		[[nodiscard]] constexpr reference front() noexcept
		{
			return m_container.front();
		}
		/// @copydoc front()
		[[nodiscard]] constexpr const_reference front() const noexcept
		{
			return m_container.front();
		}

		/// @brief Returns a reference to the value of the last key.
		[[nodiscard]] constexpr reference back() noexcept
		{
			return m_container.back();
		}
		/// @copydoc back()
		[[nodiscard]] constexpr const_reference back() const noexcept
		{
			return m_container.back();
		}

		/// @brief Returns an iterator to the first key/value entry.
		[[nodiscard]] constexpr iterator begin() noexcept
		{
			return { m_container.begin(), 0 };
		}
		/// @copydoc begin()
		[[nodiscard]] constexpr const_iterator begin() const noexcept
		{
			return { m_container.begin(), 0 };
		}
		/// @brief Returns a const iterator to the first key/value entry.
		[[nodiscard]] constexpr const_iterator cbegin() const noexcept
		{
			return { m_container.cbegin(), 0 };
		}

		/// @brief Returns an iterator one past the last key/value entry.
		[[nodiscard]] constexpr iterator end() noexcept
		{
			return { m_container.end(), max_size };
		}
		/// @copydoc end()
		[[nodiscard]] constexpr const_iterator end() const noexcept
		{
			return { m_container.end(), max_size };
		}
		/// @brief Returns a const iterator one past the last key/value entry.
		[[nodiscard]] constexpr const_iterator cend() const noexcept
		{
			return { m_container.cend(), max_size };
		}

		/// @brief Returns a reverse iterator to the last key/value entry.
		[[nodiscard]] constexpr reverse_iterator rbegin() noexcept
		{
			return std::make_reverse_iterator( end() );
		}
		/// @copydoc rbegin()
		[[nodiscard]] constexpr const_reverse_iterator rbegin() const noexcept
		{
			return std::make_reverse_iterator( end() );
		}
		/// @brief Returns a const reverse iterator to the last key/value entry.
		[[nodiscard]] constexpr const_reverse_iterator crbegin() const noexcept
		{
			return std::make_reverse_iterator( cend() );
		}

		/// @brief Returns a reverse iterator one before the first key/value entry.
		[[nodiscard]] constexpr reverse_iterator rend() noexcept
		{
			return std::make_reverse_iterator( begin() );
		}
		/// @copydoc rend()
		[[nodiscard]] constexpr const_reverse_iterator rend() const noexcept
		{
			return std::make_reverse_iterator( begin() );
		}
		/// @brief Returns a const reverse iterator one before the first key/value entry.
		[[nodiscard]] constexpr const_reverse_iterator crend() const noexcept
		{
			return std::make_reverse_iterator( cbegin() );
		}

		/// @brief Lexicographically compares two maps by their values in key order.
		[[nodiscard]] constexpr auto operator<=>( const enum_map& other ) const = default;

	private:
		container_type m_container{};
	};
}
