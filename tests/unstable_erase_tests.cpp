#include <catch2/catch_test_macros.hpp>

#include "mclo/algorithm/unstable_erase.hpp"

#include <array>
#include <forward_list>
#include <list>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace
{
	struct no_self_move
	{
		int value{};
		bool* self_moved = nullptr;

		no_self_move( int v, bool* flag = nullptr ) noexcept
			: value( v )
			, self_moved( flag )
		{
		}

		no_self_move( const no_self_move& ) = default;
		no_self_move( no_self_move&& ) noexcept = default;
		no_self_move& operator=( const no_self_move& ) = default;

		no_self_move& operator=( no_self_move&& other ) noexcept
		{
			if ( this == &other && self_moved )
			{
				*self_moved = true;
			}
			value = other.value;
			self_moved = other.self_moved;
			return *this;
		}

		bool operator==( const int rhs ) const noexcept
		{
			return value == rhs;
		}
	};

	struct flagged_item
	{
		int id{};
		bool dead = false;
	};

	template <typename Container>
	concept can_unstable_erase_at = requires( Container& c ) { mclo::unstable_erase_at( c, c.begin() ); };

	template <typename Predicate>
	concept can_unstable_erase_if =
		requires( std::vector<int>& c, Predicate pred ) { mclo::unstable_erase_if( c, std::move( pred ) ); };

	static_assert(
		!can_unstable_erase_if<decltype( [ p = std::make_unique<int>( 1 ) ]( int n ) { return n == *p; } )>
	);

	static_assert( can_unstable_erase_at<std::vector<int>> );
	static_assert( can_unstable_erase_at<std::string> );
	static_assert( !can_unstable_erase_at<const std::vector<int>> );
	static_assert( !can_unstable_erase_at<std::array<int, 4>> );
	static_assert( !can_unstable_erase_at<std::forward_list<int>> );

	constexpr bool test_constexpr_unstable_erase()
	{
		std::vector<int> values{ 10, 20, 30, 40 };
		if ( !mclo::unstable_erase( values, 20 ) )
		{
			return false;
		}
		if ( values != std::vector<int>{ 10, 40, 30 } )
		{
			return false;
		}
		if ( mclo::unstable_erase( values, 99 ) )
		{
			return false;
		}
		if ( !mclo::unstable_erase_if( values, []( int v ) { return v == 30; } ) )
		{
			return false;
		}
		return values == std::vector<int>{ 10, 40 };
	}
}

TEST_CASE(
	"vector with elements, unstable_erase_at, moves last element into erased slot and returns next iterator",
	"[algorithm][unstable_erase]"
)
{
	std::vector<int> values{ 1, 2, 3, 4 };

	SECTION( "erase first moves last to front and returns front iterator" )
	{
		const auto next = mclo::unstable_erase_at( values, values.begin() );

		CHECK( values == std::vector<int>{ 4, 2, 3 } );
		CHECK( next == values.begin() );
		CHECK( *next == 4 );
	}

	SECTION( "erase middle moves last to middle and returns that position" )
	{
		const auto next = mclo::unstable_erase_at( values, values.begin() + 1 );

		CHECK( values == std::vector<int>{ 1, 4, 3 } );
		CHECK( next == values.begin() + 1 );
		CHECK( *next == 4 );
	}

	SECTION( "erase last pops back and returns end" )
	{
		const auto next = mclo::unstable_erase_at( values, values.end() - 1 );

		CHECK( values == std::vector<int>{ 1, 2, 3 } );
		CHECK( next == values.end() );
	}
}

TEST_CASE(
	"vector with even and odd values, unstable_erase_at while iterating, removes all matching elements",
	"[algorithm][unstable_erase]"
)
{
	std::vector<int> numbers{ 2, 1, 4, 3, 6, 5, 8 };

	for ( auto it = numbers.begin(); it != numbers.end(); )
	{
		if ( *it % 2 == 0 )
		{
			it = mclo::unstable_erase_at( numbers, it );
		}
		else
		{
			++it;
		}
	}

	CHECK( numbers.size() == 3 );
	CHECK( std::ranges::all_of( numbers, []( int v ) { return v % 2 != 0; } ) );
}

TEST_CASE( "erasing last or sole element, unstable_erase_at, does not self-move-assign", "[algorithm][unstable_erase]" )
{
	bool self_moved = false;
	std::vector<no_self_move> values;
	values.emplace_back( 42, &self_moved );

	mclo::unstable_erase_at( values, values.begin() );

	CHECK( values.empty() );
	CHECK_FALSE( self_moved );
}

TEST_CASE( "pop_back relocates elements, unstable_erase_at, returns the new position", "[algorithm][unstable_erase]" )
{
	struct relocating_container
	{
		std::array<int, 3> original{ 1, 2, 3 };
		std::array<int, 2> relocated{};
		int* first = original.data();
		int* last = first + original.size();

		int* begin()
		{
			return first;
		}
		int* end()
		{
			return last;
		}
		void pop_back()
		{
			std::ranges::copy_n( first, relocated.size(), relocated.begin() );
			first = relocated.data();
			last = first + relocated.size();
		}
	} values;

	const auto next = mclo::unstable_erase_at( values, values.begin() + 1 );

	CHECK( next == values.begin() + 1 );
	CHECK( values.relocated == std::array{ 1, 3 } );
}

TEST_CASE( "bidirectional list, unstable_erase_at, returns the moved element", "[algorithm][unstable_erase]" )
{
	std::list<int> values{ 1, 2, 3 };

	const auto next = mclo::unstable_erase_at( values, std::ranges::next( values.begin() ) );

	CHECK( next == std::ranges::prev( values.end() ) );
	CHECK( values == std::list<int>{ 1, 3 } );
}

TEST_CASE( "empty vector, unstable_erase, returns false", "[algorithm][unstable_erase]" )
{
	std::vector<int> values;

	const bool erased = mclo::unstable_erase( values, 1 );

	CHECK_FALSE( erased );
	CHECK( values.empty() );
}

TEST_CASE(
	"vector without value, unstable_erase, returns false and leaves elements unchanged", "[algorithm][unstable_erase]"
)
{
	std::vector<int> values{ 1, 2, 3 };

	const bool erased = mclo::unstable_erase( values, 99 );

	CHECK_FALSE( erased );
	CHECK( values == std::vector<int>{ 1, 2, 3 } );
}

TEST_CASE( "vector with duplicates, unstable_erase, erases only first occurrence", "[algorithm][unstable_erase]" )
{
	std::vector<int> values{ 1, 2, 3, 2, 5 };

	const bool erased = mclo::unstable_erase( values, 2 );

	CHECK( erased );
	CHECK( values == std::vector<int>{ 1, 5, 3, 2 } );
}

TEST_CASE(
	"vector of pairs, unstable_erase with braced-init-list, erases matching pair", "[algorithm][unstable_erase]"
)
{
	std::vector<std::pair<int, int>> values{ { 1, 2 }, { 3, 4 }, { 5, 6 } };

	const bool erased = mclo::unstable_erase( values, { 3, 4 } );

	CHECK( erased );
	CHECK( values == std::vector<std::pair<int, int>>{ { 1, 2 }, { 5, 6 } } );
}

TEST_CASE(
	"vector with heterogeneous equality, unstable_erase, erases matching element", "[algorithm][unstable_erase]"
)
{
	std::vector<no_self_move> values;
	values.emplace_back( 10 );
	values.emplace_back( 20 );
	values.emplace_back( 30 );

	const bool erased = mclo::unstable_erase( values, 10 );

	CHECK( erased );
	REQUIRE( values.size() == 2 );
	CHECK( values[ 0 ].value == 30 );
	CHECK( values[ 1 ].value == 20 );
}

TEST_CASE( "vector with no matching element, unstable_erase_if, returns false", "[algorithm][unstable_erase]" )
{
	std::vector<int> values{ 1, 3, 5 };

	const bool erased = mclo::unstable_erase_if( values, []( int v ) { return v % 2 == 0; } );

	CHECK_FALSE( erased );
	CHECK( values == std::vector<int>{ 1, 3, 5 } );
}

TEST_CASE( "vector with multiple matches, unstable_erase_if, erases only first match", "[algorithm][unstable_erase]" )
{
	std::vector<int> values{ 1, 2, 4, 5 };

	const bool erased = mclo::unstable_erase_if( values, []( int v ) { return v % 2 == 0; } );

	CHECK( erased );
	CHECK( values == std::vector<int>{ 1, 5, 4 } );
}

TEST_CASE(
	"vector of structs, unstable_erase_if with pointer-to-member, erases matching element",
	"[algorithm][unstable_erase]"
)
{
	std::vector<flagged_item> values{ { 1, false }, { 2, true }, { 3, false } };

	const bool erased = mclo::unstable_erase_if( values, &flagged_item::dead );

	CHECK( erased );
	REQUIRE( values.size() == 2 );
	CHECK( values[ 0 ].id == 1 );
	CHECK( values[ 1 ].id == 3 );
}

TEST_CASE(
	"vector of move-only elements, unstable_erase_if, moves back element into erased slot",
	"[algorithm][unstable_erase]"
)
{
	std::vector<std::unique_ptr<int>> values;
	values.push_back( std::make_unique<int>( 1 ) );
	values.push_back( std::make_unique<int>( 2 ) );
	values.push_back( std::make_unique<int>( 3 ) );

	const bool erased = mclo::unstable_erase_if( values, []( const auto& ptr ) { return *ptr == 1; } );

	CHECK( erased );
	REQUIRE( values.size() == 2 );
	CHECK( *values[ 0 ] == 3 );
	CHECK( *values[ 1 ] == 2 );
}

TEST_CASE( "constexpr vector, unstable_erase functions, evaluate at compile time", "[algorithm][unstable_erase]" )
{
	STATIC_CHECK( test_constexpr_unstable_erase() );
}
