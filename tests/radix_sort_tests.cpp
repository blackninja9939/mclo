#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_range_equals.hpp>

#include "mclo/algorithm/radix_sort.hpp"
#include "mclo/container/span.hpp"
#include "mclo/meta/type_list.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <ranges>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
	enum class bool_enum : bool
	{
		off = false,
		on = true,
	};

	enum class u8_enum : std::uint8_t
	{
		a = 0,
		b = 10,
		c = 200,
	};

	enum class i32_enum : std::int32_t
	{
		neg = -1000,
		zero = 0,
		pos = 1000,
	};

	enum unscoped_enum
	{
		ue_neg = -50,
		ue_zero = 0,
		ue_pos = 50,
	};

	template <typename T>
	concept can_counting_sort = requires( std::vector<T>& src, std::vector<T>& dst ) {
		mclo::counting_sort( src.begin(), src.end(), dst.begin() );
	};

	template <typename T>
	concept can_radix_sort = requires( std::vector<T>& src, std::vector<T>& dst ) {
		mclo::radix_sort( src.begin(), src.end(), dst.begin() );
	};

	static_assert( can_counting_sort<std::uint8_t> );
	static_assert( can_counting_sort<std::int8_t> );
	static_assert( can_counting_sort<bool_enum> );
	static_assert( can_counting_sort<u8_enum> );
	static_assert( !can_counting_sort<std::uint16_t> );
	static_assert( !can_counting_sort<std::uint32_t> );
	static_assert( !can_counting_sort<i32_enum> );
	static_assert( !can_counting_sort<std::string> );

	static_assert( can_radix_sort<std::uint8_t> );
	static_assert( can_radix_sort<std::int32_t> );
	static_assert( can_radix_sort<float> );
	static_assert( can_radix_sort<double> );
	static_assert( can_radix_sort<bool_enum> );
	static_assert( can_radix_sort<u8_enum> );
	static_assert( can_radix_sort<i32_enum> );
	static_assert( can_radix_sort<unscoped_enum> );
	static_assert( !can_radix_sort<std::string> );
	static_assert( !can_radix_sort<long double> );
	static_assert( mclo::detail::radix_key_bytes_v<std::int8_t> == 1 );
	static_assert( mclo::detail::radix_key_bytes_v<std::int16_t> == 2 );
	static_assert( noexcept( mclo::counting_sort(
		std::declval<std::array<std::uint8_t, 4>&>(), std::declval<std::array<std::uint8_t, 4>&>()
	) ) );
	static_assert( noexcept(
		mclo::radix_sort( std::declval<std::array<std::int32_t, 4>&>(), std::declval<std::array<std::int32_t, 4>&>() )
	) );

	template <typename KeyT>
	struct keyed_value
	{
		KeyT key{};
		std::uint32_t payload{};

		auto operator<=>( const keyed_value& ) const = default;
	};

	struct extract_key
	{
		template <typename T>
		[[nodiscard]] constexpr auto operator()( const T& value ) const noexcept
		{
			return value.key;
		}
	};

	struct ref_qualified_key
	{
		constexpr std::uint32_t operator()( std::uint32_t value ) & noexcept
		{
			return value;
		}

		constexpr std::uint8_t operator()( std::uint32_t value ) && noexcept
		{
			return static_cast<std::uint8_t>( value );
		}
	};

	using keyed_item = keyed_value<std::uint16_t>;

	struct mismatched_keys
	{
		std::uint16_t operator()( keyed_item& ) const;
		std::int16_t operator()( keyed_item&& ) const;
	};

	using output_view = decltype( std::views::transform(
		std::declval<keyed_item ( & )[ 2 ]>(), []( keyed_item& value ) -> keyed_item&& { return std::move( value ); }
	) );
	static_assert( mclo::detail::radix_sortable<keyed_item*, std::ranges::iterator_t<output_view>, extract_key> );
	static_assert( !mclo::detail::radix_sortable<keyed_item*, std::ranges::iterator_t<output_view>, mismatched_keys> );

	template <typename T, typename KeyExtractor, std::size_t DataSize>
	struct radix_sort_test_case
	{
		using value_type = T;
		using key_extractor = KeyExtractor;
		using key_type = std::decay_t<std::invoke_result_t<KeyExtractor, const T&>>;
		static constexpr std::size_t data_size = DataSize;
	};

	template <typename T>
	[[nodiscard]] T make_value( const std::size_t index )
	{
		if constexpr ( std::same_as<T, bool> )
		{
			return ( index % 3 ) == 0;
		}
		else if constexpr ( std::same_as<T, unscoped_enum> )
		{
			constexpr std::array values{ ue_neg, ue_zero, ue_pos };
			return values[ index % values.size() ];
		}
		else if constexpr ( std::is_enum_v<T> )
		{
			return static_cast<T>( make_value<std::underlying_type_t<T>>( index ) );
		}
		else if constexpr ( std::integral<T> )
		{
			using unsigned_t = std::make_unsigned_t<T>;
			const auto mixed = static_cast<unsigned_t>( index * 0x9E3779B97F4A7C15ull + 0xBF58476D1CE4E5B9ull );
			return static_cast<T>( mixed );
		}
		else
		{
			const double x = static_cast<double>( ( index * 17 ) % 10007 ) - 5000.0;
			return static_cast<T>( x / 7.0 );
		}
	}

	template <typename T>
	[[nodiscard]] keyed_value<T> make_keyed_value( const std::size_t index )
	{
		return keyed_value<T>{ make_value<T>( index ), static_cast<std::uint32_t>( index * 13u + 7u ) };
	}

	template <typename T>
	void fill_sequence( std::vector<T>& values )
	{
		for ( std::size_t i = 0; i < values.size(); ++i )
		{
			values[ i ] = make_value<T>( i );
		}
	}

	template <typename T>
	void fill_sequence( std::vector<keyed_value<T>>& values )
	{
		for ( std::size_t i = 0; i < values.size(); ++i )
		{
			values[ i ] = make_keyed_value<T>( i );
		}
	}

	template <typename T>
	struct sized_ptr_sentinel
	{
		const T* end = nullptr;

		constexpr bool operator==( const T* ptr ) const noexcept
		{
			return ptr == end;
		}

		friend constexpr std::ptrdiff_t operator-( const sized_ptr_sentinel s, const T* ptr ) noexcept
		{
			return s.end - ptr;
		}

		friend constexpr std::ptrdiff_t operator-( const T* ptr, const sized_ptr_sentinel s ) noexcept
		{
			return ptr - s.end;
		}
	};

	struct throwing_copy_sentinel : sized_ptr_sentinel<std::uint8_t>
	{
		explicit throwing_copy_sentinel( const std::uint8_t* ptr = nullptr ) noexcept
			: sized_ptr_sentinel{ ptr }
		{
		}

		throwing_copy_sentinel( const throwing_copy_sentinel& )
		{
			throw 1;
		}
		throwing_copy_sentinel& operator=( const throwing_copy_sentinel& ) = default;
	};

	struct throwing_conversion_sentinel : sized_ptr_sentinel<std::uint8_t>
	{
		struct result
		{
			operator bool() const
			{
				throw 1;
			}
		};

		friend result operator!=( const std::uint8_t*, throwing_conversion_sentinel ) noexcept
		{
			return {};
		}
	};

	// clang-format off
	using non_bool_test_cases = mclo::meta::type_list<
		radix_sort_test_case<keyed_value<bool>, extract_key, 257>,
		radix_sort_test_case<bool_enum, std::identity, 257>,
		radix_sort_test_case<u8_enum, std::identity, 257>,
		radix_sort_test_case<i32_enum, std::identity, 257>,
		radix_sort_test_case<unscoped_enum, std::identity, 257>,
		radix_sort_test_case<std::uint8_t, std::identity, 257>,
		radix_sort_test_case<std::int8_t, std::identity, 257>,
		radix_sort_test_case<std::uint16_t, std::identity, 257>,
		radix_sort_test_case<std::int16_t, std::identity, 257>,
		radix_sort_test_case<std::uint32_t, std::identity, 257>,
		radix_sort_test_case<std::int32_t, std::identity, 257>,
		radix_sort_test_case<std::uint64_t, std::identity, 257>,
		radix_sort_test_case<std::int64_t, std::identity, 257>,
		radix_sort_test_case<float, std::identity, 257>,
		radix_sort_test_case<double, std::identity, 257>,
		radix_sort_test_case<keyed_value<std::uint8_t>, extract_key, 257>,
		radix_sort_test_case<keyed_value<std::int8_t>, extract_key, 257>,
		radix_sort_test_case<keyed_value<std::uint16_t>, extract_key, 257>,
		radix_sort_test_case<keyed_value<std::int16_t>, extract_key, 257>,
		radix_sort_test_case<keyed_value<std::uint32_t>, extract_key, 257>,
		radix_sort_test_case<keyed_value<std::int32_t>, extract_key, 257>,
		radix_sort_test_case<keyed_value<std::uint64_t>, extract_key, 257>,
		radix_sort_test_case<keyed_value<std::int64_t>, extract_key, 257>,
		radix_sort_test_case<keyed_value<float>, extract_key, 257>,
		radix_sort_test_case<keyed_value<double>, extract_key, 257>,
		// CountT boundary coverage for counting path (1-byte key)
		radix_sort_test_case<std::uint8_t, std::identity, 255>,
		radix_sort_test_case<std::uint8_t, std::identity, 256>,
		radix_sort_test_case<std::uint8_t, std::identity, 65535>,
		radix_sort_test_case<std::uint8_t, std::identity, 65536>,
		// CountT boundary coverage for radix path (multi-byte key)
		radix_sort_test_case<std::uint32_t, std::identity, 255>,
		radix_sort_test_case<std::uint32_t, std::identity, 256>,
		radix_sort_test_case<std::uint32_t, std::identity, 65535>,
		radix_sort_test_case<std::uint32_t, std::identity, 65536>
	>;
	// clang-format on

	constexpr std::array<std::int32_t, 5> constexpr_radix_sorted()
	{
		std::array<std::int32_t, 5> src{ 1000, -50, 0, -1000, 42 };
		std::array<std::int32_t, 5> dst{};
		const auto res = mclo::radix_sort( src.begin(), src.end(), dst.begin() );
		return res == mclo::radix_sort_result::in_output ? dst : src;
	}

	constexpr std::array<std::uint8_t, 5> constexpr_counting_sorted()
	{
		std::array<std::uint8_t, 5> src{ 200, 3, 255, 0, 42 };
		std::array<std::uint8_t, 5> dst{};
		mclo::counting_sort( src.begin(), src.end(), dst.begin() );
		return dst;
	}
}

TEST_CASE( "radix_sort random bool input, radix_sort, same result as std::stable_sort", "[algorithm][radix_sort]" )
{
	constexpr std::size_t data_size = 65536;
	auto source = std::make_unique<bool[]>( data_size );
	auto output = std::make_unique<bool[]>( data_size );
	auto expected = std::make_unique<bool[]>( data_size );
	for ( std::size_t i = 0; i < data_size; ++i )
	{
		source[ i ] = make_value<bool>( i );
		expected[ i ] = source[ i ];
	}

	const auto result = mclo::radix_sort( source.get(), source.get() + data_size, output.get() );

	std::stable_sort( expected.get(), expected.get() + data_size );
	const bool* const actual = result == mclo::radix_sort_result::in_output ? output.get() : source.get();
	CHECK_THAT(
		mclo::span( actual, data_size ), Catch::Matchers::RangeEquals( mclo::span( expected.get(), data_size ) )
	);
}

TEMPLATE_LIST_TEST_CASE(
	"radix_sort random input, radix_sort, same result as std::stable_sort",
	"[algorithm][radix_sort]",
	non_bool_test_cases
)
{
	using value_type = typename TestType::value_type;
	using key_extractor = typename TestType::key_extractor;
	constexpr std::size_t data_size = TestType::data_size;
	std::vector<value_type> source( data_size );
	fill_sequence( source );
	std::vector<value_type> expected = source;

	std::vector<value_type> output( data_size );
	const auto result = mclo::radix_sort( source.begin(), source.end(), output.begin(), key_extractor{} );

	auto less = []( const value_type& lhs, const value_type& rhs ) {
		return std::invoke( key_extractor{}, lhs ) < std::invoke( key_extractor{}, rhs );
	};
	std::stable_sort( expected.begin(), expected.end(), less );
	const auto& actual = result == mclo::radix_sort_result::in_output ? output : source;
	CHECK( actual == expected );
}

TEST_CASE( "empty range, counting_sort, leaves output empty", "[algorithm][radix_sort]" )
{
	std::vector<std::uint8_t> source;
	std::vector<std::uint8_t> output;

	mclo::counting_sort( source.begin(), source.end(), output.begin() );

	CHECK( output.empty() );
}

TEST_CASE( "single-element range, counting_sort, writes element to output", "[algorithm][radix_sort]" )
{
	std::vector<std::uint8_t> source{ 77 };
	std::vector<std::uint8_t> output( 1 );

	mclo::counting_sort( source.begin(), source.end(), output.begin() );

	CHECK( output[ 0 ] == 77 );
}

TEST_CASE( "empty range, radix_sort, returns in_source", "[algorithm][radix_sort]" )
{
	std::vector<std::uint32_t> source;
	std::vector<std::uint32_t> output;

	const auto result = mclo::radix_sort( source.begin(), source.end(), output.begin() );

	CHECK( result == mclo::radix_sort_result::in_source );
}

TEST_CASE( "single-element range, radix_sort, returns in_source unchanged", "[algorithm][radix_sort]" )
{
	std::vector<std::uint32_t> source{ 12345 };
	std::vector<std::uint32_t> output( 1, 0 );

	const auto result = mclo::radix_sort( source.begin(), source.end(), output.begin() );

	CHECK( result == mclo::radix_sort_result::in_source );
	CHECK( source[ 0 ] == 12345 );
}

TEST_CASE( "duplicate multi-byte keys, radix_sort, preserves relative order", "[algorithm][radix_sort]" )
{
	std::vector<keyed_value<std::uint32_t>> source;
	for ( std::uint32_t i = 0; i < 64; ++i )
	{
		source.push_back( { ( i % 4 ) * 0x01010101u, i } );
	}
	std::vector<keyed_value<std::uint32_t>> expected = source;
	std::vector<keyed_value<std::uint32_t>> output( source.size() );

	const auto result = mclo::radix_sort( source.begin(), source.end(), output.begin(), extract_key{} );

	std::stable_sort( expected.begin(), expected.end(), []( const auto& a, const auto& b ) { return a.key < b.key; } );
	const auto& actual = result == mclo::radix_sort_result::in_output ? output : source;
	CHECK( actual == expected );
}

TEST_CASE(
	"all equal uint64_t elements, radix_sort, skips all passes and returns in_source", "[algorithm][radix_sort]"
)
{
	std::vector<std::uint64_t> source( 32, 0x123456789ABCDEF0ull );
	std::vector<std::uint64_t> output( 32, 0 );

	const auto result = mclo::radix_sort( source.begin(), source.end(), output.begin() );

	CHECK( result == mclo::radix_sort_result::in_source );
	CHECK( source == std::vector<std::uint64_t>( 32, 0x123456789ABCDEF0ull ) );
}

TEST_CASE(
	"uint64_t range with one varying byte, radix_sort, skips constant passes and returns in_output",
	"[algorithm][radix_sort]"
)
{
	std::vector<std::uint64_t> source{ 0xABCD05, 0xABCD01, 0xABCDFF, 0xABCD02 };
	std::vector<std::uint64_t> output( source.size(), 0 );

	const auto result = mclo::radix_sort( source.begin(), source.end(), output.begin() );

	CHECK( result == mclo::radix_sort_result::in_output );
	CHECK( output == std::vector<std::uint64_t>{ 0xABCD01, 0xABCD02, 0xABCD05, 0xABCDFF } );
}

TEST_CASE( "extreme int64_t values, radix_sort, orders min to max", "[algorithm][radix_sort]" )
{
	std::vector<std::int64_t> source{
		0,
		std::numeric_limits<std::int64_t>::max(),
		-1,
		std::numeric_limits<std::int64_t>::min(),
		1,
	};
	std::vector<std::int64_t> expected = source;
	std::vector<std::int64_t> output( source.size() );

	const auto result = mclo::radix_sort( source.begin(), source.end(), output.begin() );

	std::sort( expected.begin(), expected.end() );
	const auto& actual = result == mclo::radix_sort_result::in_output ? output : source;
	CHECK( actual == expected );
}

TEST_CASE( "float special values, radix_sort, orders according to IEEE-754 total order", "[algorithm][radix_sort]" )
{
	constexpr float inf = std::numeric_limits<float>::infinity();
	constexpr float denorm = std::numeric_limits<float>::denorm_min();
	std::vector<float> source{ inf, +0.0f, -denorm, -inf, -0.0f, denorm, -1.0f, 1.0f };
	std::vector<float> output( source.size() );

	const auto result = mclo::radix_sort( source.begin(), source.end(), output.begin() );

	const auto& actual = result == mclo::radix_sort_result::in_output ? output : source;
	REQUIRE( actual.size() == 8 );
	CHECK( actual[ 0 ] == -inf );
	CHECK( actual[ 1 ] == -1.0f );
	CHECK( actual[ 2 ] == -denorm );
	CHECK( actual[ 3 ] == 0.0f );
	CHECK( std::signbit( actual[ 3 ] ) ); // -0.0 before +0.0
	CHECK( actual[ 4 ] == 0.0f );
	CHECK_FALSE( std::signbit( actual[ 4 ] ) );
	CHECK( actual[ 5 ] == denorm );
	CHECK( actual[ 6 ] == 1.0f );
	CHECK( actual[ 7 ] == inf );
}

TEST_CASE( "move-only elements, radix_sort, sorts without copying", "[algorithm][radix_sort]" )
{
	struct item
	{
		std::int32_t key{};
		std::unique_ptr<int> payload;
	};

	std::vector<item> source;
	source.push_back( { 10, std::make_unique<int>( 1 ) } );
	source.push_back( { -5, std::make_unique<int>( 2 ) } );
	source.push_back( { 10, std::make_unique<int>( 3 ) } );
	source.push_back( { -5, std::make_unique<int>( 4 ) } );
	std::vector<item> output( source.size() );

	const auto result = mclo::radix_sort( source.begin(), source.end(), output.begin(), &item::key );

	const auto& actual = result == mclo::radix_sort_result::in_output ? output : source;
	REQUIRE( actual.size() == 4 );
	CHECK( actual[ 0 ].key == -5 );
	CHECK( *actual[ 0 ].payload == 2 );
	CHECK( actual[ 1 ].key == -5 );
	CHECK( *actual[ 1 ].payload == 4 );
	CHECK( actual[ 2 ].key == 10 );
	CHECK( *actual[ 2 ].payload == 1 );
	CHECK( actual[ 3 ].key == 10 );
	CHECK( *actual[ 3 ].payload == 3 );
}

TEST_CASE( "sized sentinel differing from iterator, radix_sort, sorts range", "[algorithm][radix_sort]" )
{
	std::array<std::uint16_t, 4> source{ 500, 10, 3000, 20 };
	std::array<std::uint16_t, 4> output{};

	const auto result = mclo::radix_sort(
		source.data(), sized_ptr_sentinel<std::uint16_t>{ source.data() + source.size() }, output.data()
	);

	const auto& actual = result == mclo::radix_sort_result::in_output ? output : source;
	CHECK( actual == std::array<std::uint16_t, 4>{ 10, 20, 500, 3000 } );
}

TEST_CASE(
	"ref-qualified extractor, radix_sort, selects key width from the lvalue overload", "[algorithm][radix_sort]"
)
{
	std::array<std::uint32_t, 2> source{ 256, 0 };
	std::array<std::uint32_t, 2> output{};

	const auto result = mclo::radix_sort( source, output, ref_qualified_key{} );

	CHECK( result == mclo::radix_sort_result::in_output );
	CHECK( output == std::array<std::uint32_t, 2>{ 0, 256 } );
}

TEST_CASE( "throwing sentinel copy, counting_sort and radix_sort, propagate the exception", "[algorithm][radix_sort]" )
{
	std::uint8_t source[]{ 2, 1 };
	std::uint8_t output[ 2 ]{};

	CHECK_THROWS_AS( mclo::counting_sort( source, throwing_copy_sentinel{ source + 2 }, output ), int );
	CHECK_THROWS_AS( ( void )mclo::radix_sort( source, throwing_copy_sentinel{ source + 2 }, output ), int );
}

TEST_CASE(
	"throwing sentinel comparison conversion, counting_sort and radix_sort, propagate the exception",
	"[algorithm][radix_sort]"
)
{
	std::uint8_t source[]{ 2, 1 };
	std::uint8_t output[ 2 ]{};
	const throwing_conversion_sentinel last{ { source + 2 } };

	CHECK_THROWS_AS( mclo::counting_sort( source, last, output ), int );
	CHECK_THROWS_AS( ( void )mclo::radix_sort( source, last, output ), int );
}

TEST_CASE(
	"sized range with unsized sentinel, counting_sort and radix_sort, use stored size", "[algorithm][radix_sort]"
)
{
	struct sentinel
	{
		std::uint8_t* end;
		bool operator==( std::uint8_t* ptr ) const noexcept
		{
			return ptr == end;
		}
	};
	std::uint8_t data[]{ 3, 1, 2 };
	std::ranges::subrange source( std::begin( data ), sentinel{ std::end( data ) }, 3 );
	std::array<std::uint8_t, 3> output{};

	SECTION( "counting_sort" )
	{
		mclo::counting_sort( source, output );
	}
	SECTION( "radix_sort" )
	{
		CHECK( mclo::radix_sort( source, output ) == mclo::radix_sort_result::in_output );
	}

	CHECK( output == std::array<std::uint8_t, 3>{ 1, 2, 3 } );
}

TEST_CASE( "constexpr arrays, counting_sort and radix_sort, evaluate at compile time", "[algorithm][radix_sort]" )
{
	static constexpr auto radix_out = constexpr_radix_sorted();
	static constexpr auto counting_out = constexpr_counting_sorted();

	STATIC_CHECK( radix_out == std::array<std::int32_t, 5>{ -1000, -50, 0, 42, 1000 } );
	STATIC_CHECK( counting_out == std::array<std::uint8_t, 5>{ 0, 3, 42, 200, 255 } );
}

TEST_CASE( "byte array, counting_sort range overload, writes sorted values to destination", "[algorithm][radix_sort]" )
{
	std::array<std::uint8_t, 5> source{ 100, 5, 250, 0, 42 };
	std::array<std::uint8_t, 5> output{};

	mclo::counting_sort( source, output );

	CHECK( output == std::array<std::uint8_t, 5>{ 0, 5, 42, 100, 250 } );
}

TEST_CASE( "keyed vector, radix_sort range overload with key extractor, stably sorts range", "[algorithm][radix_sort]" )
{
	std::vector<keyed_value<std::int32_t>> source{
		{ 500, 1 },
		{ -100, 2 },
		{ 500, 3 },
		{ 0, 4 },
	};
	std::vector<keyed_value<std::int32_t>> output( source.size() );

	const auto result = mclo::radix_sort( source, output, extract_key{} );

	const auto& actual = result == mclo::radix_sort_result::in_output ? output : source;
	CHECK( actual == std::vector<keyed_value<std::int32_t>>{ { -100, 2 }, { 0, 4 }, { 500, 1 }, { 500, 3 } } );
}
