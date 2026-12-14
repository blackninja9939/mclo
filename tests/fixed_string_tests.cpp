#include <catch2/catch_test_macros.hpp>

#include "mclo/string/fixed_string.hpp"
#include "mclo/string/hash.hpp"
#include "mclo/string/trim.hpp"

#include <string_view>

namespace
{
	template <mclo::fixed_string Str>
	struct nttp_holder
	{
		static constexpr std::string_view value = Str;
	};
}

TEST_CASE( "fixed_string from literal, CTAD and accessors, exposes exact characters", "[string][fixed_string]" )
{
	constexpr mclo::fixed_string str( "hello" );

	STATIC_CHECK( str.size() == 5 );
	STATIC_CHECK_FALSE( str.empty() );
	STATIC_CHECK( std::string_view( str ) == "hello" );
	STATIC_CHECK( str.data()[ 0 ] == 'h' );
	STATIC_CHECK( std::string_view( str.begin(), str.end() ) == "hello" );
}

TEST_CASE( "fixed_string as NTTP, template instantiation, preserves string contents", "[string][fixed_string]" )
{
	STATIC_CHECK( nttp_holder<"compile_time">::value == "compile_time" );
	STATIC_CHECK( nttp_holder<"">::value.empty() );
}

TEST_CASE(
	"fixed_string from string_view, explicit construction and comparison, orders lexicographically",
	"[string][fixed_string]"
)
{
	constexpr mclo::fixed_string<3> a( std::string_view( "abc" ) );
	constexpr mclo::fixed_string<3> b( std::string_view( "abd" ) );
	constexpr mclo::fixed_string<3> a_copy( "abc" );

	STATIC_CHECK( a == a_copy );
	STATIC_CHECK( a != b );
	STATIC_CHECK( a < b );
	STATIC_CHECK( b > a );
}

TEST_CASE( "empty fixed_string, default construction, has zero size", "[string][fixed_string]" )
{
	constexpr mclo::fixed_string<0> empty_str;

	STATIC_CHECK( empty_str.empty() );
	STATIC_CHECK( empty_str.size() == 0 );
	STATIC_CHECK( std::string_view( empty_str ).empty() );
}

TEST_CASE( "fixed_string, string_view_t trim and string_hash, interoperate cleanly", "[string][fixed_string]" )
{
	static constexpr mclo::fixed_string padded( "  hi  " );

	STATIC_CHECK( std::same_as<mclo::string_view_t<decltype( padded )>, std::string_view> );
	STATIC_CHECK( mclo::trim( padded ) == "hi" );
	STATIC_CHECK( mclo::string_hash( padded ) == mclo::string_hash( "  hi  " ) );
}
