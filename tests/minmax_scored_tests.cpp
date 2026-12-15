#include <catch2/catch_test_macros.hpp>

#include "mclo/algorithm/minmax_scored.hpp"

#include <array>
#include <forward_list>
#include <functional>
#include <iterator>
#include <memory>
#include <ranges>
#include <span>
#include <utility>
#include <vector>

namespace
{
	struct counted_identity
	{
		template <typename T>
		constexpr T&& operator()( T&& value ) const noexcept
		{
			++calls;
			return std::forward<T>( value );
		}

		std::size_t& calls;
	};

	struct copy_counted_score
	{
		int value{};
		std::size_t* copies = nullptr;

		copy_counted_score( int v, std::size_t* c ) noexcept
			: value( v )
			, copies( c )
		{
		}

		explicit copy_counted_score( const copy_counted_score& other ) noexcept
			: value( other.value )
			, copies( other.copies )
		{
			if ( copies )
			{
				++( *copies );
			}
		}

		copy_counted_score& operator=( const copy_counted_score& other ) noexcept
		{
			value = other.value;
			copies = other.copies;
			if ( copies )
			{
				++( *copies );
			}
			return *this;
		}

		copy_counted_score( copy_counted_score&& ) noexcept = default;
		copy_counted_score& operator=( copy_counted_score&& ) noexcept = default;

		bool operator<( const copy_counted_score& other ) const noexcept
		{
			return value < other.value;
		}
	};

	struct null_sentinel
	{
		bool operator==( const int* ptr ) const noexcept
		{
			return *ptr == 0;
		}
	};

	struct throwing_inequality_sentinel
	{
		const int* end;

		bool operator==( const int* ptr ) const noexcept
		{
			return ptr == end;
		}

		friend bool operator!=( const int*, throwing_inequality_sentinel )
		{
			throw 1;
		}
	};

	struct throwing_scorer
	{
		int operator()( int value ) const
		{
			return value;
		}
	};

	template <typename Scorer, typename Compare = std::less<>>
	concept can_min_scored =
		requires( const std::vector<int>& v, Scorer s, Compare c ) { mclo::min_scored( v.begin(), v.end(), s, c ); };

	static_assert( can_min_scored<std::identity> );
	static_assert( !can_min_scored<decltype( []( int ) {} )> );
	static_assert( !can_min_scored<std::identity, int> );

	static_assert( noexcept(
		mclo::min_scored( std::declval<const int*>(), std::declval<const int*>(), std::identity{}, std::less<>{} )
	) );
	static_assert( noexcept(
		mclo::max_scored( std::declval<const int*>(), std::declval<const int*>(), std::identity{}, std::less<>{} )
	) );
	static_assert( noexcept(
		mclo::minmax_scored( std::declval<const int*>(), std::declval<const int*>(), std::identity{}, std::less<>{} )
	) );
	static_assert( !noexcept(
		mclo::min_scored( std::declval<const int*>(), std::declval<const int*>(), throwing_scorer{}, std::less<>{} )
	) );
}

TEST_CASE( "empty range, min_scored, returns end", "[algorithm][minmax_scored]" )
{
	const std::vector<int> values;

	const auto min_it = mclo::min_scored( values.begin(), values.end(), std::identity{} );

	CHECK( min_it == values.end() );
}

TEST_CASE( "empty range, max_scored, returns end", "[algorithm][minmax_scored]" )
{
	const std::vector<int> values;

	const auto max_it = mclo::max_scored( values.begin(), values.end(), std::identity{} );

	CHECK( max_it == values.end() );
}

TEST_CASE( "empty range, minmax_scored, returns end pair", "[algorithm][minmax_scored]" )
{
	const std::vector<int> values;

	const auto [ min_it, max_it ] = mclo::minmax_scored( values.begin(), values.end(), std::identity{} );

	CHECK( min_it == values.end() );
	CHECK( max_it == values.end() );
}

TEST_CASE( "single element range, min/max/minmax_scored, returns that element", "[algorithm][minmax_scored]" )
{
	const std::vector<int> values{ 42 };

	const auto min_it = mclo::min_scored( values, std::identity{} );
	const auto max_it = mclo::max_scored( values, std::identity{} );
	const auto [ mm_min, mm_max ] = mclo::minmax_scored( values, std::identity{} );

	CHECK( min_it == values.begin() );
	CHECK( max_it == values.begin() );
	CHECK( mm_min == values.begin() );
	CHECK( mm_max == values.begin() );
}

TEST_CASE( "unsorted range, min_scored, finds lowest scoring", "[algorithm][minmax_scored]" )
{
	const std::vector<int> values{ 5, 3, 8, 1, 4 };

	const auto min_it = mclo::min_scored( values.begin(), values.end(), std::identity{} );

	REQUIRE( min_it != values.end() );
	CHECK( *min_it == 1 );
}

TEST_CASE( "unsorted range, max_scored, finds highest scoring", "[algorithm][minmax_scored]" )
{
	const std::vector<int> values{ 5, 3, 8, 1, 4 };

	const auto max_it = mclo::max_scored( values.begin(), values.end(), std::identity{} );

	REQUIRE( max_it != values.end() );
	CHECK( *max_it == 8 );
}

TEST_CASE( "unsorted range, minmax_scored, finds min and max", "[algorithm][minmax_scored]" )
{
	const std::vector<int> values{ 5, 3, 8, 1, 4 };

	const auto [ min_it, max_it ] = mclo::minmax_scored( values.begin(), values.end(), std::identity{} );

	REQUIRE( min_it != values.end() );
	REQUIRE( max_it != values.end() );
	CHECK( *min_it == 1 );
	CHECK( *max_it == 8 );
}

TEST_CASE(
	"even range with duplicate min and max scores, min/max/minmax_scored, applies std tie-breaking",
	"[algorithm][minmax_scored]"
)
{
	using pair_t = std::pair<int, int>;
	const std::vector<pair_t> values{
		{ 0, 3 },
		{ 1, 1 },
		{ 2, 1 },
		{ 3, 5 },
		{ 4, 5 },
		{ 5, 2 },
	};

	const auto min_it = mclo::min_scored( values, &pair_t::second );
	const auto max_it = mclo::max_scored( values, &pair_t::second );
	const auto [ mm_min, mm_max ] = mclo::minmax_scored( values, &pair_t::second );

	CHECK( min_it->first == 1 ); // first min
	CHECK( max_it->first == 3 ); // first max
	CHECK( mm_min->first == 1 ); // first min
	CHECK( mm_max->first == 4 ); // last max (like std::minmax_element)
}

TEST_CASE( "odd range with trailing max tie, minmax_scored, returns last max element", "[algorithm][minmax_scored]" )
{
	using pair_t = std::pair<int, int>;
	const std::vector<pair_t> values{
		{ 0, 2 },
		{ 1, 5 },
		{ 2, 5 },
	};

	const auto [ mm_min, mm_max ] = mclo::minmax_scored( values, &pair_t::second );

	CHECK( mm_min->first == 0 );
	CHECK( mm_max->first == 2 );
}

TEST_CASE(
	"range of all equal scores, min/max/minmax_scored, returns first min and first or last max",
	"[algorithm][minmax_scored]"
)
{
	using pair_t = std::pair<int, int>;
	const std::vector<pair_t> values{
		{ 0, 7 },
		{ 1, 7 },
		{ 2, 7 },
		{ 3, 7 },
	};

	const auto min_it = mclo::min_scored( values, &pair_t::second );
	const auto max_it = mclo::max_scored( values, &pair_t::second );
	const auto [ mm_min, mm_max ] = mclo::minmax_scored( values, &pair_t::second );

	CHECK( min_it->first == 0 );
	CHECK( max_it->first == 0 );
	CHECK( mm_min->first == 0 );
	CHECK( mm_max->first == 3 );
}

TEST_CASE( "custom comparator, min/max/minmax_scored, orders using comparator", "[algorithm][minmax_scored]" )
{
	const std::vector<int> values{ 5, 3, 8, 1, 4 };

	const auto min_it = mclo::min_scored( values, std::identity{}, std::greater<>{} );
	const auto max_it = mclo::max_scored( values, std::identity{}, std::greater<>{} );
	const auto [ mm_min, mm_max ] = mclo::minmax_scored( values, std::identity{}, std::greater<>{} );

	CHECK( *min_it == 8 );
	CHECK( *max_it == 1 );
	CHECK( *mm_min == 8 );
	CHECK( *mm_max == 1 );
}

TEST_CASE( "counted scorer, min/max/minmax_scored, calls scorer once per element", "[algorithm][minmax_scored]" )
{
	const std::vector<int> values{ 5, 3, 8, 1, 4, 2 };

	SECTION( "min_scored" )
	{
		std::size_t calls = 0;
		const auto min_it = mclo::min_scored( values, counted_identity{ calls } );
		CHECK( *min_it == 1 );
		CHECK( calls == values.size() );
	}

	SECTION( "max_scored" )
	{
		std::size_t calls = 0;
		const auto max_it = mclo::max_scored( values, counted_identity{ calls } );
		CHECK( *max_it == 8 );
		CHECK( calls == values.size() );
	}

	SECTION( "minmax_scored" )
	{
		std::size_t calls = 0;
		const auto [ min_it, max_it ] = mclo::minmax_scored( values, counted_identity{ calls } );
		CHECK( *min_it == 1 );
		CHECK( *max_it == 8 );
		CHECK( calls == values.size() );
	}
}

TEST_CASE(
	"reference-returning scorer, min/max/minmax_scored, avoids copying non-winning scores", "[algorithm][minmax_scored]"
)
{
	std::size_t copies = 0;
	const std::vector<copy_counted_score> values{
		{ 1, &copies },
		{ 5, &copies },
		{ 2, &copies },
		{ 3, &copies },
		{ 4, &copies },
	};

	SECTION( "min_scored copies only when min is initialized or updated" )
	{
		copies = 0;
		const auto min_it = mclo::min_scored( values, std::identity{} );
		CHECK( min_it == values.begin() );
		CHECK( copies == 1 );
	}

	SECTION( "max_scored directly constructs the score and updates it once" )
	{
		copies = 0;
		const auto max_it = mclo::max_scored( values, std::identity{} );
		CHECK( max_it == values.begin() + 1 );
		CHECK( copies == 2 );
	}

	SECTION( "minmax_scored copies only initial pair when later elements stay within bounds" )
	{
		copies = 0;
		const auto [ min_it, max_it ] = mclo::minmax_scored( values, std::identity{} );
		CHECK( min_it == values.begin() );
		CHECK( max_it == values.begin() + 1 );
		CHECK( copies == 2 );
	}
}

TEST_CASE(
	"throwing comparator result conversion, scored extrema, propagate the exception", "[algorithm][minmax_scored]"
)
{
	struct result
	{
		operator bool() const
		{
			throw 1;
		}
	};
	const int values[]{ 1, 2 };
	const auto compare = []( int, int ) noexcept { return result{}; };

	CHECK_THROWS_AS( ( void )mclo::min_scored( values, std::identity{}, compare ), int );
	CHECK_THROWS_AS( ( void )mclo::max_scored( values, std::identity{}, compare ), int );
	CHECK_THROWS_AS( ( void )mclo::minmax_scored( values, std::identity{}, compare ), int );
}

TEST_CASE( "throwing sentinel inequality, scored extrema, propagate the exception", "[algorithm][minmax_scored]" )
{
	const int values[]{ 1, 2, 3 };
	const throwing_inequality_sentinel last{ std::end( values ) };

	CHECK_THROWS_AS( ( void )mclo::min_scored( values, last, std::identity{} ), int );
	CHECK_THROWS_AS( ( void )mclo::max_scored( values, last, std::identity{} ), int );
	CHECK_THROWS_AS( ( void )mclo::minmax_scored( values, last, std::identity{} ), int );
}

TEST_CASE( "move-only score type, min/max/minmax_scored, succeeds without copying", "[algorithm][minmax_scored]" )
{
	const std::vector<int> values{ 5, 1, 8, 1, 8, 3 };
	auto scorer = []( const int v ) { return std::make_unique<int>( v ); };
	auto cmp = []( const std::unique_ptr<int>& a, const std::unique_ptr<int>& b ) { return *a < *b; };

	const auto min_it = mclo::min_scored( values, scorer, cmp );
	const auto max_it = mclo::max_scored( values, scorer, cmp );
	const auto [ mm_min, mm_max ] = mclo::minmax_scored( values, scorer, cmp );

	CHECK( min_it == values.begin() + 1 );
	CHECK( max_it == values.begin() + 2 );
	CHECK( mm_min == values.begin() + 1 );
	CHECK( mm_max == values.begin() + 4 );
}

TEST_CASE( "std::forward_list, minmax_scored, finds min and max", "[algorithm][minmax_scored]" )
{
	const std::forward_list<int> list{ 4, 1, 9, 2 };

	const auto [ min_it, max_it ] = mclo::minmax_scored( list, std::identity{} );

	CHECK( *min_it == 1 );
	CHECK( *max_it == 9 );
}

TEST_CASE( "sentinel differing from iterator, minmax_scored, finds min and max", "[algorithm][minmax_scored]" )
{
	const int data[] = { 4, 2, 7, 1, 0 };

	const auto [ min_it, max_it ] = mclo::minmax_scored( data, null_sentinel{}, std::identity{} );

	CHECK( *min_it == 1 );
	CHECK( *max_it == 7 );
}

TEST_CASE( "non-borrowed rvalue range, min/max/minmax_scored, returns dangling", "[algorithm][minmax_scored]" )
{
	const auto min_res = mclo::min_scored( std::vector<int>{ 3, 1, 2 }, std::identity{} );
	const auto max_res = mclo::max_scored( std::vector<int>{ 3, 1, 2 }, std::identity{} );
	const auto [ mm_min, mm_max ] = mclo::minmax_scored( std::vector<int>{ 3, 1, 2 }, std::identity{} );

	STATIC_CHECK( std::same_as<decltype( min_res ), const std::ranges::dangling> );
	STATIC_CHECK( std::same_as<decltype( max_res ), const std::ranges::dangling> );
	STATIC_CHECK( std::same_as<decltype( mm_min ), const std::ranges::dangling> );
	STATIC_CHECK( std::same_as<decltype( mm_max ), const std::ranges::dangling> );
}

TEST_CASE( "constexpr array, min/max/minmax_scored, evaluates at compile time", "[algorithm][minmax_scored]" )
{
	static constexpr std::array<int, 5> values{ 5, 3, 8, 1, 8 };

	static constexpr auto min_it = mclo::min_scored( values, std::identity{} );
	static constexpr auto max_it = mclo::max_scored( values, std::identity{} );
	static constexpr auto mm = mclo::minmax_scored( values, std::identity{} );

	STATIC_CHECK( *min_it == 1 );
	STATIC_CHECK( max_it == values.begin() + 2 );
	STATIC_CHECK( mm.first == values.begin() + 3 );
	STATIC_CHECK( mm.second == values.begin() + 4 );
}
