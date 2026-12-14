#include "consteval_check.hpp"

#include "mclo/numeric/align.hpp"
#include "mclo/numeric/log2.hpp"
#include "mclo/numeric/math.hpp"
#include "mclo/numeric/pow10.hpp"
#include "mclo/numeric/pow2.hpp"

TEST_CASE( "ceil_divide", "[math]" )
{
	CONSTEVAL_CHECK( mclo::ceil_divide( 6, 4 ) == 2 );
	CONSTEVAL_CHECK( mclo::ceil_divide( 6, -4 ) == -1 );
	CONSTEVAL_CHECK( mclo::ceil_divide( -6, 4 ) == -1 );
	CONSTEVAL_CHECK( mclo::ceil_divide( -6, -4 ) == 2 );
	CONSTEVAL_CHECK( mclo::ceil_divide( 6u, 4u ) == 2u );
}

TEST_CASE( "round_down_to_multiple_of", "[math]" )
{
	CONSTEVAL_CHECK( mclo::round_down_to_multiple_of( 6, 4 ) == 4 );
	CONSTEVAL_CHECK( mclo::round_down_to_multiple_of( 6, -4 ) == 4 );
	CONSTEVAL_CHECK( mclo::round_down_to_multiple_of( -6, 4 ) == -4 );
	CONSTEVAL_CHECK( mclo::round_down_to_multiple_of( -6, -4 ) == -4 );
}

TEST_CASE( "floor_to_int float", "[math]" )
{
	CONSTEVAL_CHECK( mclo::floor_to_int( 0.0f ) == 0 );
	CONSTEVAL_CHECK( mclo::floor_to_int( 1.0f ) == 1 );
	CONSTEVAL_CHECK( mclo::floor_to_int( 1.5f ) == 1 );
	CONSTEVAL_CHECK( mclo::floor_to_int( 1.9f ) == 1 );
	CONSTEVAL_CHECK( mclo::floor_to_int( -1.0f ) == -1 );
	CONSTEVAL_CHECK( mclo::floor_to_int( -1.5f ) == -2 );
	CONSTEVAL_CHECK( mclo::floor_to_int( -1.9f ) == -2 );
	CONSTEVAL_CHECK( mclo::floor_to_int( -0.1f ) == -1 );
	CONSTEVAL_CHECK( mclo::floor_to_int( 2.0f ) == 2 );
}

TEST_CASE( "ceil_to_int float", "[math]" )
{
	CONSTEVAL_CHECK( mclo::ceil_to_int( 0.0f ) == 0 );
	CONSTEVAL_CHECK( mclo::ceil_to_int( 1.0f ) == 1 );
	CONSTEVAL_CHECK( mclo::ceil_to_int( 1.5f ) == 2 );
	CONSTEVAL_CHECK( mclo::ceil_to_int( 1.1f ) == 2 );
	CONSTEVAL_CHECK( mclo::ceil_to_int( -1.0f ) == -1 );
	CONSTEVAL_CHECK( mclo::ceil_to_int( -1.5f ) == -1 );
	CONSTEVAL_CHECK( mclo::ceil_to_int( -1.9f ) == -1 );
	CONSTEVAL_CHECK( mclo::ceil_to_int( -0.1f ) == 0 );
	CONSTEVAL_CHECK( mclo::ceil_to_int( 2.0f ) == 2 );
}

TEST_CASE( "floor_to_int double", "[math]" )
{
	CONSTEVAL_CHECK( mclo::floor_to_int( 0.0 ) == 0 );
	CONSTEVAL_CHECK( mclo::floor_to_int( 1.0 ) == 1 );
	CONSTEVAL_CHECK( mclo::floor_to_int( 1.5 ) == 1 );
	CONSTEVAL_CHECK( mclo::floor_to_int( 1.9 ) == 1 );
	CONSTEVAL_CHECK( mclo::floor_to_int( -1.0 ) == -1 );
	CONSTEVAL_CHECK( mclo::floor_to_int( -1.5 ) == -2 );
	CONSTEVAL_CHECK( mclo::floor_to_int( -1.9 ) == -2 );
	CONSTEVAL_CHECK( mclo::floor_to_int( -0.1 ) == -1 );
	CONSTEVAL_CHECK( mclo::floor_to_int( 2.0 ) == 2 );
}

TEST_CASE( "ceil_to_int double", "[math]" )
{
	CONSTEVAL_CHECK( mclo::ceil_to_int( 0.0 ) == 0 );
	CONSTEVAL_CHECK( mclo::ceil_to_int( 1.0 ) == 1 );
	CONSTEVAL_CHECK( mclo::ceil_to_int( 1.5 ) == 2 );
	CONSTEVAL_CHECK( mclo::ceil_to_int( 1.1 ) == 2 );
	CONSTEVAL_CHECK( mclo::ceil_to_int( -1.0 ) == -1 );
	CONSTEVAL_CHECK( mclo::ceil_to_int( -1.5 ) == -1 );
	CONSTEVAL_CHECK( mclo::ceil_to_int( -1.9 ) == -1 );
	CONSTEVAL_CHECK( mclo::ceil_to_int( -0.1 ) == 0 );
	CONSTEVAL_CHECK( mclo::ceil_to_int( 2.0 ) == 2 );
}

TEST_CASE( "log2_floor", "[math]" )
{
	CONSTEVAL_CHECK( mclo::log2_floor( 1u ) == 0 );
	CONSTEVAL_CHECK( mclo::log2_floor( 2u ) == 1 );
	CONSTEVAL_CHECK( mclo::log2_floor( 3u ) == 1 );
	CONSTEVAL_CHECK( mclo::log2_floor( 4u ) == 2 );
	CONSTEVAL_CHECK( mclo::log2_floor( 5u ) == 2 );
	CONSTEVAL_CHECK( mclo::log2_floor( 8u ) == 3 );
}

TEST_CASE( "log2_ceil", "[math]" )
{
	CONSTEVAL_CHECK( mclo::log2_ceil( 1u ) == 0 );
	CONSTEVAL_CHECK( mclo::log2_ceil( 2u ) == 1 );
	CONSTEVAL_CHECK( mclo::log2_ceil( 3u ) == 2 );
	CONSTEVAL_CHECK( mclo::log2_ceil( 4u ) == 2 );
	CONSTEVAL_CHECK( mclo::log2_ceil( 5u ) == 3 );
	CONSTEVAL_CHECK( mclo::log2_ceil( 8u ) == 3 );
}

TEST_CASE( "pow2", "[math]" )
{
	CONSTEVAL_CHECK( mclo::pow2( 0u ) == 1 );
	CONSTEVAL_CHECK( mclo::pow2( 1u ) == 2 );
	CONSTEVAL_CHECK( mclo::pow2( 2u ) == 4 );
	CONSTEVAL_CHECK( mclo::pow2( 8u ) == 256 );
}

TEST_CASE( "is_pow2", "[math]" )
{
	CONSTEVAL_CHECK_FALSE( mclo::is_pow2( 0u ) );
	CONSTEVAL_CHECK( mclo::is_pow2( 1u ) );
	CONSTEVAL_CHECK( mclo::is_pow2( 2u ) );
	CONSTEVAL_CHECK_FALSE( mclo::is_pow2( 3u ) );
	CONSTEVAL_CHECK( mclo::is_pow2( 4u ) );
	CONSTEVAL_CHECK( mclo::is_pow2( 256u ) );
	CONSTEVAL_CHECK_FALSE( mclo::is_pow2( 99u ) );
}

TEST_CASE( "pow10", "[math]" )
{
	CONSTEVAL_CHECK( mclo::pow10( 0u ) == 1ull );
	CONSTEVAL_CHECK( mclo::pow10( 1u ) == 10ull );
	CONSTEVAL_CHECK( mclo::pow10( 2u ) == 100ull );
	CONSTEVAL_CHECK( mclo::pow10( 8u ) == 100000000ull );
	CONSTEVAL_CHECK( mclo::pow10( 11u ) == 100000000000ull );
	CONSTEVAL_CHECK( mclo::pow10( 19u ) == 10000000000000000000ull );
}

TEST_CASE( "align_up", "[math]" )
{
	CONSTEVAL_CHECK( mclo::align_up( 0u, 4u ) == 0u );
	CONSTEVAL_CHECK( mclo::align_up( 1u, 4u ) == 4u );
	CONSTEVAL_CHECK( mclo::align_up( 2u, 4u ) == 4u );
	CONSTEVAL_CHECK( mclo::align_up( 3u, 4u ) == 4u );
	CONSTEVAL_CHECK( mclo::align_up( 4u, 4u ) == 4u );
	CONSTEVAL_CHECK( mclo::align_up( 5u, 4u ) == 8u );
	CONSTEVAL_CHECK( mclo::align_up( 7u, 8u ) == 8u );
	CONSTEVAL_CHECK( mclo::align_up( 9u, 8u ) == 16u );
}

TEST_CASE( "align_down", "[math]" )
{
	CONSTEVAL_CHECK( mclo::align_down( 0u, 4u ) == 0u );
	CONSTEVAL_CHECK( mclo::align_down( 1u, 4u ) == 0u );
	CONSTEVAL_CHECK( mclo::align_down( 2u, 4u ) == 0u );
	CONSTEVAL_CHECK( mclo::align_down( 3u, 4u ) == 0u );
	CONSTEVAL_CHECK( mclo::align_down( 4u, 4u ) == 4u );
	CONSTEVAL_CHECK( mclo::align_down( 5u, 4u ) == 4u );
	CONSTEVAL_CHECK( mclo::align_down( 7u, 8u ) == 0u );
	CONSTEVAL_CHECK( mclo::align_down( 9u, 8u ) == 8u );
}

TEST_CASE( "is_aligned", "[math]" )
{
	CONSTEVAL_CHECK( mclo::is_aligned( 0u, 4u ) );
	CONSTEVAL_CHECK( !mclo::is_aligned( 1u, 4u ) );
	CONSTEVAL_CHECK( !mclo::is_aligned( 2u, 4u ) );
	CONSTEVAL_CHECK( !mclo::is_aligned( 3u, 4u ) );
	CONSTEVAL_CHECK( mclo::is_aligned( 4u, 4u ) );
	CONSTEVAL_CHECK( !mclo::is_aligned( 5u, 4u ) );
	CONSTEVAL_CHECK( mclo::is_aligned( 8u, 8u ) );
	CONSTEVAL_CHECK( !mclo::is_aligned( 9u, 8u ) );
}

TEST_CASE( "narrow uint8_t and uint16_t types, log2 pow2 and align helpers, compile and evaluate cleanly", "[math]" )
{
	CONSTEVAL_CHECK( mclo::log2_ceil( std::uint8_t( 1 ) ) == std::uint8_t( 0 ) );
	CONSTEVAL_CHECK( mclo::log2_ceil( std::uint8_t( 5 ) ) == std::uint8_t( 3 ) );
	CONSTEVAL_CHECK( mclo::log2_ceil( std::uint16_t( 9 ) ) == std::uint16_t( 4 ) );
	CONSTEVAL_CHECK( mclo::pow2( std::uint8_t( 3 ) ) == std::uint8_t( 8 ) );
	CONSTEVAL_CHECK( mclo::divide_pow2( std::uint8_t( 20 ), std::uint8_t( 2 ) ) == std::uint8_t( 5 ) );
	CONSTEVAL_CHECK( mclo::align_up( std::uint8_t( 5 ), std::uint8_t( 4 ) ) == std::uint8_t( 8 ) );
	CONSTEVAL_CHECK( mclo::align_down( std::uint8_t( 7 ), std::uint8_t( 4 ) ) == std::uint8_t( 4 ) );
}
