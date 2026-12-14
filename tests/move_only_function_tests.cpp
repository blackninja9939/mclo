#include <catch2/catch_test_macros.hpp>

#include "mclo/functional/move_only_function.hpp"

#include <array>
#include <initializer_list>
#include <memory>
#include <numeric>
#include <type_traits>
#include <vector>

namespace
{
	struct multiplier
	{
		int factor;

		int operator()( const int value ) const
		{
			return value * factor;
		}
	};

	struct sum_list
	{
		std::vector<int> values;

		sum_list( const std::initializer_list<int> init )
			: values( init )
		{
		}

		int operator()() const
		{
			return std::accumulate( values.begin(), values.end(), 0 );
		}
	};
}

TEST_CASE( "default constructed move_only_function, when queried, then it is empty", "[move_only_function]" )
{
	// Given
	const mclo::move_only_function<int()> function;

	// When / Then
	CHECK_FALSE( static_cast<bool>( function ) );
	CHECK( function == nullptr );
}

TEST_CASE( "move_only_function holding a small callable, when invoked, then calls the target", "[move_only_function]" )
{
	// Given
	int captured = 10;
	mclo::move_only_function<int( int )> function = [ captured ]( const int value ) { return value + captured; };

	// When / Then
	REQUIRE( static_cast<bool>( function ) );
	CHECK( function( 5 ) == 15 );
}

TEST_CASE(
	"move_only_function holding a large callable, when invoked, then calls the heap-stored target",
	"[move_only_function]"
)
{
	// Given a callable far larger than the inline buffer
	std::array<int, 32> data;
	std::iota( data.begin(), data.end(), 1 );
	mclo::move_only_function<int()> function = [ data ]() { return std::accumulate( data.begin(), data.end(), 0 ); };

	// When / Then
	REQUIRE( static_cast<bool>( function ) );
	CHECK( function() == 528 );
}

TEST_CASE( "move_only_function holding a move-only target, when invoked, then calls it", "[move_only_function]" )
{
	// Given a lambda capturing a unique_ptr, which is not copyable
	auto owned = std::make_unique<int>( 7 );
	mclo::move_only_function<int()> function = [ owned = std::move( owned ) ]() { return *owned; };

	// When / Then
	REQUIRE( static_cast<bool>( function ) );
	CHECK( function() == 7 );
}

TEST_CASE(
	"non-empty move_only_function, when move constructed from, then the source becomes empty", "[move_only_function]"
)
{
	// Given
	mclo::move_only_function<int()> source = []() { return 99; };

	// When
	mclo::move_only_function<int()> destination = std::move( source );

	// Then
	CHECK_FALSE( static_cast<bool>( source ) );
	REQUIRE( static_cast<bool>( destination ) );
	CHECK( destination() == 99 );
}

TEST_CASE(
	"non-empty move_only_function, when move assigned from, then it adopts the new target", "[move_only_function]"
)
{
	// Given
	mclo::move_only_function<int()> source = []() { return 1; };
	mclo::move_only_function<int()> destination = []() { return 2; };

	// When
	destination = std::move( source );

	// Then
	CHECK_FALSE( static_cast<bool>( source ) );
	CHECK( destination() == 1 );
}

TEST_CASE( "non-empty move_only_function, when assigned nullptr, then it becomes empty", "[move_only_function]" )
{
	// Given
	mclo::move_only_function<int()> function = []() { return 5; };

	// When
	function = nullptr;

	// Then
	CHECK_FALSE( static_cast<bool>( function ) );
}

TEST_CASE(
	"move_only_function constructed in place from arguments, when invoked, then uses the built target",
	"[move_only_function]"
)
{
	// Given
	mclo::move_only_function<int( int )> function( std::in_place_type<multiplier>, 3 );

	// When / Then
	CHECK( function( 4 ) == 12 );
}

TEST_CASE(
	"move_only_function constructed in place from an initializer list, when invoked, then uses the built target",
	"[move_only_function]"
)
{
	// Given
	mclo::move_only_function<int()> function( std::in_place_type<sum_list>, { 1, 2, 3, 4 } );

	// When / Then
	CHECK( function() == 10 );
}

TEST_CASE(
	"move_only_function with a const signature, when invoked through const access, then calls the target",
	"[move_only_function]"
)
{
	// Given
	const mclo::move_only_function<int( int ) const> function = multiplier{ 5 };

	// When / Then
	CHECK( function( 6 ) == 30 );
}

TEST_CASE(
	"move_only_function with an rvalue-ref signature, when invoked on an rvalue, then calls the target",
	"[move_only_function]"
)
{
	// Given
	mclo::move_only_function<int() &&> function = []() { return 21; };

	// When / Then
	CHECK( std::move( function )() == 21 );
}

TEST_CASE(
	"move_only_function with a noexcept signature bound to a noexcept target, when invoked, then calls it",
	"[move_only_function]"
)
{
	// Given
	mclo::move_only_function<int( int ) noexcept> function = []( const int value ) noexcept { return value * 2; };

	// When / Then
	CHECK( function( 8 ) == 16 );
	static_assert( std::is_nothrow_invocable_r_v<int, decltype( function )&, int> );
}

TEST_CASE( "two move_only_functions, when swapped, then they exchange targets", "[move_only_function]" )
{
	// Given
	mclo::move_only_function<int()> first = []() { return 1; };
	mclo::move_only_function<int()> second = []() { return 2; };

	// When
	swap( first, second );

	// Then
	CHECK( first() == 2 );
	CHECK( second() == 1 );
}

TEST_CASE(
	"move_only_function constructed from a null function pointer, when queried, then it is empty",
	"[move_only_function]"
)
{
	// Given
	int ( *pointer )( int ) = nullptr;
	const mclo::move_only_function<int( int )> function = pointer;

	// When / Then
	CHECK_FALSE( static_cast<bool>( function ) );
}

static_assert( !std::is_copy_constructible_v<mclo::move_only_function<int()>> );
static_assert( !std::is_copy_assignable_v<mclo::move_only_function<int()>> );
static_assert( !std::is_constructible_v<mclo::move_only_function<int()>, mclo::move_only_function<int()>&> );
static_assert( !std::is_assignable_v<mclo::move_only_function<int()>&, mclo::move_only_function<int()>&> );
static_assert( !std::is_swappable_with_v<mclo::move_only_function<int()>&, mclo::move_only_function<int() &>&> );
static_assert( std::is_nothrow_move_constructible_v<mclo::move_only_function<int()>> );
static_assert( std::is_nothrow_move_assignable_v<mclo::move_only_function<int()>> );
static_assert( std::same_as<
			   decltype( std::declval<mclo::move_only_function<int()>&>() = nullptr ),
			   mclo::move_only_function<int()>&> );

TEST_CASE(
	"lvalue-ref-only callable, construct move_only_function, accepted only by lvalue-qualified signature",
	"[move_only_function]"
)
{
	struct lvalue_only
	{
		int operator()() &
		{
			return 11;
		}
		int operator()() && = delete;
	};
	static_assert( !std::is_constructible_v<mclo::move_only_function<int()>, lvalue_only> );
	static_assert( std::is_constructible_v<mclo::move_only_function<int() &>, lvalue_only> );

	mclo::move_only_function<int() &> fn = lvalue_only{};

	CHECK( fn() == 11 );
}

TEST_CASE( "move-only lambda, construct move_only_function, rejects lvalue and accepts rvalue", "[move_only_function]" )
{
	auto owned = std::make_unique<int>( 5 );
	auto move_only_lambda = [ ptr = std::move( owned ) ]() { return *ptr; };
	static_assert( !std::is_constructible_v<mclo::move_only_function<int()>, decltype( move_only_lambda )&> );
	static_assert( std::is_constructible_v<mclo::move_only_function<int()>, decltype( move_only_lambda )&&> );

	mclo::move_only_function<int()> fn = std::move( move_only_lambda );

	CHECK( fn() == 5 );
}

TEST_CASE(
	"move_only_function in_place_type with null function pointer, construct, creates empty wrapper",
	"[move_only_function]"
)
{
	using fn_ptr = int ( * )( int );

	const mclo::move_only_function<int( int )> fn( std::in_place_type<fn_ptr>, nullptr );

	CHECK_FALSE( static_cast<bool>( fn ) );
	CHECK( fn == nullptr );
}

TEST_CASE(
	"immovable callable, in_place_type construct and move, invokes and transfers ownership", "[move_only_function]"
)
{
	struct immovable
	{
		int value;
		explicit immovable( const int v ) noexcept
			: value( v )
		{
		}
		immovable( const immovable& ) = delete;
		immovable( immovable&& ) = delete;

		int operator()() const noexcept
		{
			return value;
		}
	};
	mclo::move_only_function<int() const noexcept> fn( std::in_place_type<immovable>, 88 );
	CHECK( fn() == 88 );

	mclo::move_only_function<int() const noexcept> moved = std::move( fn );

	CHECK_FALSE( static_cast<bool>( fn ) );
	CHECK( moved() == 88 );
}

TEST_CASE(
	"void-returning move_only_function with heap target, invoke as const rvalue and destroy, discards return and frees "
	"target",
	"[move_only_function]"
)
{
	int live = 0;
	struct large_tracked
	{
		int* counter;
		std::array<int, 16> padding{};
		explicit large_tracked( int& c ) noexcept
			: counter( &c )
		{
			++( *counter );
		}
		large_tracked( large_tracked&& other ) noexcept
			: counter( std::exchange( other.counter, nullptr ) )
		{
		}
		~large_tracked()
		{
			if ( counter )
			{
				--( *counter );
			}
		}
		int operator()() const noexcept
		{
			return 123;
		}
	};

	{
		mclo::move_only_function<void() const&&> fn( std::in_place_type<large_tracked>, live );
		CHECK( live == 1 );

		std::move( std::as_const( fn ) )();
	}

	CHECK( live == 0 );
}

TEST_CASE(
	"move_only_function whose target destructor observes wrapper, reset to nullptr, sees empty wrapper without "
	"double-destroy",
	"[move_only_function]"
)
{
	int destroy_count = 0;
	bool observed_empty = false;
	mclo::move_only_function<void()> fn;

	struct reentrant_target
	{
		mclo::move_only_function<void()>* owner;
		int* destroys;
		bool* saw_empty;

		reentrant_target( mclo::move_only_function<void()>& o, int& d, bool& e ) noexcept
			: owner( &o )
			, destroys( &d )
			, saw_empty( &e )
		{
		}
		reentrant_target( reentrant_target&& other ) noexcept
			: owner( std::exchange( other.owner, nullptr ) )
			, destroys( other.destroys )
			, saw_empty( other.saw_empty )
		{
		}
		~reentrant_target()
		{
			if ( owner )
			{
				++( *destroys );
				*saw_empty = !static_cast<bool>( *owner );
				*owner = nullptr;
			}
		}
		void operator()() const noexcept
		{
		}
	};

	fn = reentrant_target( fn, destroy_count, observed_empty );
	REQUIRE( static_cast<bool>( fn ) );

	fn = nullptr;

	CHECK( observed_empty );
	CHECK( destroy_count == 1 );
	CHECK_FALSE( static_cast<bool>( fn ) );
}
