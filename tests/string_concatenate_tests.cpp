#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include "mclo/string/concatenate.hpp"
#include "mclo/string/join.hpp"
#include "mclo/string/string_buffer.hpp"

#include <array>
#include <iterator>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>

TEST_CASE( "variadic mixed arguments, concat_string, formats numbers chars and strings", "[string][concatenate]" )
{
	using namespace std::literals;

	const std::string result = mclo::concat_string( "hello"s, " to "sv, "the world ", 52, ' ', 0.1 );

	CHECK( result == "hello to the world 52 0.1" );
}

TEST_CASE( "zero arguments, concat_string, returns empty string", "[string][concatenate]" )
{
	const std::string result = mclo::concat_string();

	CHECK( result.empty() );
}

TEST_CASE(
	"wide string arguments, concat_string with std::wstring, concatenates wide strings and chars",
	"[string][concatenate]"
)
{
	const std::wstring result = mclo::concat_string<std::wstring>( L"hello", L' ', L"world" );

	CHECK( result == L"hello world" );
}

TEST_CASE( "extreme floating-point values, concat_string, formats without truncating", "[string][concatenate]" )
{
	const std::string result = mclo::concat_string( std::numeric_limits<double>::lowest() );

	CHECK_FALSE( result.empty() );
	CHECK( result.front() == '-' );
}

TEMPLATE_TEST_CASE(
	"reverse iterators, join_string, joins elements in traversal order",
	"[string][join]",
	std::string,
	std::string_view,
	const char*
)
{
	const std::array<TestType, 3> arr{ "hello", "to", "the world" };

	const std::string result = mclo::join_string( arr.rbegin(), arr.rend(), " " );

	CHECK( result == "the world to hello" );
}

TEST_CASE( "input iterators, join_string, joins streamed characters", "[string][join]" )
{
	std::istringstream str( "hello to the world" );

	const std::string result =
		mclo::join_string( std::istreambuf_iterator<char>( str ), std::istreambuf_iterator<char>(), "" );

	CHECK( result == "hello to the world" );
}

TEMPLATE_TEST_CASE(
	"container of string-like elements, join_string, joins with delimiter",
	"[string][join]",
	std::string,
	std::string_view,
	const char*
)
{
	const std::array<TestType, 3> arr{ "hello", "to", "the world" };

	const std::string result = mclo::join_string( arr, " " );

	CHECK( result == "hello to the world" );
}

TEMPLATE_TEST_CASE(
	"constexpr range, join_string into exact-fit string_buffer, does not over-reserve",
	"[string][join]",
	std::string_view,
	const char*
)
{
	constexpr std::array<TestType, 3> arr{ "ab", "cd", "ef" };

	// Exact fit: "ab, cd, ef" is 10 chars -> string_buffer<11> has max_string_size == 10
	constexpr auto result = mclo::join_string<mclo::string_buffer<11>>( arr, ", " );

	STATIC_CHECK( std::string_view( result ) == "ab, cd, ef" );
}

TEST_CASE( "empty and single-element ranges, join_string, omit delimiters", "[string][join]" )
{
	const std::array<std::string_view, 0> empty{};
	const std::array<std::string_view, 1> single{ "only" };

	CHECK( mclo::join_string( empty, ", " ).empty() );
	CHECK( mclo::join_string( single, ", " ) == "only" );
}

TEST_CASE( "wide string array, join_string with std::wstring, joins with wide delimiter", "[string][join]" )
{
	const std::array<std::wstring_view, 3> parts{ L"alpha", L"beta", L"gamma" };

	const std::wstring result = mclo::join_string<std::wstring>( parts, L"::" );

	CHECK( result == L"alpha::beta::gamma" );
}
