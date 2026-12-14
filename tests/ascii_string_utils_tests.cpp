#include <catch2/catch_test_macros.hpp>

#include "mclo/string/ascii_string_utils.hpp"
#include "mclo/string/string_buffer.hpp"

#include <cctype>
#include <list>
#include <span>
#include <string>
#include <string_view>

namespace
{
	constexpr std::string_view lorem_ipsum_mixed =
		"LoReM IpSuM DoLoR SiT AmEt, CoNsEcTeTuR AdIpIsCiNg eLiT. vEsTiBuLuM NoN FeLiS.";

	constexpr std::string_view lorem_ipsum_lower =
		"lorem ipsum dolor sit amet, consectetur adipiscing elit. vestibulum non felis.";

	constexpr std::string_view lorem_ipsum_upper =
		"LOREM IPSUM DOLOR SIT AMET, CONSECTETUR ADIPISCING ELIT. VESTIBULUM NON FELIS.";
}

TEST_CASE(
	"all 8-bit values, ASCII classification predicates, match C locale definitions", "[string][ascii_string_utils]"
)
{
	for ( int i = 0; i < 256; ++i )
	{
		const char c = static_cast<char>( i );
		const bool ascii = i <= 127;

		CHECK( mclo::is_ascii( c ) == ascii );
		CHECK( mclo::is_print( c ) == ( ascii && std::isprint( i ) != 0 ) );
		CHECK( mclo::is_whitespace( c ) == ( ascii && std::isspace( i ) != 0 ) );
		CHECK( mclo::is_punct( c ) == ( ascii && std::ispunct( i ) != 0 ) );
		CHECK( mclo::is_digit( c ) == ( ascii && std::isdigit( i ) != 0 ) );
		CHECK( mclo::is_uppercase_letter( c ) == ( ascii && std::isupper( i ) != 0 ) );
		CHECK( mclo::is_lowercase_letter( c ) == ( ascii && std::islower( i ) != 0 ) );
		CHECK( mclo::is_letter( c ) == ( ascii && std::isalpha( i ) != 0 ) );
		CHECK( mclo::is_alphanumeric( c ) == ( ascii && std::isalnum( i ) != 0 ) );
	}
}

TEST_CASE(
	"all 8-bit values, single-char to_upper and to_lower, fold only ASCII letters", "[string][ascii_string_utils]"
)
{
	for ( int i = 0; i < 256; ++i )
	{
		const char c = static_cast<char>( i );
		const char expected_upper = ( i >= 'a' && i <= 'z' ) ? static_cast<char>( i - ( 'a' - 'A' ) ) : c;
		const char expected_lower = ( i >= 'A' && i <= 'Z' ) ? static_cast<char>( i + ( 'a' - 'A' ) ) : c;

		CHECK( mclo::to_upper( c ) == expected_upper );
		CHECK( mclo::to_lower( c ) == expected_lower );
	}
}

TEST_CASE(
	"mixed-case string, to_lower runtime overloads, converts all ASCII uppercase letters",
	"[string][ascii_string_utils]"
)
{
	std::string string( lorem_ipsum_mixed );

	SECTION( "Container" )
	{
		mclo::to_lower( string );
		CHECK( string == lorem_ipsum_lower );
	}
	SECTION( "Iterators" )
	{
		mclo::to_lower( string.begin(), string.end() );
		CHECK( string == lorem_ipsum_lower );
	}
	SECTION( "Pointers" )
	{
		mclo::to_lower( string.data(), string.data() + string.size() );
		CHECK( string == lorem_ipsum_lower );
	}
}

TEST_CASE(
	"mixed-case string, to_lower compile time, converts all ASCII uppercase letters", "[string][ascii_string_utils]"
)
{
	constexpr auto container_result = []() constexpr {
		mclo::string_buffer<128> string( lorem_ipsum_mixed );
		mclo::to_lower( string );
		return string;
	}();
	constexpr auto iterator_result = []() constexpr {
		mclo::string_buffer<128> string( lorem_ipsum_mixed );
		mclo::to_lower( string.begin(), string.end() );
		return string;
	}();
	constexpr auto pointer_result = []() constexpr {
		mclo::string_buffer<128> string( lorem_ipsum_mixed );
		mclo::to_lower( string.data(), string.data() + string.size() );
		return string;
	}();

	STATIC_CHECK( std::string_view( container_result ) == lorem_ipsum_lower );
	STATIC_CHECK( std::string_view( iterator_result ) == lorem_ipsum_lower );
	STATIC_CHECK( std::string_view( pointer_result ) == lorem_ipsum_lower );
}

TEST_CASE(
	"mixed-case string, to_upper runtime overloads, converts all ASCII lowercase letters",
	"[string][ascii_string_utils]"
)
{
	std::string string( lorem_ipsum_mixed );

	SECTION( "Container" )
	{
		mclo::to_upper( string );
		CHECK( string == lorem_ipsum_upper );
	}
	SECTION( "Iterators" )
	{
		mclo::to_upper( string.begin(), string.end() );
		CHECK( string == lorem_ipsum_upper );
	}
	SECTION( "Pointers" )
	{
		mclo::to_upper( string.data(), string.data() + string.size() );
		CHECK( string == lorem_ipsum_upper );
	}
}

TEST_CASE(
	"mixed-case string, to_upper compile time, converts all ASCII lowercase letters", "[string][ascii_string_utils]"
)
{
	constexpr auto container_result = []() constexpr {
		mclo::string_buffer<128> string( lorem_ipsum_mixed );
		mclo::to_upper( string );
		return string;
	}();
	constexpr auto iterator_result = []() constexpr {
		mclo::string_buffer<128> string( lorem_ipsum_mixed );
		mclo::to_upper( string.begin(), string.end() );
		return string;
	}();
	constexpr auto pointer_result = []() constexpr {
		mclo::string_buffer<128> string( lorem_ipsum_mixed );
		mclo::to_upper( string.data(), string.data() + string.size() );
		return string;
	}();

	STATIC_CHECK( std::string_view( container_result ) == lorem_ipsum_upper );
	STATIC_CHECK( std::string_view( iterator_result ) == lorem_ipsum_upper );
	STATIC_CHECK( std::string_view( pointer_result ) == lorem_ipsum_upper );
}

TEST_CASE( "non-contiguous char list, to_upper and to_lower, fall back to scalar path", "[string][ascii_string_utils]" )
{
	std::list<char> chars( lorem_ipsum_mixed.begin(), lorem_ipsum_mixed.end() );

	mclo::to_upper( chars );
	CHECK( std::string( chars.begin(), chars.end() ) == lorem_ipsum_upper );

	mclo::to_lower( chars );
	CHECK( std::string( chars.begin(), chars.end() ) == lorem_ipsum_lower );
}

TEST_CASE(
	"rvalue borrowed span, to_upper and to_lower, modify underlying buffer in place", "[string][ascii_string_utils]"
)
{
	std::string str = "Hello, World!";

	mclo::to_upper( std::span<char>( str ) );
	CHECK( str == "HELLO, WORLD!" );

	mclo::to_lower( std::span<char>( str ) );
	CHECK( str == "hello, world!" );
}
