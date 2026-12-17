#include <catch2/catch_test_macros.hpp>

#include "test_iterators.hpp"
#include "test_types.hpp"

#include "mclo/enum/enum_map.hpp"

#include <any>
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>

namespace
{
	enum class test_enum
	{
		first,
		second,
		third,
		fourth,
		enum_size,
	};

	static_assert( std::ranges::random_access_range<mclo::enum_map<test_enum, int>> );
	static_assert( std::same_as<mclo::enum_map<test_enum, int>::iterator::iterator_category, std::input_iterator_tag> );

	struct copy_assign_only
	{
		int m_value = 0;

		copy_assign_only() = default;
		copy_assign_only( const copy_assign_only& ) = default;
		copy_assign_only& operator=( const copy_assign_only& ) = default;
		copy_assign_only& operator=( copy_assign_only&& ) = delete;
	};

	struct swap_counter
	{
		int m_count = 0;

		friend void swap( swap_counter& lhs, swap_counter& rhs ) noexcept
		{
			++lhs.m_count;
			++rhs.m_count;
		}
	};

	using move_only_map = mclo::enum_map<test_enum, std::unique_ptr<int>>;
	static_assert( !std::is_constructible_v<move_only_map, std::initializer_list<move_only_map::pair_type>> );
	static_assert( !std::is_constructible_v<move_only_map, std::span<std::unique_ptr<int>>> );
	static_assert( !std::is_constructible_v<mclo::enum_map<test_enum, const int>, std::array<int, 4>&> );
	static_assert(
		!std::is_constructible_v<mclo::enum_map<test_enum, bool, test_enum::third>, std::ranges::subrange<std::string*>>
	);
}

TEST_CASE( "enum_map default constructor", "[enum_map]" )
{
	const mclo::enum_map<test_enum, int> map;
	CHECK( map.size() == 4 );
	CHECK( map.front() == 0 );
	CHECK( map.back() == 0 );

	std::size_t count = 0;
	for ( const auto& [ key, value ] : map )
	{
		CHECK( value == 0 );
		CHECK( static_cast<test_enum>( count ) == key );
		++count;
	}
}

TEST_CASE( "enum_map copy constructor", "[enum_map]" )
{
	const mclo::enum_map<test_enum, int> map{ 1, 2, 3, 4 };

	const mclo::enum_map<test_enum, int> copy{ map };

	CHECK( map == copy );
}

TEST_CASE( "single-key enum_map of any, copy non-const lvalue, copies the mapped value", "[enum_map]" )
{
	using map_type = mclo::enum_map<test_enum, std::any, test_enum::second>;
	map_type original( 42 );

	const map_type copy( original );

	CHECK( std::any_cast<int>( copy.front() ) == 42 );
}

TEST_CASE( "enum_map of any, construct from pairs convertible to any, prefer keyed assignment", "[enum_map]" )
{
	using map_type = mclo::enum_map<test_enum, std::any>;
	const std::array pairs{ std::pair{ test_enum::third, 42 } };

	const map_type from_range( pairs );
	const map_type from_list{ { test_enum::second, 7 } };

	CHECK_FALSE( from_range.front().has_value() );
	CHECK( std::any_cast<int>( from_range[ test_enum::third ] ) == 42 );
	CHECK( std::any_cast<int>( from_list[ test_enum::second ] ) == 7 );
}

TEST_CASE( "enum_map fill constructor", "[enum_map]" )
{
	const mclo::enum_map<test_enum, int> map{ 4 };
	CHECK( map.size() == 4 );
	CHECK( map.front() == 4 );
	CHECK( map.back() == 4 );

	for ( const int& value : map.as_span() )
	{
		CHECK( value == 4 );
	}
}

TEST_CASE( "range-valued enum_map, construct from one path, fills every key with the complete path", "[enum_map]" )
{
	using map_type = mclo::enum_map<test_enum, std::filesystem::path>;
	auto path = std::filesystem::path( "foo" ) / "bar";

	const map_type from_lvalue( path );
	const map_type from_rvalue( std::filesystem::path{ path } );

	for ( const auto key : { test_enum::first, test_enum::second, test_enum::third, test_enum::fourth } )
	{
		CHECK( from_lvalue[ key ] == path );
		CHECK( from_rvalue[ key ] == path );
	}
}

TEST_CASE( "enum_map variadic value initializer list constructor", "[enum_map]" )
{
	const mclo::enum_map<test_enum, int> map{ 1, 2, 3, 4 };
	CHECK( map.size() == 4 );
	CHECK( map.front() == 1 );
	CHECK( map.back() == 4 );

	int index = 1;
	for ( const int& value : map.as_span() )
	{
		CHECK( value == index );
		++index;
	}
}

TEST_CASE( "enum_map range constructor", "[enum_map]" )
{
	constexpr std::array<std::pair<test_enum, int>, 6> data{ {
		{ test_enum::first, 8 },
		{ test_enum::fourth, 4 },
		{ test_enum::first, -9 },
		{ test_enum::third, 3 },
		{ test_enum::first, 1 },
		{ test_enum::second, 2 },
	} };
	const mclo::enum_map<test_enum, int> map{ data };
	CHECK( map.size() == 4 );
	CHECK( map.front() == 1 );
	CHECK( map.back() == 4 );

	int index = 1;
	for ( const int& value : map.as_span() )
	{
		CHECK( value == index );
		++index;
	}
}

TEST_CASE( "enum_map init list constructor", "[enum_map]" )
{
	const mclo::enum_map<test_enum, int> map{
		{ test_enum::first, 8 },
		{ test_enum::fourth, 4 },
		{ test_enum::first, -9 },
		{ test_enum::third, 3 },
		{ test_enum::first, 1 },
		{ test_enum::second, 2 },
	};
	CHECK( map.size() == 4 );
	CHECK( map.front() == 1 );
	CHECK( map.back() == 4 );

	int index = 1;
	for ( const int& value : map.as_span() )
	{
		CHECK( value == index );
		++index;
	}
}

TEST_CASE( "enum_map iterate", "[enum_map]" )
{
	mclo::enum_map<test_enum, int> map;

	int count = 0;
	for ( auto [ index, value ] : map )
	{
		CHECK( value == 0 );
		CHECK( static_cast<test_enum>( count ) == index );
		value = count + 10;
		++count;
	}

	count = 0;
	for ( const auto [ index, value ] : map )
	{
		CHECK( value == static_cast<int>( index ) + 10 );
		CHECK( static_cast<test_enum>( count ) == index );
		++count;
	}
}

TEST_CASE( "enum_map fill", "[enum_map]" )
{
	mclo::enum_map<test_enum, int> map;
	CHECK( map.size() == 4 );
	CHECK( map.front() == 0 );
	CHECK( map.back() == 0 );

	map.fill( 8 );

	CHECK( map.front() == 8 );
	CHECK( map.back() == 8 );

	for ( const int& value : map.as_span() )
	{
		CHECK( value == 8 );
	}
}

TEST_CASE( "enum_map index with key", "[enum_map]" )
{
	mclo::enum_map<test_enum, int> map;
	map[ test_enum::first ] = 8;
	map[ test_enum::third ] = 42;

	CHECK( map.front() == 8 );
	CHECK( map.back() == 0 );

	const auto& const_map = std::as_const( map );
	CHECK( const_map[ test_enum::first ] == 8 );
	CHECK( const_map[ test_enum::third ] == 42 );
}

TEST_CASE( "enum_map index directly", "[enum_map]" )
{
	mclo::enum_map<test_enum, int> map;
	map.index_direct( 0 ) = 8;
	map.index_direct( 2 ) = 42;

	CHECK( map.front() == 8 );
	CHECK( map.back() == 0 );

	const auto& const_map = std::as_const( map );
	CHECK( const_map.index_direct( 0 ) == 8 );
	CHECK( const_map.index_direct( 2 ) == 42 );

	CHECK( const_map[ test_enum::first ] == 8 );
	CHECK( const_map[ test_enum::third ] == 42 );
}

TEST_CASE( "enum_map narrowing conversions", "[enum_map]" )
{
	const mclo::enum_map<test_enum, std::uint8_t> map{ 1, 2, 3, 4 };
	CHECK( map.size() == 4 );
}

TEST_CASE( "enum_map of strings, variadic construct from string literals, supports at and data", "[enum_map]" )
{
	const mclo::enum_map<test_enum, std::string> map{ "one", "two", "three", "four" };

	CHECK( map[ test_enum::first ] == "one" );
	CHECK( map.at( test_enum::fourth ) == "four" );
	CHECK_FALSE( map.empty() );
	CHECK( map.data() == &map.front() );
	CHECK_THROWS_AS( ( void )map.at( test_enum::enum_size ), std::out_of_range );
}

TEST_CASE( "non-const enum_map, direct copy construct, selects copy constructor over range constructor", "[enum_map]" )
{
	mclo::enum_map<test_enum, test::non_default_constructible> map{ 1, 2, 3, 4 };

	mclo::enum_map<test_enum, test::non_default_constructible> copy( map );

	CHECK( copy[ test_enum::third ].m_value == 3 );
}

TEST_CASE( "enum_map, construct from pure single-pass input iterator, consumes range once", "[enum_map]" )
{
	std::array<int, 4> source{ 10, 20, 30, 40 };

	const mclo::enum_map<test_enum, int> map(
		test::input_iterator<int>{ source.data() }, test::input_iterator<int>{ source.data() + source.size() }
	);

	CHECK( map[ test_enum::first ] == 10 );
	CHECK( map[ test_enum::fourth ] == 40 );
}

TEST_CASE( "enum_map iterator, convert to const_iterator, compares equal and computes distance", "[enum_map]" )
{
	static constexpr mclo::enum_map<test_enum, int>::const_iterator default_it{};
	STATIC_CHECK( default_it == default_it );

	mclo::enum_map<test_enum, int> map{ 1, 2, 3, 4 };

	const mclo::enum_map<test_enum, int>::const_iterator cit = map.begin();

	CHECK( cit == map.begin() );
	CHECK( map.end() - cit == 4 );
}

TEST_CASE( "temporary spans, construct enum_map from values and pairs, preserve source strings", "[enum_map]" )
{
	std::array<std::string, 1> values{ "first" };
	std::array pairs{ std::pair{ test_enum::third, std::string( "third" ) } };

	const mclo::enum_map<test_enum, std::string> positional( std::span{ values } );
	const mclo::enum_map<test_enum, std::string> keyed( std::span{ pairs } );

	CHECK( positional.front() == "first" );
	CHECK( values.front() == "first" );
	CHECK( keyed[ test_enum::third ] == "third" );
	CHECK( pairs.front().second == "third" );
}

TEST_CASE(
	"move-only elements, construct enum_map from rvalue containers and a prvalue view, transfer values", "[enum_map]"
)
{
	std::array values{ std::make_unique<int>( 42 ) };
	std::array pairs{ std::pair{ test_enum::second, std::make_unique<int>( 7 ) } };
	auto view = std::views::iota( 0, 4 ) | std::views::transform( []( int i ) { return std::make_unique<int>( i ); } );

	const move_only_map positional( std::move( values ) );
	const move_only_map keyed( std::move( pairs ) );
	const move_only_map generated( view );

	REQUIRE( positional.front() );
	REQUIRE( keyed[ test_enum::second ] );
	REQUIRE( generated.back() );
	CHECK( *positional.front() == 42 );
	CHECK( *keyed[ test_enum::second ] == 7 );
	CHECK( *generated.back() == 3 );
}

TEST_CASE( "single-pass pairs with deleted move assignment, construct enum_map, assign by key", "[enum_map]" )
{
	using map_type = mclo::enum_map<test_enum, copy_assign_only>;
	map_type::pair_type pair;
	pair.first = test_enum::third;
	pair.second.m_value = 42;

	const map_type map(
		test::input_iterator<map_type::pair_type>{ &pair }, test::input_iterator<map_type::pair_type>{ &pair + 1 }
	);

	CHECK( map[ test_enum::third ].m_value == 42 );
}

TEST_CASE( "enum_map, swap with itself, skips element swaps", "[enum_map]" )
{
	mclo::enum_map<test_enum, swap_counter> map;
	mclo::enum_map<test_enum, swap_counter> other;

	swap( map, map );
	CHECK( map.front().m_count == 0 );
	swap( map, other );
	CHECK( map.front().m_count == 1 );
}
