#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_all.hpp>

#include "mclo/meta/type_list.hpp"
#include "mclo/random/random_generator.hpp"
#include "mclo/random/xoshiro256plusplus.hpp"

#include <array>
#include <numeric>

using namespace Catch::Matchers;

namespace
{
	using test_random_generator = mclo::random_generator<mclo::xoshiro256plusplus>;

	constexpr std::uint64_t test_seed = 1234567;

	using test_types = mclo::meta::type_list<
		std::int8_t,
		std::int16_t,
		std::int32_t,
		std::int64_t,
		std::uint8_t,
		std::uint16_t,
		std::uint32_t,
		std::uint64_t,
		float,
		double>;

	template <auto min, auto max>
	auto in_range()
	{
		using type = std::common_type_t<decltype( min ), decltype( max )>;
		return Predicate<type>( []( const type i ) { return i >= min && i <= max; } );
	}
}

TEMPLATE_LIST_TEST_CASE( "random_generator uniform", "[random]", test_types )
{
	static constexpr TestType min( 0 );
	static constexpr TestType max( 100 );
	test_random_generator rng( test_seed );
	std::size_t count = 10;
	while ( count-- )
	{
		CHECK_THAT( rng.uniform( min, max ), ( in_range<min, max>() ) );
	}
}

TEST_CASE( "random_generator generate", "[random]" )
{
	test_random_generator rng( test_seed );
	std::array<int, 10> arr;
	rng.generate( std::uniform_int_distribution<int>( 0, 100 ), arr );
	CHECK_THAT( arr, AllMatch( in_range<0, 100>() ) );
}

TEST_CASE( "random_generator generate default", "[random]" )
{
	test_random_generator rng( test_seed );
	std::array<int, 10> arr;
	rng.generate( arr );
	CHECK_THAT( arr, AllMatch( in_range<0, INT_MAX>() ) );
}

TEST_CASE( "random_generator generate real", "[random]" )
{
	test_random_generator rng( test_seed );
	std::array<float, 10> arr;
	rng.generate( std::uniform_real_distribution<float>( 0, 100 ), arr );
	CHECK_THAT( arr, AllMatch( in_range<0.0, 100.0>() ) );
}

TEST_CASE( "random_generator generate default real", "[random]" )
{
	test_random_generator rng( test_seed );
	std::array<float, 10> arr;
	rng.generate( arr );
	CHECK_THAT( arr, AllMatch( in_range<0, 1.0f>() ) );
}

TEST_CASE( "random_generator pick_it", "[random]" )
{
	test_random_generator rng( test_seed );
	std::array<int, 10> arr;
	std::iota( arr.begin(), arr.end(), 0 );
	const auto it = rng.pick_it( arr );
	REQUIRE( it != arr.end() );
	CHECK_THAT( arr, Contains( *it ) );
}

TEST_CASE( "random_generator pick_it empty", "[random]" )
{
	test_random_generator rng( test_seed );
	std::array<int, 0> arr{};
	const auto it = rng.pick_it( arr );
	CHECK( it == arr.end() );
}

TEST_CASE( "random_generator pick", "[random]" )
{
	test_random_generator rng( test_seed );
	std::array<int, 10> arr;
	std::iota( arr.begin(), arr.end(), 0 );
	const int& val = rng.pick( arr );
	CHECK_THAT( arr, Contains( val ) );
}

TEST_CASE( "random_generator chance", "[random]" )
{
	test_random_generator rng( test_seed );
	CHECK_FALSE( rng.chance( 0, 0 ) );
	CHECK_FALSE( rng.chance( 0, 1 ) );
	CHECK_FALSE( rng.chance( 1, 0 ) );

	CHECK( rng.chance( 1, 1 ) );
	CHECK( rng.chance( 1, 2 ) );
	CHECK( rng.chance( 2, 1 ) );

	CHECK_FALSE( rng.chance( 1, 6 ) );
}

TEST_CASE( "random_generator chance_one_in", "[random]" )
{
	test_random_generator rng( test_seed );
	CHECK( rng.chance_one_in( 6 ) );
}

TEST_CASE( "random_generator coin_toss", "[random]" )
{
	test_random_generator rng( test_seed );
	CHECK( rng.coin_toss() );
}

TEST_CASE( "random_generator percent_chance", "[random]" )
{
	test_random_generator rng( test_seed );
	CHECK( rng.percent_chance( 1.0f ) );
	CHECK_FALSE( rng.percent_chance( 0.0f ) );
	CHECK_FALSE( rng.percent_chance( 0.5f ) );
}

TEST_CASE( "random_generator, chance and chance_one_in with non-int integer types, compile and evaluate", "[random]" )
{
	test_random_generator rng( test_seed );

	CHECK( rng.chance_one_in( std::size_t( 1 ) ) );
	CHECK_FALSE( rng.chance_one_in( std::size_t( 0 ) ) );
	CHECK( rng.chance( std::uint16_t( 3 ), std::uint16_t( 3 ) ) );
	CHECK_FALSE( rng.chance( std::uint16_t( 0 ), std::uint16_t( 5 ) ) );
	CHECK( rng.chance( std::uint8_t( 2 ), std::uint8_t( 2 ) ) );
}

TEST_CASE( "random_generator, generate default with uint8_t range, fills valid byte range", "[random]" )
{
	test_random_generator rng( test_seed );
	std::array<std::uint8_t, 16> bytes{};

	rng.generate( bytes );

	CHECK_THAT( bytes, AnyMatch( Predicate<std::uint8_t>( []( std::uint8_t v ) { return v != 0; } ) ) );
}

TEST_CASE( "random_generator, pick_it on non-borrowed rvalue range, returns dangling", "[random]" )
{
	test_random_generator rng( test_seed );

	const auto it = rng.pick_it( std::vector<int>{ 1, 2, 3 } );

	static_assert( std::same_as<decltype( it ), const std::ranges::dangling> );
}
