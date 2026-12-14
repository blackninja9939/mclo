#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include "mclo/meta/type_aliases.hpp"
#include "mclo/string/charconv.hpp"

#include <array>
#include <string>

namespace
{
	template <typename T>
	concept can_from_string = requires( std::string_view sv ) { mclo::from_string<T>( sv ); };

	template <typename T>
	concept can_to_string = requires( char* p, T v ) { mclo::to_string( p, p, v ); };

	static_assert( !can_from_string<bool> );
	static_assert( !can_to_string<bool> );
	static_assert( !can_from_string<char> );
	static_assert( !can_to_string<char> );
}

TEMPLATE_LIST_TEST_CASE(
	"valid integer string, from_string, parses expected value", "[string][charconv]", mclo::meta::integers
)
{
	const auto result = mclo::from_string<TestType>( "42" );

	REQUIRE( result.has_value() );
	CHECK( *result == TestType( 42 ) );
}

TEMPLATE_LIST_TEST_CASE(
	"valid float string, from_string, parses expected value", "[string][charconv]", mclo::meta::floating_points
)
{
	const auto result = mclo::from_string<TestType>( "3.5" );

	REQUIRE( result.has_value() );
	CHECK( *result == TestType( 3.5 ) );
}

TEST_CASE( "invalid or overflowing string, from_string, returns nullopt", "[string][charconv]" )
{
	CHECK_FALSE( mclo::from_string<int>( "not_a_number" ).has_value() );
	CHECK_FALSE( mclo::from_string<int>( "" ).has_value() );
	CHECK_FALSE( mclo::from_string<std::uint8_t>( "999" ).has_value() );
}

TEMPLATE_LIST_TEST_CASE(
	"integer value, to_string into std::array buffer, formats correctly", "[string][charconv]", mclo::meta::integers
)
{
	std::array<char, 64> buffer{};

	const std::string_view result = mclo::to_string( buffer, TestType( 42 ) );

	CHECK( result == "42" );
}

TEMPLATE_LIST_TEST_CASE(
	"integer value, to_string into c-array buffer, formats correctly", "[string][charconv]", mclo::meta::integers
)
{
	char buffer[ 64 ];

	const std::string_view result = mclo::to_string( buffer, TestType( 42 ) );

	CHECK( result == "42" );
}

TEMPLATE_LIST_TEST_CASE(
	"integer value, to_string into std::string buffer, formats correctly", "[string][charconv]", mclo::meta::integers
)
{
	std::string buffer( 64, '\0' );

	const std::string_view result = mclo::to_string( buffer, TestType( 42 ) );

	CHECK( result == "42" );
}

TEMPLATE_LIST_TEST_CASE(
	"integer value, to_string with pointer pair, formats correctly", "[string][charconv]", mclo::meta::integers
)
{
	std::string buffer( 64, '\0' );

	const std::string_view result = mclo::to_string( buffer.data(), buffer.data() + buffer.size(), TestType( 42 ) );

	CHECK( result == "42" );
}

TEST_CASE( "buffer too small for value, to_string, returns empty view", "[string][charconv]" )
{
	std::array<char, 2> small_buffer{};

	const std::string_view result = mclo::to_string( small_buffer, 12345 );

	CHECK( result.empty() );
}
