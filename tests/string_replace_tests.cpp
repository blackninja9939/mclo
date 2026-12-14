#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include "mclo/meta/type_aliases.hpp"
#include "mclo/string/replace.hpp"
#include "mclo/string/string_buffer.hpp"

#include <string>

TEMPLATE_LIST_TEST_CASE(
	"growing replacement, replace_all, replaces all non-overlapping matches",
	"[string][replace]",
	mclo::meta::char_types
)
{
	constexpr auto initial = mclo::transcode_ascii_literal<TestType>( "1.2.14.9" );
	constexpr auto what = mclo::transcode_ascii_literal<TestType>( "." );
	constexpr auto with = mclo::transcode_ascii_literal<TestType>( ".." );
	constexpr auto expected = mclo::transcode_ascii_literal<TestType>( "1..2..14..9" );
	std::basic_string<TestType> string( initial );

	mclo::replace_all( string, what, with );

	CHECK( string == expected );
}

TEMPLATE_LIST_TEST_CASE(
	"shrinking replacement, replace_all, compacts string in place", "[string][replace]", mclo::meta::char_types
)
{
	constexpr auto initial = mclo::transcode_ascii_literal<TestType>( "1..2..14..9" );
	constexpr auto what = mclo::transcode_ascii_literal<TestType>( ".." );
	constexpr auto with = mclo::transcode_ascii_literal<TestType>( "." );
	constexpr auto expected = mclo::transcode_ascii_literal<TestType>( "1.2.14.9" );
	std::basic_string<TestType> string( initial );

	mclo::replace_all( string, what, with );

	CHECK( string == expected );
}

TEMPLATE_LIST_TEST_CASE(
	"empty replacement, replace_all, deletes all occurrences", "[string][replace]", mclo::meta::char_types
)
{
	constexpr auto initial = mclo::transcode_ascii_literal<TestType>( "1.2.14.9" );
	constexpr auto what = mclo::transcode_ascii_literal<TestType>( "." );
	constexpr auto with = mclo::transcode_ascii_literal<TestType>( "" );
	constexpr auto expected = mclo::transcode_ascii_literal<TestType>( "12149" );
	std::basic_string<TestType> string( initial );

	mclo::replace_all( string, what, with );

	CHECK( string == expected );
}

TEMPLATE_LIST_TEST_CASE(
	"same-length replacement, replace_all, overwrites in place", "[string][replace]", mclo::meta::char_types
)
{
	constexpr auto initial = mclo::transcode_ascii_literal<TestType>( "foo-bar-foo" );
	constexpr auto what = mclo::transcode_ascii_literal<TestType>( "foo" );
	constexpr auto with = mclo::transcode_ascii_literal<TestType>( "baz" );
	constexpr auto expected = mclo::transcode_ascii_literal<TestType>( "baz-bar-baz" );
	std::basic_string<TestType> string( initial );

	mclo::replace_all( string, what, with );

	CHECK( string == expected );
}

TEMPLATE_LIST_TEST_CASE(
	"empty find pattern, replace_all, leaves string unchanged", "[string][replace]", mclo::meta::char_types
)
{
	constexpr auto initial = mclo::transcode_ascii_literal<TestType>( "1.2.14.9" );
	constexpr auto what = mclo::transcode_ascii_literal<TestType>( "" );
	constexpr auto with = mclo::transcode_ascii_literal<TestType>( ".." );
	std::basic_string<TestType> string( initial );

	mclo::replace_all( string, what, with );

	CHECK( string == initial );
}

TEST_CASE(
	"overlapping matches, replace_all, scans left to right without rescanning replacements", "[string][replace]"
)
{
	std::string string = "aaa";

	mclo::replace_all( string, "aa", "bbb" );

	CHECK( string == "bbba" );
}

TEST_CASE( "constexpr evaluation, replace_all, works at compile time", "[string][replace]" )
{
	constexpr bool matches = []() constexpr {
		std::string s = "a-b-c";
		mclo::replace_all( s, "-", "::" );
		mclo::replace_all( s, "::", "/" );
		return s == "a/b/c";
	}();

	STATIC_CHECK( matches );
}
