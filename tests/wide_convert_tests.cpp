#include <catch2/catch_test_macros.hpp>

#include "mclo/string/wide_convert.hpp"

#include <system_error>

TEST_CASE( "Convert UTF-8 string to wide string", "[string]" )
{
	const std::string utf8_str = "Hello, World!";
	const std::wstring wide_str = mclo::to_wstring( utf8_str );
	CHECK( wide_str == L"Hello, World!" );
}

TEST_CASE( "Convert empty UTF-8 string to wide string", "[string]" )
{
	const std::string utf8_str;
	const std::wstring wide_str = mclo::to_wstring( utf8_str );
	CHECK( wide_str == L"" );
}

TEST_CASE( "Convert wide string to UTF-8 string", "[string]" )
{
	const std::wstring wide_str = L"Hello, World!";
	const std::string utf8_str = mclo::from_wstring( wide_str );
	CHECK( utf8_str == "Hello, World!" );
}

TEST_CASE( "Convert empty wide string to UTF-8 string", "[string]" )
{
	const std::wstring wide_str;
	const std::string utf8_str = mclo::from_wstring( wide_str );
	CHECK( utf8_str == "" );
}

TEST_CASE( "Round-trip UTF-8 to wide and back", "[string]" )
{
	const std::string utf8_str = "Hello, World!";
	CHECK( mclo::from_wstring( mclo::to_wstring( utf8_str ) ) == utf8_str );
}

TEST_CASE( "multibyte UTF-8 including non-BMP emoji, round-trips through wide string", "[string]" )
{
	// "café 🚀 日本語"
	const std::string utf8_str = "caf\xC3\xA9 \xF0\x9F\x9A\x80 \xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E";

	const std::wstring wide_str = mclo::to_wstring( utf8_str );
	const std::string round_tripped = mclo::from_wstring( wide_str );

	CHECK( round_tripped == utf8_str );
}

TEST_CASE( "non-null-terminated string_view substring, to_wstring and from_wstring, convert only slice", "[string]" )
{
	const std::string storage = "prefix_hello_suffix";
	const std::string_view slice( storage.data() + 7, 5 );

	const std::wstring wide_slice = mclo::to_wstring( slice );
	CHECK( wide_slice == L"hello" );

	const std::wstring wide_storage = L"prefix_hello_suffix";
	const std::wstring_view wide_sub( wide_storage.data() + 7, 5 );
	CHECK( mclo::from_wstring( wide_sub ) == "hello" );
}

TEST_CASE( "invalid UTF-8 sequence, to_wstring, throws std::system_error", "[string]" )
{
	const std::string invalid_utf8 = "\xFF\xFE";

	CHECK_THROWS_AS( ( void )mclo::to_wstring( invalid_utf8 ), std::system_error );
}

TEST_CASE( "string with embedded null characters, to_wstring and from_wstring, preserves full length", "[string]" )
{
	const std::string with_null( "a\0b", 3 );

	const std::wstring wide = mclo::to_wstring( with_null );
	CHECK( wide.size() == 3 );
	CHECK( wide[ 0 ] == L'a' );
	CHECK( wide[ 1 ] == L'\0' );
	CHECK( wide[ 2 ] == L'b' );

	const std::string narrow = mclo::from_wstring( wide );
	CHECK( narrow == with_null );
}
