#include <catch2/catch_test_macros.hpp>

#include "mclo/utility/expected.hpp"

#include <concepts>
#include <string>
#include <type_traits>
#include <utility>

#if !defined( __cpp_lib_expected ) || __cpp_lib_expected < 202211L
namespace
{
	struct immovable
	{
		constexpr explicit immovable( const int value ) noexcept
			: m_value( value )
		{
		}
		immovable( const immovable& ) = delete;
		immovable( immovable&& ) = delete;
		int m_value;
	};

	struct copy_assign_only
	{
		copy_assign_only& operator=( const copy_assign_only& ) = default;
		copy_assign_only& operator=( copy_assign_only&& ) = delete;
		copy_assign_only( const copy_assign_only& ) = default;
	};

	struct copy_on_const_move
	{
		constexpr copy_on_const_move() = default;
		constexpr copy_on_const_move( const copy_on_const_move& ) noexcept
			: m_copied( true )
		{
		}
		copy_on_const_move( copy_on_const_move&& ) = delete;
		bool m_copied = false;
	};

	struct conversion
	{
		conversion( long ) noexcept
		{
		}
		explicit conversion( int )
		{
			throw 42;
		}
	};

	struct tag_value
	{
		explicit tag_value( mclo::unexpect_t )
		{
		}
	};

	struct no_equality
	{
	};

	struct comparable_value
	{
		friend constexpr bool operator==( const comparable_value&, const mclo::unexpected<no_equality>& )
		{
			return true;
		}
	};

	template <typename Lhs, typename Rhs>
	concept has_equality = requires( const Lhs& lhs, const Rhs& rhs ) { lhs == rhs; };
}

static_assert( std::is_move_assignable_v<mclo::expected<copy_assign_only, int>> );
static_assert( std::is_move_assignable_v<mclo::expected<void, copy_assign_only>> );
static_assert( !std::is_constructible_v<mclo::expected<tag_value, immovable>, mclo::unexpect_t> );
static_assert( !has_equality<mclo::expected<int, int>, no_equality> );
static_assert( has_equality<mclo::unexpected<int>, mclo::unexpected<no_equality>> );
static_assert( !noexcept( std::declval<mclo::expected<conversion, int>&>().value_or( 1 ) ) );
static_assert( noexcept( std::declval<mclo::expected<int, conversion>&>().error_or( 1 ) ) );
static_assert( noexcept( std::declval<mclo::expected<void, conversion>&&>().error_or( 1 ) ) );
#endif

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

#if !defined( __cpp_lib_expected ) || __cpp_lib_expected < 202211L
TEST_CASE(
	"expected with competing conversions, fallback observers, use the specified conversion", "[utility][expected]"
)
{
	mclo::expected<conversion, int> err( mclo::unexpect, 1 );
	mclo::expected<int, conversion> ok;
	mclo::expected<void, conversion> done;

	CHECK_THROWS_AS( ( void )err.value_or( 1 ), int );
	CHECK_THROWS_AS( ( void )std::move( err ).value_or( 1 ), int );
	CHECK_NOTHROW( ( void )ok.error_or( 1 ) );
	CHECK_NOTHROW( ( void )std::move( done ).error_or( 1 ) );
}

TEST_CASE( "expected with const payload, move and observe, preserve const qualification", "[utility][expected]" )
{
	using result = mclo::expected<const copy_on_const_move, int>;
	constexpr auto check = [] {
		result source;
		result dest( std::move( source ) );
		const copy_on_const_move fallback;
		return dest->m_copied && std::move( dest ).value_or( fallback ).m_copied
			&& *source.transform( []( auto& value ) {
				   return std::is_const_v<std::remove_reference_t<decltype( value )>>;
			   } );
	};
	STATIC_CHECK( check() );
}

TEST_CASE( "expected with comparable value only, compare to unexpected, uses value comparison", "[utility][expected]" )
{
	constexpr mclo::expected<comparable_value, int> value;
	constexpr mclo::unexpected<no_equality> other( std::in_place );
	STATIC_CHECK( value == other );
}

TEST_CASE( "expected and expected<void>, transform to immovable result, construct directly", "[utility][expected]" )
{
	constexpr auto make = []( const int value ) { return immovable( value ); };
	constexpr auto value = mclo::expected<int, int>( 1 ).transform( make );
	constexpr auto from_void = mclo::expected<void, int>().transform( [] { return immovable( 2 ); } );
	constexpr auto error = mclo::expected<int, int>( mclo::unexpect, 3 ).transform_error( make );
	constexpr auto void_error = mclo::expected<void, int>( mclo::unexpect, 4 ).transform_error( make );

	STATIC_CHECK( value->m_value == 1 );
	STATIC_CHECK( from_void->m_value == 2 );
	STATIC_CHECK( error.error().m_value == 3 );
	STATIC_CHECK( void_error.error().m_value == 4 );
}
#endif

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
