#include <catch2/catch_test_macros.hpp>

#include "mclo/string/string_buffer.hpp"
#include "mclo/string/string_buffer_io.hpp"

#include <concepts>
#include <iomanip>
#include <sstream>
#include <stdexcept>

static_assert( !std::equality_comparable_with<mclo::string_buffer<16>, int> );
static_assert( requires( const mclo::string_buffer<16>& a, const mclo::string_buffer<32>& b ) {
	{ a == b } -> std::same_as<bool>;
	{ b == a } -> std::same_as<bool>;
	a <=> b;
	b <=> a;
} );

TEST_CASE( "string_buffer from literal", "[string_buffer]" )
{
	SECTION( "Compile time" )
	{
		constexpr mclo::basic_string_buffer str( "hello" );
		STATIC_CHECK( str == "hello" );
	}
	SECTION( "Run time" )
	{
		mclo::basic_string_buffer str( "hello" );
		CHECK( str == "hello" );
	}
}

TEST_CASE( "string_buffer", "[string_buffer]" )
{
	mclo::string_buffer<64> str( "hello 123" );

	CHECK( str >= "hello" );
	CHECK( "hello" < str );
}

TEST_CASE( "string_buffer input streaming", "[string_buffer]" )
{
	std::istringstream stream( "hello to the world" );
	mclo::string_buffer<64> str;

	stream >> str;

	CHECK( str == "hello" );
}

TEST_CASE( "string_buffer output streaming", "[string_buffer]" )
{
	std::ostringstream stream;
	mclo::string_buffer<64> str( "hello to the world" );

	stream << str;

	CHECK( stream.str() == "hello to the world" );
}

TEST_CASE( "string_buffer swap", "[string_buffer]" )
{
	mclo::string_buffer<64> str( "hello 123" );
	mclo::string_buffer<64> str2( "goodbye 987" );

	str.swap( str2 );

	CHECK( str2 == "hello 123" );
	CHECK( str == "goodbye 987" );

	using std::swap;
	swap( str, str2 );

	CHECK( str == "hello 123" );
	CHECK( str2 == "goodbye 987" );
}

TEST_CASE( "string_buffer std::format", "[string_buffer]" )
{
	mclo::string_buffer<64> str( "hello to the world" );

	const std::string formatted = std::format( "{:-^22}", str );

	CHECK( formatted == "--hello to the world--" );
}

#ifdef __cpp_lib_starts_ends_with
TEST_CASE( "string_buffer starts_with", "[string_buffer]" )
{
	const mclo::string_buffer<64> str( "hello to the world" );

	// View
	std::string_view other = "hel";
	CHECK( str.starts_with( other ) );

	other.remove_prefix( 1 );
	CHECK( !str.starts_with( other ) );

	// Character
	CHECK( str.starts_with( 'h' ) );
	CHECK( !str.starts_with( 'H' ) );

	// Null terminated string
	CHECK( str.starts_with( "hell" ) );
	CHECK( !str.starts_with( "ello" ) );
}

TEST_CASE( "string_buffer ends_with", "[string_buffer]" )
{
	const mclo::string_buffer<64> str( "hello to the world" );

	// View
	std::string_view other = "the world";
	CHECK( str.ends_with( other ) );

	other.remove_suffix( 1 );
	CHECK( !str.ends_with( other ) );

	// Character
	CHECK( str.ends_with( 'd' ) );
	CHECK( !str.ends_with( 'D' ) );

	// Null terminated string
	CHECK( str.ends_with( "the world" ) );
	CHECK( !str.ends_with( "the worl" ) );
}
#endif

#ifdef __cpp_lib_string_contains
TEST_CASE( "string_buffer contains", "[string_buffer]" )
{
	const mclo::string_buffer<64> str( "hello to the world" );

	// View
	CHECK( str.contains( std::string_view( "the world" ) ) );
	CHECK( str.contains( std::string_view( "he worl" ) ) );
	CHECK( !str.contains( std::string_view( "yeet" ) ) );

	// Character
	CHECK( str.contains( 'h' ) );
	CHECK( !str.contains( 'D' ) );

	// Null terminated string
	CHECK( str.contains( "the world" ) );
	CHECK( str.contains( "he worl" ) );
	CHECK( !str.contains( "yeet" ) );
}
#endif

TEST_CASE( "string_buffer with contents, front back at and crend, return expected characters", "[string_buffer]" )
{
	mclo::string_buffer<64> str( "hello" );

	CHECK( str.front() == 'h' );
	CHECK( str.back() == 'o' );
	CHECK( str.at( 1 ) == 'e' );
	CHECK_THROWS_AS( ( void )str.at( 5 ), std::out_of_range );
	CHECK( std::string( str.crbegin(), str.crend() ) == "olleh" );
}

TEST_CASE( "string_buffer, append and operator+= up to exact max_string_size, fills buffer cleanly", "[string_buffer]" )
{
	mclo::string_buffer<6> str( "he" );

	str.append( "ll" );
	str += 'o';

	CHECK( str == "hello" );
	CHECK( str.size() == str.max_size() );
	CHECK( str.c_str()[ 5 ] == '\0' );
}

TEST_CASE(
	"string_buffer, self-aliasing assign from substring view, preserves characters without corruption",
	"[string_buffer]"
)
{
	mclo::string_buffer<32> str( "abcdef" );

	str.assign( std::string_view( str ).substr( 2 ) );

	CHECK( str == "cdef" );
}

TEST_CASE(
	"string_buffers of different capacities, equality and three-way comparisons, compare without ambiguity",
	"[string_buffer]"
)
{
	const mclo::string_buffer<16> small_buf( "alpha" );
	const mclo::string_buffer<32> large_same( "alpha" );
	const mclo::string_buffer<32> large_greater( "beta" );

	CHECK( small_buf == large_same );
	CHECK( large_same == small_buf );
	CHECK( small_buf != large_greater );
	CHECK( small_buf < large_greater );
	CHECK( large_greater > small_buf );
}

TEST_CASE( "wstring_buffer, std::format with wide format string, formats correctly", "[string_buffer]" )
{
	const mclo::wstring_buffer<32> str( L"wide" );

	const std::wstring formatted = std::format( L"[{}]", str );

	CHECK( formatted == L"[wide]" );
}

TEST_CASE(
	"string_buffer input streaming with width and capacity limits, stops without consuming extra characters",
	"[string_buffer]"
)
{
	std::istringstream stream( "abcdefg" );
	mclo::string_buffer<5> buf;

	stream >> std::setw( 3 ) >> buf;
	CHECK( buf == "abc" );
	CHECK( stream.good() );

	stream >> buf;
	CHECK( buf == "defg" );
	CHECK( stream.good() );
}
