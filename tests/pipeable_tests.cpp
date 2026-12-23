#include <catch2/catch_test_macros.hpp>

#include "consteval_check.hpp"

#include "mclo/utility/pipeable.hpp"

#include <memory>
#include <string>

namespace
{
	struct double_fn : mclo::pipeable_closure<double_fn>
	{
		[[nodiscard]] constexpr int operator()( const int value ) const noexcept
		{
			return value * 2;
		}
	};

	struct add_fn : mclo::pipeable_closure<add_fn>
	{
		int delta = 0;

		constexpr explicit add_fn( const int d ) noexcept
			: delta( d )
		{
		}

		[[nodiscard]] constexpr int operator()( const int value ) const noexcept
		{
			return value + delta;
		}
	};

	struct move_only_add : mclo::pipeable_closure<move_only_add>
	{
		std::unique_ptr<int> delta;

		[[nodiscard]] int operator()( const int value ) && noexcept
		{
			return value + *delta;
		}
	};

	inline constexpr double_fn double_value{};
}

TEST_CASE( "pipeable_closure, value piped through closure, invokes operator()", "[pipeable]" )
{
	// Given
	constexpr add_fn add_three{ 3 };

	// When & Then
	CONSTEVAL_CHECK( ( 5 | double_value ) == 10 );
	CONSTEVAL_CHECK( ( 5 | double_value | add_three ) == 13 );
}

TEST_CASE( "two pipeable_closures, composed with operator|, form reusable pipeline", "[pipeable]" )
{
	// Given
	constexpr auto pipeline = double_value | add_fn{ 3 } | double_value;

	// When & Then
	CONSTEVAL_CHECK( ( 5 | pipeline ) == 26 );
	CONSTEVAL_CHECK( pipeline( 5 ) == 26 );
}

TEST_CASE( "pipeable wrapper around lambdas, piped and composed, evaluates in order", "[pipeable]" )
{
	// Given
	constexpr auto times_two = mclo::pipeable( []( const int x ) noexcept { return x * 2; } );
	constexpr auto plus_one = mclo::pipeable( []( const int x ) noexcept { return x + 1; } );
	constexpr auto pipeline = times_two | plus_one;

	// When & Then
	CONSTEVAL_CHECK( ( 4 | times_two ) == 8 );
	CONSTEVAL_CHECK( ( 4 | pipeline ) == 9 );
	CONSTEVAL_CHECK( pipeline( 4 ) == 9 );
}

TEST_CASE( "move-only pipeable_closure, rvalue piped, consumes rvalue closure", "[pipeable]" )
{
	// Given
	move_only_add adder{ {}, std::make_unique<int>( 7 ) };

	// When
	const int result = 10 | std::move( adder );

	// Then
	CHECK( result == 17 );
}

TEST_CASE( "pipeable wrapper with non-trivial type, piped into formatter, transforms value", "[pipeable]" )
{
	// Given
	const auto wrap = mclo::pipeable( []( std::string s ) { return "[" + s + "]"; } );
	const auto exclaim = mclo::pipeable( []( std::string s ) { return s + "!"; } );

	// When
	const std::string result = std::string( "ok" ) | ( wrap | exclaim );

	// Then
	CHECK( result == "[ok]!" );
}
