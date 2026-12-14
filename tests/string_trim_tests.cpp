#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include "mclo/meta/type_aliases.hpp"
#include "mclo/string/trim.hpp"

#include <concepts>
#include <string>
#include <string_view>

static_assert( std::same_as<mclo::string_view_t<const char*>, std::string_view> );
static_assert( std::same_as<mclo::string_view_t<const char* const>, std::string_view> );
static_assert( std::same_as<mclo::string_view_t<const std::string&>, std::string_view> );
static_assert( std::same_as<mclo::string_view_t<char ( & )[ 6 ]>, std::string_view> );
static_assert( std::same_as<mclo::string_view_t<const wchar_t ( & )[ 4 ]>, std::wstring_view> );
static_assert( std::same_as<mclo::string_char_t<const std::wstring&>, wchar_t> );

TEMPLATE_LIST_TEST_CASE(
	"string with leading whitespace, trim_front, strips only leading whitespace",
	"[string][trim]",
	mclo::meta::char_types
)
{
	static constexpr auto with_spaces = mclo::transcode_ascii_literal<TestType>( "  \n leading spaces\n  " );
	static constexpr auto without_spaces = mclo::transcode_ascii_literal<TestType>( "no leading spaces\n  " );
	static constexpr auto all_spaces = mclo::transcode_ascii_literal<TestType>( " \t\n\r\v\f " );

	STATIC_CHECK( mclo::trim_front( with_spaces ) == mclo::transcode_ascii_literal<TestType>( "leading spaces\n  " ) );
	STATIC_CHECK(
		mclo::trim_front( without_spaces ) == mclo::transcode_ascii_literal<TestType>( "no leading spaces\n  " )
	);
	STATIC_CHECK( mclo::trim_front( all_spaces ).empty() );
}

TEMPLATE_LIST_TEST_CASE(
	"string with trailing whitespace, trim_back, strips only trailing whitespace",
	"[string][trim]",
	mclo::meta::char_types
)
{
	static constexpr auto with_spaces = mclo::transcode_ascii_literal<TestType>( "  \n trailing spaces  \n" );
	static constexpr auto without_spaces = mclo::transcode_ascii_literal<TestType>( "  \n no trailing spaces" );
	static constexpr auto all_spaces = mclo::transcode_ascii_literal<TestType>( " \t\n\r\v\f " );

	STATIC_CHECK( mclo::trim_back( with_spaces ) == mclo::transcode_ascii_literal<TestType>( "  \n trailing spaces" ) );
	STATIC_CHECK(
		mclo::trim_back( without_spaces ) == mclo::transcode_ascii_literal<TestType>( "  \n no trailing spaces" )
	);
	STATIC_CHECK( mclo::trim_back( all_spaces ).empty() );
}

TEMPLATE_LIST_TEST_CASE(
	"string with surrounding whitespace, trim, strips both ends", "[string][trim]", mclo::meta::char_types
)
{
	static constexpr auto both = mclo::transcode_ascii_literal<TestType>( " \n  all spaces   \n" );
	static constexpr auto trailing_only = mclo::transcode_ascii_literal<TestType>( "no leading spaces  \n " );
	static constexpr auto leading_only = mclo::transcode_ascii_literal<TestType>( " \n   no trailing spaces" );
	static constexpr auto none = mclo::transcode_ascii_literal<TestType>( "no spaces" );
	static constexpr auto all_spaces = mclo::transcode_ascii_literal<TestType>( " \t\n\r " );

	STATIC_CHECK( mclo::trim( both ) == mclo::transcode_ascii_literal<TestType>( "all spaces" ) );
	STATIC_CHECK( mclo::trim( trailing_only ) == mclo::transcode_ascii_literal<TestType>( "no leading spaces" ) );
	STATIC_CHECK( mclo::trim( leading_only ) == mclo::transcode_ascii_literal<TestType>( "no trailing spaces" ) );
	STATIC_CHECK( mclo::trim( none ) == mclo::transcode_ascii_literal<TestType>( "no spaces" ) );
	STATIC_CHECK( mclo::trim( all_spaces ).empty() );
}
