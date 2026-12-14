#include <catch2/catch_test_macros.hpp>

#include "mclo/enum/enum_map.hpp"

#include <array>
#include <cstdint>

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
	struct non_default
	{
		int value;
		explicit non_default( int x ) noexcept
			: value( x )
		{
		}
	};
	mclo::enum_map<test_enum, non_default> map{ 1, 2, 3, 4 };

	mclo::enum_map<test_enum, non_default> copy( map );

	CHECK( copy[ test_enum::third ].value == 3 );
}

TEST_CASE( "enum_map, construct from pure single-pass input iterator, consumes range once", "[enum_map]" )
{
	struct single_pass_it
	{
		using difference_type = std::ptrdiff_t;
		using value_type = int;
		int* current = nullptr;
		int operator*() const noexcept
		{
			return *current;
		}
		single_pass_it& operator++() noexcept
		{
			++current;
			return *this;
		}
		void operator++( int ) noexcept
		{
			++current;
		}
		bool operator==( const single_pass_it& other ) const noexcept
		{
			return current == other.current;
		}
	};
	static_assert( std::input_iterator<single_pass_it> && !std::forward_iterator<single_pass_it> );
	std::array<int, 4> source{ 10, 20, 30, 40 };

	const mclo::enum_map<test_enum, int> map(
		single_pass_it{ source.data() }, single_pass_it{ source.data() + source.size() }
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
