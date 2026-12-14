#include <catch2/catch_test_macros.hpp>

#include "mclo/utility/expected.hpp"

#include <concepts>
#include <string>
#include <type_traits>
#include <utility>

static_assert( std::is_trivially_copyable_v<mclo::expected<int, int>> );
static_assert( std::is_trivially_copyable_v<mclo::expected<void, int>> );
static_assert( std::is_copy_assignable_v<mclo::unexpected<int>> );
static_assert( std::is_move_assignable_v<mclo::unexpected<std::string>> );
static_assert( !std::is_constructible_v<mclo::expected<int, int>, mclo::expected<void, int>> );
static_assert( std::same_as<
			   decltype( std::declval<const mclo::expected<int, std::string>&>()
							 .error_or( std::declval<const std::string&>() ) ),
			   std::string> );
static_assert(
	std::same_as<decltype( std::declval<const mclo::expected<int, std::string>&>().error_or( "literal" ) ), std::string>
);
static_assert( std::same_as<
			   decltype( std::declval<const mclo::expected<void, std::string>&>()
							 .error_or( std::declval<const std::string&>() ) ),
			   std::string> );

TEST_CASE( "unexpected, copy assignment, updates stored error", "[utility][expected]" )
{
	mclo::unexpected<std::string> a( "first" );
	const mclo::unexpected<std::string> b( "second" );

	a = b;

	CHECK( a.error() == "second" );
}

TEST_CASE( "unexpected, move assignment, updates stored error", "[utility][expected]" )
{
	mclo::unexpected<std::string> a( "first" );

	a = mclo::unexpected<std::string>( "second" );

	CHECK( a.error() == "second" );
}

TEST_CASE( "expected with value, constexpr observers and comparisons, return stored value", "[utility][expected]" )
{
	constexpr mclo::expected<int, int> exp( 42 );

	STATIC_CHECK( exp.has_value() );
	STATIC_CHECK( static_cast<bool>( exp ) );
	STATIC_CHECK( *exp == 42 );
	STATIC_CHECK( exp.value() == 42 );
	STATIC_CHECK( exp.value_or( 0 ) == 42 );
	STATIC_CHECK( exp.error_or( 99 ) == 99 );
	STATIC_CHECK( exp == 42 );
	STATIC_CHECK( exp == mclo::expected<int, int>( 42 ) );
	STATIC_CHECK_FALSE( exp == mclo::unexpected( 42 ) );
}

TEST_CASE(
	"const expected with error, value() on lvalue and const rvalue, throws bad_expected_access", "[utility][expected]"
)
{
	const mclo::expected<int, std::string> err( mclo::unexpect, "boom" );

	CHECK_FALSE( err.has_value() );
	CHECK( err == mclo::unexpected( std::string( "boom" ) ) );
	CHECK_FALSE( err == 0 );
	CHECK_THROWS_AS( ( void )err.value(), mclo::bad_expected_access<std::string> );
	CHECK_THROWS_AS( ( void )std::move( err ).value(), mclo::bad_expected_access<std::string> );
}

TEST_CASE(
	"mutable expected with error, value() on rvalue, throws bad_expected_access carrying moved error",
	"[utility][expected]"
)
{
	mclo::expected<int, std::string> err( mclo::unexpect, "move_boom" );

	try
	{
		( void )std::move( err ).value();
		FAIL( "Expected bad_expected_access" );
	}
	catch ( const mclo::bad_expected_access<std::string>& ex )
	{
		CHECK( ex.error() == "move_boom" );
	}
}

TEST_CASE( "expected with value, error_or, returns converted default error by value", "[utility][expected]" )
{
	const mclo::expected<int, std::string> ok( 7 );
	const std::string fallback = "none";

	CHECK( ok.error_or( fallback ) == "none" );
	CHECK( ok.error_or( "literal" ) == "literal" );
}

TEST_CASE( "expected<void> with value, error_or, returns default error by value", "[utility][expected]" )
{
	const mclo::expected<void, std::string> ok;
	const std::string fallback = "none";

	CHECK( ok.error_or( fallback ) == "none" );
}

TEST_CASE( "expected with value and expected with error, swap, exchanges states", "[utility][expected]" )
{
	mclo::expected<std::string, int> a( "hello" );
	mclo::expected<std::string, int> b( mclo::unexpect, 5 );

	a.swap( b );

	REQUIRE_FALSE( a.has_value() );
	CHECK( a.error() == 5 );
	REQUIRE( b.has_value() );
	CHECK( *b == "hello" );
}

TEST_CASE( "expected with error, emplace, transitions to engaged value", "[utility][expected]" )
{
	mclo::expected<std::string, int> exp( mclo::unexpect, 5 );

	exp.emplace( std::string( "world" ) );

	REQUIRE( exp.has_value() );
	CHECK( *exp == "world" );
}

TEST_CASE( "expected, assignment from unexpected and value, transitions state", "[utility][expected]" )
{
	mclo::expected<std::string, int> exp( "initial" );

	exp = mclo::unexpected( 9 );
	REQUIRE_FALSE( exp.has_value() );
	CHECK( exp.error() == 9 );

	exp = std::string( "back" );
	REQUIRE( exp.has_value() );
	CHECK( *exp == "back" );
}

TEST_CASE( "expected with value, and_then and transform, chain transformations", "[utility][expected]" )
{
	const auto double_if_positive = []( const int x ) -> mclo::expected<int, std::string> {
		return x > 0 ? mclo::expected<int, std::string>( x * 2 ) : mclo::unexpected<std::string>( "non-positive" );
	};

	const auto result =
		mclo::expected<int, std::string>( 5 ).and_then( double_if_positive ).transform( []( const int x ) {
			return x + 1;
		} );

	REQUIRE( result.has_value() );
	CHECK( *result == 11 );
}

TEST_CASE( "expected with error, transform_error and or_else, transform and recover error", "[utility][expected]" )
{
	const auto result = mclo::expected<int, std::string>( mclo::unexpect, "non-positive" )
							.transform_error( []( const std::string& e ) { return e.size(); } )
							.or_else( []( const std::size_t len ) -> mclo::expected<int, std::size_t> {
								return static_cast<int>( len );
							} );

	REQUIRE( result.has_value() );
	CHECK( *result == 12 );
}

TEST_CASE( "expected<void> with value, constexpr observers and copy, remain engaged", "[utility][expected]" )
{
	constexpr mclo::expected<void, int> ok;
	constexpr mclo::expected<void, int> copy = ok;

	STATIC_CHECK( ok.has_value() );
	STATIC_CHECK( static_cast<bool>( ok ) );
	STATIC_CHECK( copy.has_value() );
	STATIC_CHECK( ok == copy );
}

TEST_CASE(
	"expected with different value and error types, cross-type equality, compares unambiguously", "[utility][expected]"
)
{
	constexpr mclo::expected<int, int> a( 42 );
	constexpr mclo::expected<long, long> b( 42L );
	constexpr mclo::expected<void, int> va( mclo::unexpect, 7 );
	constexpr mclo::expected<void, long> vb( mclo::unexpect, 7L );

	STATIC_CHECK( a == b );
	STATIC_CHECK( b == a );
	STATIC_CHECK( va == vb );
	STATIC_CHECK( vb == va );
	STATIC_CHECK( mclo::unexpected<int>( 7 ) == mclo::unexpected<long>( 7L ) );
	static_assert( !std::equality_comparable_with<mclo::expected<int, int>, std::string> );
	static_assert( !std::equality_comparable_with<mclo::unexpected<int>, mclo::unexpected<std::string>> );
}

TEST_CASE( "expected<void>, swap across value and error states, exchanges states", "[utility][expected]" )
{
	mclo::expected<void, std::string> a;
	mclo::expected<void, std::string> b( mclo::unexpect, "err" );

	a.swap( b );

	REQUIRE_FALSE( a.has_value() );
	CHECK( a.error() == "err" );
	CHECK( b.has_value() );
	CHECK_THROWS_AS( a.value(), mclo::bad_expected_access<std::string> );
}

TEST_CASE( "expected<void> with error, emplace and transform, restore engaged value", "[utility][expected]" )
{
	mclo::expected<void, std::string> exp( mclo::unexpect, "err" );

	exp.emplace();

	CHECK( exp.has_value() );
	CHECK_NOTHROW( exp.value() );
	const auto transformed = exp.transform( [] { return 77; } );
	REQUIRE( transformed.has_value() );
	CHECK( *transformed == 77 );
}
