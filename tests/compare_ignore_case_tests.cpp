#include <catch2/catch_test_macros.hpp>

#include "consteval_check.hpp"
#include "mclo/string/compare_ignore_case.hpp"

#include <concepts>
#include <string_view>

static_assert( std::same_as<decltype( mclo::string_less_ignore_case{}( "a", "b" ) ), bool> );
static_assert( std::same_as<decltype( mclo::string_greater_ignore_case{}( "a", "b" ) ), bool> );
static_assert( std::same_as<decltype( mclo::string_less_equal_ignore_case{}( "a", "b" ) ), bool> );
static_assert( std::same_as<decltype( mclo::string_greater_equal_ignore_case{}( "a", "b" ) ), bool> );
static_assert( std::same_as<decltype( mclo::string_equal_to_ignore_case{}( "a", "b" ) ), bool> );
static_assert( std::same_as<decltype( mclo::string_not_equal_to_ignore_case{}( "a", "b" ) ), bool> );

TEST_CASE(
	"long strings differing only in ASCII case, compare_ignore_case, returns zero", "[string][compare_ignore_case]"
)
{
	constexpr std::string_view upper = "45 HELLO WORLD! 123!!!!!!!!!!!!!!!!!!!!!!";
	constexpr std::string_view lower = "45 hello world! 123!!!!!!!!!!!!!!!!!!!!!!";

	CONSTEVAL_CHECK( mclo::compare_ignore_case( upper, lower ) == 0 );
}

TEST_CASE(
	"long strings differing at non-letter or letter, compare_ignore_case, orders lexicographically",
	"[string][compare_ignore_case]"
)
{
	constexpr std::string_view a = "HELLO WORLD!!!!!!!!!!!!!!!!!!!!!!!";
	constexpr std::string_view b = "hello world?!!!!!!!!!!!!!!!!!!!!!!";
	constexpr std::string_view c = "YELLO WORLD!!!!!!!!!!!!!!!!!!!!!!";
	constexpr std::string_view d = "hello world!!!!!!!!!!!!!!!!!!!!!!";

	CONSTEVAL_CHECK( mclo::compare_ignore_case( a, b ) < 0 );
	CONSTEVAL_CHECK( mclo::compare_ignore_case( b, a ) > 0 );
	CONSTEVAL_CHECK( mclo::compare_ignore_case( c, d ) > 0 );
	CONSTEVAL_CHECK( mclo::compare_ignore_case( d, c ) < 0 );
}

TEST_CASE(
	"characters between Z and a, compare_ignore_case, matches across short long and constexpr paths",
	"[string][compare_ignore_case]"
)
{
	// '_' (95) lies between 'Z' (90) and 'a' (97); under lowercase folding, '_' < 'a' in both scalar and SIMD
	constexpr std::string_view short_underscore = "_";
	constexpr std::string_view short_letter = "A";
	constexpr std::string_view long_underscore = "_01234567890123456789012345678901";
	constexpr std::string_view long_letter = "A01234567890123456789012345678901";

	CONSTEVAL_CHECK( mclo::compare_ignore_case( short_underscore, short_letter ) < 0 );
	CONSTEVAL_CHECK( mclo::compare_ignore_case( short_letter, short_underscore ) > 0 );
	CONSTEVAL_CHECK( mclo::compare_ignore_case( long_underscore, long_letter ) < 0 );
	CONSTEVAL_CHECK( mclo::compare_ignore_case( long_letter, long_underscore ) > 0 );
}

TEST_CASE(
	"non-ASCII high-bit bytes, compare_ignore_case, sort after ASCII like std::string_view",
	"[string][compare_ignore_case]"
)
{
	constexpr std::string_view ascii_short = "z";
	constexpr std::string_view utf8_short = "\xC3";
	constexpr std::string_view ascii_long = "z01234567890123456789012345678901";
	constexpr std::string_view utf8_long = "\xC3"
										   "01234567890123456789012345678901";

	CONSTEVAL_CHECK( mclo::compare_ignore_case( ascii_short, utf8_short ) < 0 );
	CONSTEVAL_CHECK( mclo::compare_ignore_case( utf8_short, ascii_short ) > 0 );
	CONSTEVAL_CHECK( mclo::compare_ignore_case( ascii_long, utf8_long ) < 0 );
	CONSTEVAL_CHECK( mclo::compare_ignore_case( utf8_long, ascii_long ) > 0 );
}

TEST_CASE(
	"equal_ignore_case, matching differing length and empty strings, returns expected result",
	"[string][compare_ignore_case]"
)
{
	constexpr std::string_view upper = "45 HELLO WORLD! 123!!!!!!!!!!!!!!!!!!!!!!";
	constexpr std::string_view lower = "45 hello world! 123!!!!!!!!!!!!!!!!!!!!!!";
	constexpr std::string_view diff = "45 hello world? 123!!!!!!!!!!!!!!!!!!!!!!";
	constexpr std::string_view longer = "hello world";
	constexpr std::string_view shorter = "hello";
	constexpr std::string_view empty;

	CONSTEVAL_CHECK( mclo::equal_ignore_case( upper, lower ) );
	CONSTEVAL_CHECK_FALSE( mclo::equal_ignore_case( upper, diff ) );
	CONSTEVAL_CHECK_FALSE( mclo::equal_ignore_case( longer, shorter ) );
	CONSTEVAL_CHECK_FALSE( mclo::equal_ignore_case( shorter, longer ) );
	CONSTEVAL_CHECK( mclo::equal_ignore_case( empty, empty ) );
}

TEST_CASE( "case-insensitive comparison functors, evaluate equality and ordering", "[string][compare_ignore_case]" )
{
	constexpr mclo::string_equal_to_ignore_case equal;
	constexpr mclo::string_not_equal_to_ignore_case not_equal;
	constexpr mclo::string_less_ignore_case less;
	constexpr mclo::string_greater_ignore_case greater;
	constexpr mclo::string_less_equal_ignore_case less_equal;
	constexpr mclo::string_greater_equal_ignore_case greater_equal;

	CONSTEVAL_CHECK( equal( "HELLO", "hello" ) );
	CONSTEVAL_CHECK_FALSE( equal( "HELLO", "world" ) );
	CONSTEVAL_CHECK_FALSE( not_equal( "HELLO", "hello" ) );
	CONSTEVAL_CHECK( not_equal( "HELLO", "world" ) );

	CONSTEVAL_CHECK( less( "apple", "BANANA" ) );
	CONSTEVAL_CHECK_FALSE( less( "APPLE", "apple" ) );
	CONSTEVAL_CHECK( greater( "BANANA", "apple" ) );
	CONSTEVAL_CHECK_FALSE( greater( "apple", "APPLE" ) );
	CONSTEVAL_CHECK( less_equal( "APPLE", "apple" ) );
	CONSTEVAL_CHECK( less_equal( "apple", "BANANA" ) );
	CONSTEVAL_CHECK( greater_equal( "APPLE", "apple" ) );
	CONSTEVAL_CHECK( greater_equal( "BANANA", "apple" ) );
}
