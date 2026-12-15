#pragma once

#include "mclo/debug/assert.hpp"

#include <array>
#include <bit>
#include <climits>
#include <concepts>
#include <cstdint>
#include <functional>
#include <iterator>
#include <limits>
#include <ranges>
#include <type_traits>
#include <utility>

namespace mclo
{
	/// @brief Indicates which buffer contains the sorted output after a radix sort.
	enum class radix_sort_result : bool
	{
		/// @brief The sorted data is in the source range.
		in_source,

		/// @brief The sorted data is in the output range.
		in_output,
	};

	namespace detail
	{
		static_assert( CHAR_BIT == 8, "radix_sort requires 8-bit bytes" );

		template <typename T>
		concept bool_like_key =
			std::same_as<T, bool> || ( std::is_enum_v<T> && std::same_as<std::underlying_type_t<T>, bool> );

		template <std::unsigned_integral T>
			requires( !std::same_as<T, bool> )
		[[nodiscard]] constexpr T to_radix_key( const T value ) noexcept
		{
			return value;
		}

		template <std::signed_integral T>
		[[nodiscard]] constexpr auto to_radix_key( const T value ) noexcept
		{
			using unsigned_t = std::make_unsigned_t<T>;
			constexpr unsigned_t sign_bit =
				static_cast<unsigned_t>( unsigned_t{ 1 } << ( sizeof( T ) * CHAR_BIT - 1 ) );
			return static_cast<unsigned_t>( static_cast<unsigned_t>( value ) ^ sign_bit );
		}

		template <typename T>
			requires std::is_enum_v<T> && ( !std::same_as<std::underlying_type_t<T>, bool> )
		[[nodiscard]] constexpr auto to_radix_key( const T value ) noexcept
		{
			return to_radix_key( static_cast<std::underlying_type_t<T>>( value ) );
		}

		[[nodiscard]] constexpr std::uint32_t to_radix_key( const float value ) noexcept
		{
			static_assert(
				std::numeric_limits<float>::is_iec559 && sizeof( float ) == sizeof( std::uint32_t ),
				"radix_sort requires IEEE-754 32-bit float"
			);
			const std::uint32_t bits = std::bit_cast<std::uint32_t>( value );
			const std::uint32_t mask = ( std::uint32_t{ 0 } - ( bits >> 31 ) ) | 0x80000000u;
			return bits ^ mask;
		}

		[[nodiscard]] constexpr std::uint64_t to_radix_key( const double value ) noexcept
		{
			static_assert(
				std::numeric_limits<double>::is_iec559 && sizeof( double ) == sizeof( std::uint64_t ),
				"radix_sort requires IEEE-754 64-bit double"
			);
			const std::uint64_t bits = std::bit_cast<std::uint64_t>( value );
			const std::uint64_t mask = ( std::uint64_t{ 0 } - ( bits >> 63 ) ) | ( std::uint64_t{ 1 } << 63 );
			return bits ^ mask;
		}

		template <typename T>
		concept radix_key = requires( const T& value ) {
			{ to_radix_key( value ) } -> std::unsigned_integral;
		};

		template <typename T>
		constexpr std::size_t radix_key_bytes_v = sizeof( decltype( to_radix_key( std::declval<T>() ) ) );

		template <bool_like_key T>
		constexpr std::size_t radix_key_bytes_v<T> = 1;

		template <typename KeyExtractor, typename It>
		using extracted_key_t = std::decay_t<std::indirect_result_t<KeyExtractor&, It>>;

		template <typename It, typename OutIt, typename KeyExtractor>
		concept radix_sortable_buffers = std::random_access_iterator<It> && std::random_access_iterator<OutIt>
			&& std::output_iterator<OutIt, std::iter_value_t<It>> && std::indirectly_unary_invocable<KeyExtractor, It>
			&& requires( It source, OutIt destination ) { *destination = std::move( *source ); };

		template <typename It, typename OutIt, typename KeyExtractor>
		concept counting_sortable = radix_sortable_buffers<It, OutIt, KeyExtractor>
			&& ( bool_like_key<extracted_key_t<KeyExtractor, It>>
				 || ( radix_key<extracted_key_t<KeyExtractor, It>>
					  && radix_key_bytes_v<extracted_key_t<KeyExtractor, It>> == 1 ) );

		template <typename It, typename OutIt, typename KeyExtractor>
		concept radix_sortable =
			radix_sortable_buffers<It, OutIt, KeyExtractor> && radix_sortable_buffers<OutIt, It, KeyExtractor>
			&& std::same_as<std::iter_value_t<It>, std::iter_value_t<OutIt>>
			&& std::same_as<extracted_key_t<KeyExtractor, It>, extracted_key_t<KeyExtractor, OutIt>>
			&& ( bool_like_key<extracted_key_t<KeyExtractor, It>> || radix_key<extracted_key_t<KeyExtractor, It>> );

		template <typename It, typename Sentinel, typename OutIt, typename KeyExtractor>
		constexpr bool is_nothrow_counting_sortable_v =
			std::is_nothrow_copy_constructible_v<It> && std::is_nothrow_copy_constructible_v<Sentinel>
			&& std::is_nothrow_copy_constructible_v<OutIt> && std::is_nothrow_move_constructible_v<KeyExtractor>
			&& noexcept( std::declval<Sentinel&>() - std::declval<It&>() )
			&& noexcept( static_cast<bool>( std::declval<It&>() != std::declval<Sentinel&>() ) )
			&& noexcept( ++std::declval<It&>() ) && noexcept( std::declval<OutIt&>() + std::iter_difference_t<OutIt>{} )
			&& noexcept( std::declval<OutIt&>()[ std::iter_difference_t<OutIt>{} ] = std::move( *std::declval<It&>() ) )
			&& noexcept( *std::declval<OutIt&>()++ = std::move( *std::declval<It&>() ) )
			&& std::is_nothrow_invocable_v<KeyExtractor&, std::iter_reference_t<It>>;

		template <typename It, typename Sentinel, typename OutIt, typename KeyExtractor>
		constexpr bool is_nothrow_radix_sortable_v = is_nothrow_counting_sortable_v<It, Sentinel, OutIt, KeyExtractor>
			&& is_nothrow_counting_sortable_v<OutIt, OutIt, It, KeyExtractor>;

		template <typename Range>
		constexpr auto radix_sort_end( Range& source ) noexcept( noexcept(
			std::ranges::begin( source )
			+ static_cast<std::ranges::range_difference_t<Range>>( std::ranges::size( source ) )
		) )
		{
			return std::ranges::begin( source )
				+ static_cast<std::ranges::range_difference_t<Range>>( std::ranges::size( source ) );
		}

		template <
			typename It,
			std::sized_sentinel_for<It> Sentinel,
			typename OutIt,
			typename KeyExtractor = std::identity>
			requires counting_sortable<It, OutIt, KeyExtractor>
		constexpr void counting_sort_bool_impl(
			It first, Sentinel last, OutIt out, KeyExtractor key_extractor = {}
		) noexcept( is_nothrow_counting_sortable_v<It, Sentinel, OutIt, KeyExtractor> )
		{
			std::iter_difference_t<OutIt> num_false = 0;
			for ( It it = first; it != last; ++it )
			{
				num_false += !static_cast<bool>( std::invoke( key_extractor, *it ) );
			}

			OutIt true_it = out + num_false;
			for ( ; first != last; ++first )
			{
				if ( static_cast<bool>( std::invoke( key_extractor, *first ) ) )
				{
					*true_it++ = std::move( *first );
				}
				else
				{
					*out++ = std::move( *first );
				}
			}
		}

		template <
			std::unsigned_integral CountT,
			typename It,
			std::sized_sentinel_for<It> Sentinel,
			typename OutIt,
			typename KeyExtractor = std::identity>
			requires counting_sortable<It, OutIt, KeyExtractor>
		constexpr void counting_sort_impl(
			It first, Sentinel last, OutIt out, KeyExtractor key_extractor = {}
		) noexcept( is_nothrow_counting_sortable_v<It, Sentinel, OutIt, KeyExtractor> )
		{
			std::array<CountT, 256> count{};
			for ( It it = first; it != last; ++it )
			{
				const auto key = to_radix_key( std::invoke( key_extractor, *it ) );
				++count[ key ];
			}

			CountT total = 0;
			for ( CountT& c : count )
			{
				const CountT old_count = c;
				c = total;
				total += old_count;
			}

			for ( ; first != last; ++first )
			{
				const auto key = to_radix_key( std::invoke( key_extractor, *first ) );
				out[ static_cast<std::iter_difference_t<OutIt>>( count[ key ]++ ) ] = std::move( *first );
			}
		}

		template <
			std::unsigned_integral CountT,
			typename It,
			std::sized_sentinel_for<It> Sentinel,
			typename OutIt,
			typename KeyExtractor>
			requires radix_sortable<It, OutIt, KeyExtractor>
		[[nodiscard]] constexpr radix_sort_result radix_sort_impl(
			It first, Sentinel last, OutIt out, KeyExtractor key_extractor
		) noexcept( is_nothrow_radix_sortable_v<It, Sentinel, OutIt, KeyExtractor> )
		{
			using key_type = extracted_key_t<KeyExtractor, It>;
			constexpr std::size_t key_bytes = radix_key_bytes_v<key_type>;

			const auto size = last - first;
			const auto expected_count = static_cast<CountT>( size );

			// Build all byte-level histograms in a single pass
			std::array<std::array<CountT, 256>, key_bytes> counts{};
			for ( It it = first; it != last; ++it )
			{
				const auto key = to_radix_key( std::invoke( key_extractor, *it ) );
				for ( std::size_t byte_index = 0; byte_index < key_bytes; ++byte_index )
				{
					++counts[ byte_index ][ ( key >> ( byte_index * 8 ) ) & 0xFF ];
				}
			}

			// Convert each histogram to prefix sums, skipping bytes that are identical across all elements
			std::array<bool, key_bytes> skip_pass{};
			for ( std::size_t byte_index = 0; byte_index < key_bytes; ++byte_index )
			{
				CountT total = 0;
				for ( CountT& c : counts[ byte_index ] )
				{
					const CountT old_count = c;
					if ( old_count == expected_count )
					{
						skip_pass[ byte_index ] = true;
						break;
					}
					c = total;
					total += old_count;
				}
			}

			// Scatter passes, LSB first, ping-ponging between source and out
			const OutIt out_last = out + static_cast<std::iter_difference_t<OutIt>>( size );
			bool in_output = false;

			for ( std::size_t byte_index = 0; byte_index < key_bytes; ++byte_index )
			{
				if ( skip_pass[ byte_index ] )
				{
					continue;
				}

				auto& byte_counts = counts[ byte_index ];
				const auto shift = static_cast<unsigned>( byte_index * 8 );

				if ( !in_output )
				{
					for ( auto it = first; it != last; ++it )
					{
						const auto key = to_radix_key( std::invoke( key_extractor, *it ) );
						const auto bucket = ( key >> shift ) & 0xFF;
						out[ static_cast<std::iter_difference_t<OutIt>>( byte_counts[ bucket ]++ ) ] = std::move( *it );
					}
				}
				else
				{
					for ( auto it = out; it != out_last; ++it )
					{
						const auto key = to_radix_key( std::invoke( key_extractor, *it ) );
						const auto bucket = ( key >> shift ) & 0xFF;
						first[ static_cast<std::iter_difference_t<It>>( byte_counts[ bucket ]++ ) ] = std::move( *it );
					}
				}

				in_output = !in_output;
			}

			return in_output ? radix_sort_result::in_output : radix_sort_result::in_source;
		}
	}

	/// @brief Stably sorts elements by a 1-byte or boolean key using a counting sort.
	/// @details Always writes the sorted result to the output range while preserving the relative order of
	/// elements with equal keys. Supported key types are @c bool, 1-byte signed/unsigned integral types, and
	/// enums with a @c bool or 1-byte underlying type. For boolean keys a specialized two-bucket partition is
	/// used; for 1-byte integer keys a 256-bucket counting sort is used.
	/// @tparam It Random access iterator to the source range.
	/// @tparam Sentinel Sized sentinel type for @p It.
	/// @tparam OutIt Random access output iterator to the destination range.
	/// @tparam KeyExtractor Unary invocable that extracts a 1-byte or boolean sort key from each element.
	/// @param first Iterator to the first element of the source range.
	/// @param last Sentinel denoting the end of the source range.
	/// @param out Iterator to the first element of the destination range.
	/// @param key_extractor Functor that extracts the sort key from each element.
	/// @pre The destination range must be at least as large as the source range.
	/// @pre The source and destination ranges must not overlap.
	/// @note @p key_extractor is invoked multiple times per element and should be cheap and deterministic.
	/// @note Profile before committing to this over a comparison sort. Performance relative
	/// to @c std::sort improves with smaller element types and larger ranges.
	template <typename It, std::sized_sentinel_for<It> Sentinel, typename OutIt, typename KeyExtractor = std::identity>
		requires detail::counting_sortable<It, OutIt, KeyExtractor>
	constexpr void counting_sort(
		It first, Sentinel last, OutIt out, KeyExtractor key_extractor = {}
	) noexcept( detail::is_nothrow_counting_sortable_v<It, Sentinel, OutIt, KeyExtractor> )
	{
		const auto size = last - first;
		MCLO_DEBUG_ASSERT( size >= 0, "Source range must be valid (first <= last)" );
		if ( size == 0 )
		{
			return;
		}
		if ( size == 1 )
		{
			*out = std::move( *first );
			return;
		}

		using key_type = detail::extracted_key_t<KeyExtractor, It>;

		if constexpr ( detail::bool_like_key<key_type> )
		{
			detail::counting_sort_bool_impl( first, last, out, std::move( key_extractor ) );
		}
		else
		{
			const auto count = static_cast<std::size_t>( size );
			if ( count <= std::numeric_limits<std::uint8_t>::max() )
			{
				detail::counting_sort_impl<std::uint8_t>( first, last, out, std::move( key_extractor ) );
			}
			else if ( count <= std::numeric_limits<std::uint16_t>::max() )
			{
				detail::counting_sort_impl<std::uint16_t>( first, last, out, std::move( key_extractor ) );
			}
			else if constexpr ( sizeof( std::size_t ) <= sizeof( std::uint32_t ) )
			{
				detail::counting_sort_impl<std::uint32_t>( first, last, out, std::move( key_extractor ) );
			}
			else if ( count <= std::numeric_limits<std::uint32_t>::max() )
			{
				detail::counting_sort_impl<std::uint32_t>( first, last, out, std::move( key_extractor ) );
			}
			else
			{
				detail::counting_sort_impl<std::uint64_t>( first, last, out, std::move( key_extractor ) );
			}
		}
	}

	/// @brief Stably sorts elements of a range by a 1-byte or boolean key using a counting sort.
	/// @details Always writes the sorted result to @p out while preserving the relative order of elements
	/// with equal keys.
	/// @tparam SourceRange Sized random access source range type.
	/// @tparam OutRange Sized random access destination range type.
	/// @tparam KeyExtractor Unary invocable that extracts a 1-byte or boolean sort key from each element.
	/// @param source Source range to sort.
	/// @param out Destination range receiving the sorted elements.
	/// @param key_extractor Functor that extracts the sort key from each element.
	/// @pre @p out must be at least as large as @p source.
	/// @pre @p source and @p out must not overlap.
	template <
		std::ranges::random_access_range SourceRange,
		std::ranges::random_access_range OutRange,
		typename KeyExtractor = std::identity>
		requires std::ranges::sized_range<SourceRange> && std::ranges::sized_range<OutRange>
		&& detail::
			counting_sortable<std::ranges::iterator_t<SourceRange>, std::ranges::iterator_t<OutRange>, KeyExtractor>
	constexpr void counting_sort( SourceRange&& source, OutRange&& out, KeyExtractor key_extractor = {} ) noexcept(
		noexcept( std::ranges::size( source ) ) && noexcept( std::ranges::size( out ) )
		&& noexcept( mclo::counting_sort(
			std::ranges::begin( source ),
			detail::radix_sort_end( source ),
			std::ranges::begin( out ),
			std::move( key_extractor )
		) )
	)
	{
		MCLO_DEBUG_ASSERT(
			std::ranges::size( out ) >= std::ranges::size( source ),
			"Destination range must be at least as large as source range"
		);
		mclo::counting_sort(
			std::ranges::begin( source ),
			detail::radix_sort_end( source ),
			std::ranges::begin( out ),
			std::move( key_extractor )
		);
	}

	/// @brief Stably sorts elements by key using an LSB radix sort.
	/// @details Performs a least-significant-byte-first stable radix sort, scattering elements between the
	/// source and output buffers on alternating passes while skipping byte positions that are identical across
	/// all elements. For 1-byte and boolean keys this delegates to @ref counting_sort. Supported key types are
	/// @c bool, signed/unsigned integral types, enums, and IEEE-754 @c float and @c double. Floating-point keys
	/// follow IEEE-754 total ordering: negative NaNs sort before @c -inf, @c -0.0 sorts before @c +0.0, and
	/// positive NaNs sort after @c +inf without undefined behaviour. The returned @ref radix_sort_result
	/// indicates which buffer holds the sorted data after the final pass.
	/// @tparam It Writable random access iterator to the source range.
	/// @tparam Sentinel Sized sentinel type for @p It.
	/// @tparam OutIt Writable random access iterator with the same value type as @p It.
	/// @tparam KeyExtractor Unary invocable that extracts a sortable key from elements in either buffer.
	/// @param first Iterator to the first element of the source range.
	/// @param last Sentinel denoting the end of the source range.
	/// @param out Iterator to the first element of the destination range.
	/// @param key_extractor Functor that extracts the sort key from each element.
	/// @return @ref radix_sort_result::in_output if the sorted data is in the output range,
	/// @ref radix_sort_result::in_source if it remains in the source range.
	/// @pre The destination range must be at least as large as the source range.
	/// @pre The source and destination ranges must not overlap.
	/// @pre Moving an element between buffers must preserve its extracted key.
	/// @note @p key_extractor is invoked multiple times per element and should be cheap and deterministic.
	/// @note Profile before committing to this over a comparison sort. Performance relative
	/// to @c std::sort improves with smaller element types, smaller key types, and larger ranges.
	/// The number of scatter passes scales linearly with the number of non-uniform key bytes.
	/// @warning The source range may be modified regardless of the returned result.
	template <typename It, std::sized_sentinel_for<It> Sentinel, typename OutIt, typename KeyExtractor = std::identity>
		requires detail::radix_sortable<It, OutIt, KeyExtractor>
	[[nodiscard]] constexpr radix_sort_result radix_sort(
		It first, Sentinel last, OutIt out, KeyExtractor key_extractor = {}
	) noexcept( detail::is_nothrow_radix_sortable_v<It, Sentinel, OutIt, KeyExtractor> )
	{
		const auto size = last - first;
		MCLO_DEBUG_ASSERT( size >= 0, "Source range must be valid (first <= last)" );
		if ( size <= 1 )
		{
			return radix_sort_result::in_source;
		}

		using key_type = detail::extracted_key_t<KeyExtractor, It>;

		if constexpr ( detail::bool_like_key<key_type> || detail::radix_key_bytes_v<key_type> == 1 )
		{
			counting_sort( first, last, out, std::move( key_extractor ) );
			return radix_sort_result::in_output;
		}
		else
		{
			const auto count = static_cast<std::size_t>( size );
			if ( count <= std::numeric_limits<std::uint8_t>::max() )
			{
				return detail::radix_sort_impl<std::uint8_t>( first, last, out, std::move( key_extractor ) );
			}
			else if ( count <= std::numeric_limits<std::uint16_t>::max() )
			{
				return detail::radix_sort_impl<std::uint16_t>( first, last, out, std::move( key_extractor ) );
			}
			else if constexpr ( sizeof( std::size_t ) <= sizeof( std::uint32_t ) )
			{
				return detail::radix_sort_impl<std::uint32_t>( first, last, out, std::move( key_extractor ) );
			}
			else if ( count <= std::numeric_limits<std::uint32_t>::max() )
			{
				return detail::radix_sort_impl<std::uint32_t>( first, last, out, std::move( key_extractor ) );
			}
			else
			{
				return detail::radix_sort_impl<std::uint64_t>( first, last, out, std::move( key_extractor ) );
			}
		}
	}

	/// @brief Stably sorts elements of a range by key using an LSB radix sort.
	/// @details Delegates to the iterator overload of @ref radix_sort and asserts in debug builds that
	/// @p out is at least as large as @p source.
	/// @tparam SourceRange Sized writable random access source range type.
	/// @tparam OutRange Sized writable random access destination range type.
	/// @tparam KeyExtractor Unary invocable that extracts a sortable key from elements in either buffer.
	/// @param source Source range to sort.
	/// @param out Destination buffer range.
	/// @param key_extractor Functor that extracts the sort key from each element.
	/// @return @ref radix_sort_result::in_output if the sorted data is in @p out,
	/// @ref radix_sort_result::in_source if it remains in @p source.
	/// @pre @p out must be at least as large as @p source.
	/// @pre @p source and @p out must not overlap.
	/// @pre Moving an element between buffers must preserve its extracted key.
	/// @warning @p source may be modified regardless of the returned result.
	template <
		std::ranges::random_access_range SourceRange,
		std::ranges::random_access_range OutRange,
		typename KeyExtractor = std::identity>
		requires std::ranges::sized_range<SourceRange> && std::ranges::sized_range<OutRange>
		&& detail::radix_sortable<std::ranges::iterator_t<SourceRange>, std::ranges::iterator_t<OutRange>, KeyExtractor>
	[[nodiscard]] constexpr radix_sort_result
	radix_sort( SourceRange&& source, OutRange&& out, KeyExtractor key_extractor = {} ) noexcept(
		noexcept( std::ranges::size( source ) ) && noexcept( std::ranges::size( out ) )
		&& noexcept( mclo::radix_sort(
			std::ranges::begin( source ),
			detail::radix_sort_end( source ),
			std::ranges::begin( out ),
			std::move( key_extractor )
		) )
	)
	{
		MCLO_DEBUG_ASSERT(
			std::ranges::size( out ) >= std::ranges::size( source ),
			"Destination range must be at least as large as source range"
		);
		return mclo::radix_sort(
			std::ranges::begin( source ),
			detail::radix_sort_end( source ),
			std::ranges::begin( out ),
			std::move( key_extractor )
		);
	}
}
