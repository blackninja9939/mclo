#pragma once

#include "mclo/debug/assert.hpp"
#include "mclo/enum/enum_map.hpp"
#include "mclo/numeric/standard_integer_type.hpp"
#include "mclo/platform/cpp_feature_compat.hpp"
#include "mclo/utility/to_underlying.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <concepts>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <ranges>
#include <type_traits>
#include <utility>

namespace mclo
{
	/// @brief A fixed-size bidirectional map between every enumerator of @p TEnum and an associated value.
	/// @details Supports lookup in both directions: an enumerator to its value (O(1) array index) and a value back to
	/// its enumerator (via the search strategy supplied by @p Traits). The full mapping is provided once at
	/// construction and is immutable thereafter. Prefer the @ref enum_bi_map, @ref enum_bi_map_linear, or
	/// @ref enum_bi_map_binary aliases rather than naming this template directly.
	/// @tparam TEnum The enumeration type.
	/// @tparam TValue The value associated with each enumerator.
	/// @tparam SizeEnum The number of enumerators.
	/// @tparam Traits The search policy providing @c setup and @c search for the value-to-enumerator direction.
	template <typename TEnum, typename TValue, TEnum SizeEnum, typename Traits>
	class enum_bi_map_generic
	{
	public:
		static_assert( std::is_enum_v<TEnum>, "TEnum must be an enumeration type" );
		static_assert( mclo::to_underlying( SizeEnum ) > 0, "SizeEnum should be a positive value" );

		using index_type = mclo::uint_least_t<std::bit_width( static_cast<std::size_t>( SizeEnum ) )>;
		static constexpr index_type max_size = static_cast<index_type>( SizeEnum );
		using data_pair = std::pair<TEnum, TValue>;
		using storage_type = std::array<data_pair, max_size>;
		using const_iterator = typename storage_type::const_iterator;

		constexpr enum_bi_map_generic( const enum_bi_map_generic& ) = default;
		constexpr enum_bi_map_generic( enum_bi_map_generic&& ) = default;
		enum_bi_map_generic& operator=( const enum_bi_map_generic& ) = delete;
		enum_bi_map_generic& operator=( enum_bi_map_generic&& ) = delete;

		/// @brief Constructs the map from a sized range of exactly @p SizeEnum enumerator/value pairs.
		/// @details Lvalues, views and borrowed ranges preserve the iterator's reference category.
		/// Other rvalue ranges are consumed through move iterators.
		/// @param init_data The range of @ref data_pair entries defining the mapping.
		/// @pre @p init_data must contain exactly one pair per enumerator in [0, @p SizeEnum), with unique values.
		template <std::ranges::input_range Range>
			requires(
				std::ranges::sized_range<Range> && !std::same_as<std::remove_cvref_t<Range>, enum_bi_map_generic>
				&& std::convertible_to<typename detail::enum_map_input<Range>::reference, data_pair>
				&& std::indirectly_copyable<
					typename detail::enum_map_input<Range>::iterator,
					typename storage_type::iterator>
			)
		constexpr explicit enum_bi_map_generic( Range&& init_data )
		{
			MCLO_DEBUG_ASSERT( std::ranges::size( init_data ) == max_size, "Invalid size for enum_bi_map" );
			using input = detail::enum_map_input<Range>;
			std::ranges::copy( input::begin( init_data ), input::end( init_data ), m_data_to_enum.begin() );
			finalize();
		}

		/// @brief Constructs the map from an initializer list of exactly @p SizeEnum enumerator/value pairs.
		/// @param init_data The initializer list of @ref data_pair entries defining the mapping.
		/// @pre @p init_data must contain exactly one pair per enumerator in [0, @p SizeEnum), with unique values.
		constexpr enum_bi_map_generic( const std::initializer_list<data_pair> init_data )
			requires std::is_copy_assignable_v<data_pair>
		{
			MCLO_DEBUG_ASSERT( init_data.size() == max_size, "Invalid size for enum_bi_map" );
			std::ranges::copy( init_data, m_data_to_enum.begin() );
			finalize();
		}

		/// @brief Looks up the enumerator associated with @p key.
		/// @param key The value to search for.
		/// @return The matching enumerator, or an empty optional if @p key is not present.
		template <typename Key>
		[[nodiscard]] constexpr std::optional<TEnum> lookup_from_data( const Key& key ) const noexcept(
			noexcept( Traits::search( m_data_to_enum, key ) )
			&& noexcept( static_cast<bool>( m_data_to_enum[ 0 ].second == key ) )
		)
		{
			const auto it = Traits::search( m_data_to_enum, key );
			if ( it == m_data_to_enum.end() || !static_cast<bool>( it->second == key ) ) [[unlikely]]
			{
				return {};
			}

			return it->first;
		}

		/// @brief Returns the value associated with the enumerator @p e.
		/// @param e The enumerator to look up.
		/// @return A reference to the associated value.
		[[nodiscard]] constexpr const TValue& lookup_from_enum( const TEnum e ) const noexcept
		{
			return m_data_to_enum[ m_enum_to_data_index[ e ] ].second;
		}

		/// @brief Returns the number of mapped entries, which is always @p SizeEnum.
		[[nodiscard]] static constexpr std::size_t size() noexcept
		{
			return max_size;
		}

		/// @brief Returns a const iterator to the first stored pair.
		[[nodiscard]] constexpr const_iterator begin() const noexcept
		{
			return m_data_to_enum.begin();
		}
		/// @brief Returns a const iterator to the first stored pair.
		[[nodiscard]] constexpr const_iterator cbegin() const noexcept
		{
			return m_data_to_enum.cbegin();
		}

		/// @brief Returns a const iterator past the last stored pair.
		[[nodiscard]] constexpr const_iterator end() const noexcept
		{
			return m_data_to_enum.end();
		}
		/// @brief Returns a const iterator past the last stored pair.
		[[nodiscard]] constexpr const_iterator cend() const noexcept
		{
			return m_data_to_enum.cend();
		}

		/// @brief Compares two bidirectional maps for logical mapping equality (independent of input order).
		[[nodiscard]] constexpr bool operator==( const enum_bi_map_generic& other ) const noexcept(
			noexcept( static_cast<bool>( std::declval<const TValue&>() == std::declval<const TValue&>() ) )
		)
			requires std::equality_comparable<TValue>
		{
			for ( index_type index = 0; index < max_size; ++index )
			{
				const auto key = static_cast<TEnum>( index );
				if ( !static_cast<bool>( lookup_from_enum( key ) == other.lookup_from_enum( key ) ) )
				{
					return false;
				}
			}
			return true;
		}

	private:
		constexpr void finalize()
		{
			Traits::setup( m_data_to_enum );

			std::array<bool, max_size> seen{};
			for ( index_type index = 0; index < max_size; ++index )
			{
				const auto& [ enumerator, value ] = m_data_to_enum[ index ];
				const auto raw_index = static_cast<std::size_t>( enumerator );
				MCLO_DEBUG_ASSERT( raw_index < max_size, "Enumerator out of range for enum_bi_map" );
				MCLO_DEBUG_ASSERT( !seen[ raw_index ], "Duplicate enumerator in enum_bi_map" );
				MCLO_DEBUG_ASSERT(
					Traits::search( std::as_const( m_data_to_enum ), value ) == cbegin() + index,
					"Duplicate value in enum_bi_map"
				);
				seen[ raw_index ] = true;
				m_enum_to_data_index[ enumerator ] = index;
			}
		}

		storage_type m_data_to_enum{};
		mclo::enum_map<TEnum, index_type, SizeEnum> m_enum_to_data_index;
	};

	namespace detail
	{
		struct pair_second
		{
			template <typename T, typename U>
			[[nodiscard]] MCLO_STATIC_CALL_OPERATOR constexpr const U& operator()(
				const std::pair<T, U>& pair
			) MCLO_CONST_CALL_OPERATOR noexcept
			{
				return pair.second;
			}
		};

		struct linear_search
		{
			template <typename Range>
			static constexpr void setup( Range&& ) noexcept
			{
			}

			template <std::ranges::contiguous_range Range, typename Find>
			[[nodiscard]] static constexpr auto search( Range&& range, const Find& find ) noexcept(
				noexcept( static_cast<bool>( std::ranges::begin( range )->second == find ) )
			)
			{
				return std::ranges::find( std::forward<Range>( range ), find, pair_second{} );
			}
		};

		struct binary_search
		{
			template <typename Range>
			static constexpr void setup( Range&& range )
			{
				std::ranges::sort( std::forward<Range>( range ), std::ranges::less{}, pair_second{} );
			}

			template <std::ranges::contiguous_range Range, typename Find>
			[[nodiscard]] static constexpr auto search( Range&& range, const Find& find ) noexcept(
				noexcept( static_cast<bool>( std::ranges::begin( range )->second < find ) )
			)
			{
				return std::ranges::lower_bound(
					std::forward<Range>( range ), find, std::ranges::less{}, pair_second{}
				);
			}
		};
	}

	/// @brief An @ref enum_bi_map_generic using linear search for value-to-enumerator lookup.
	/// @details Best for small mappings where a scan is faster than the overhead of an ordered search.
	template <typename TEnum, typename TValue, TEnum SizeEnum = mclo::enum_size<TEnum>>
	using enum_bi_map_linear = enum_bi_map_generic<TEnum, TValue, SizeEnum, detail::linear_search>;

	/// @brief An @ref enum_bi_map_generic using binary search for value-to-enumerator lookup.
	/// @details Sorts the entries by value at construction, making lookups O(log n); best for larger mappings.
	template <typename TEnum, typename TValue, TEnum SizeEnum = mclo::enum_size<TEnum>>
	using enum_bi_map_binary = enum_bi_map_generic<TEnum, TValue, SizeEnum, detail::binary_search>;

	/// @brief A bidirectional enumerator/value map that picks a search strategy based on its size.
	/// @details Resolves to @ref enum_bi_map_binary for 20 or more enumerators and @ref enum_bi_map_linear otherwise,
	/// giving a sensible default for the common case.
	template <typename TEnum, typename TValue, TEnum SizeEnum = mclo::enum_size<TEnum>>
	using enum_bi_map = std::conditional_t<
		( static_cast<std::size_t>( SizeEnum ) >= 20 ),
		enum_bi_map_binary<TEnum, TValue, SizeEnum>,
		enum_bi_map_linear<TEnum, TValue, SizeEnum>>;
}
