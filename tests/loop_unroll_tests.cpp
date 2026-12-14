#include <catch2/catch_test_macros.hpp>

#include <catch2/matchers/catch_matchers_range_equals.hpp>

#include "mclo/utility/loop_unroll.hpp"

#include <memory>
#include <vector>

using namespace Catch::Matchers;

TEST_CASE( "loop_unroll calls expected number of times from smallest to largest idnex", "[utility]" )
{
	std::vector<std::size_t> values;

	mclo::loop_unroll<5>( [ & ]( const auto i ) { values.push_back( i ); } );

	CHECK_THAT( values, RangeEquals( { 0, 1, 2, 3, 4 } ) );
}

namespace
{
	struct nothrow_unroll_fn
	{
		template <std::size_t I>
		void operator()( mclo::index_constant<I> ) const noexcept
		{
		}
	};

	struct throwing_unroll_fn
	{
		template <std::size_t I>
		void operator()( mclo::index_constant<I> ) const
		{
		}
	};
}

static_assert( noexcept( mclo::loop_unroll<4>( nothrow_unroll_fn{} ) ) );
static_assert( !noexcept( mclo::loop_unroll<4>( throwing_unroll_fn{} ) ) );

TEST_CASE( "loop_unroll, move-only callable, invokes for every index", "[utility]" )
{
	std::size_t sum = 0;
	auto move_only = [ ptr = std::make_unique<int>( 10 ), &sum ]( const auto i ) noexcept { sum += *ptr + i; };

	mclo::loop_unroll<3>( std::move( move_only ) );

	CHECK( sum == 33 );
}
