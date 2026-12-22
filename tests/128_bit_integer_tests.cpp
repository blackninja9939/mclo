#include <catch2/catch_test_macros.hpp>

#include "consteval_check.hpp"
#include "mclo/numeric/128_bit_integer.hpp"
#include "mclo/numeric/128_bit_integer_io.hpp"
#include "mclo/utility/scope_guard.hpp"

#include <bit>
#include <cfenv>
#include <cmath>
#include <compare>
#include <cstdint>
#include <format>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <unordered_set>

using namespace mclo::int128_literals;

static_assert( sizeof( mclo::uint128_t ) == 16 );
static_assert( alignof( mclo::uint128_t ) == 16 );
static_assert( std::is_trivially_copyable_v<mclo::uint128_t> );
static_assert( std::is_trivially_default_constructible_v<mclo::uint128_t> );
static_assert( std::three_way_comparable<mclo::uint128_t, std::strong_ordering> );

static_assert( sizeof( mclo::int128_t ) == 16 );
static_assert( alignof( mclo::int128_t ) == 16 );
static_assert( std::is_trivially_copyable_v<mclo::int128_t> );
static_assert( std::is_trivially_default_constructible_v<mclo::int128_t> );
static_assert( std::three_way_comparable<mclo::int128_t, std::strong_ordering> );

namespace
{
	struct throwing_streambuf : std::streambuf
	{
		int_type underflow() override
		{
			throw std::logic_error( "read failed" );
		}

		std::streamsize xsputn( const char*, std::streamsize ) override
		{
			throw std::logic_error( "write failed" );
		}
	};

	[[nodiscard]] constexpr std::uint64_t next_splitmix64( std::uint64_t& state ) noexcept
	{
		std::uint64_t z = ( state += 0x9e3779b97f4a7c15ULL );
		z = ( z ^ ( z >> 30 ) ) * 0xbf58476d1ce4e5b9ULL;
		z = ( z ^ ( z >> 27 ) ) * 0x94d049bb133111ebULL;
		return z ^ ( z >> 31 );
	}
}

TEST_CASE( "uint128_t and int128_t, construction and conversions, preserve values and signs", "[numeric][int128]" )
{
	CONSTEVAL_CHECK( mclo::uint128_t{} == 0u );
	CONSTEVAL_CHECK( mclo::int128_t{} == 0 );
	CONSTEVAL_CHECK_FALSE( static_cast<bool>( mclo::uint128_t{} ) );
	CONSTEVAL_CHECK( static_cast<bool>( mclo::uint128_t( 1u ) ) );
	CONSTEVAL_CHECK( static_cast<bool>( mclo::uint128_t::from_parts( 1ULL, 0ULL ) ) );
	CONSTEVAL_CHECK_FALSE( static_cast<bool>( mclo::int128_t{} ) );
	CONSTEVAL_CHECK( static_cast<bool>( mclo::int128_t( -1 ) ) );

	CONSTEVAL_CHECK( mclo::uint128_t( true ) == 1u );
	CONSTEVAL_CHECK( mclo::uint128_t( false ) == 0u );
	CONSTEVAL_CHECK( mclo::int128_t( true ) == 1 );
	CONSTEVAL_CHECK( mclo::int128_t( false ) == 0 );

	// Negative signed integer sign-extends into all 128 bits.
	constexpr mclo::uint128_t u_neg_one( -1 );
	CONSTEVAL_CHECK( u_neg_one == std::numeric_limits<mclo::uint128_t>::max() );
	CONSTEVAL_CHECK( u_neg_one.high() == ~std::uint64_t{ 0 } );
	CONSTEVAL_CHECK( u_neg_one.low() == ~std::uint64_t{ 0 } );

	constexpr mclo::int128_t s_neg_one( -1 );
	CONSTEVAL_CHECK( s_neg_one.high() == -1 );
	CONSTEVAL_CHECK( s_neg_one.low() == ~std::uint64_t{ 0 } );
	CONSTEVAL_CHECK( static_cast<mclo::uint128_t>( s_neg_one ) == u_neg_one );
	CONSTEVAL_CHECK( static_cast<mclo::int128_t>( u_neg_one ) == s_neg_one );

	// Explicit truncation to narrower integral types returns low bits.
	constexpr auto parts = mclo::uint128_t::from_parts( 0x1122334455667788ULL, 0x99AABBCCDDEEFF01ULL );
	CONSTEVAL_CHECK( static_cast<std::uint64_t>( parts ) == 0x99AABBCCDDEEFF01ULL );
	CONSTEVAL_CHECK( static_cast<std::uint32_t>( parts ) == 0xDDEEFF01u );
	CONSTEVAL_CHECK( static_cast<std::uint8_t>( parts ) == 0x01u );

#if defined( MCLO_COMPILER_GCC_COMPATIBLE ) && defined( __SIZEOF_INT128__ )
	__extension__ static_assert( !std::is_convertible_v<unsigned __int128, mclo::uint128_t> );
	__extension__ static_assert( std::is_constructible_v<mclo::uint128_t, unsigned __int128> );
	__extension__ static_assert( !std::is_convertible_v<__int128, mclo::uint128_t> );
	__extension__ static_assert( std::is_constructible_v<mclo::uint128_t, __int128> );
	__extension__ static_assert( !std::is_convertible_v<__int128, mclo::int128_t> );
	__extension__ static_assert( std::is_constructible_v<mclo::int128_t, __int128> );
	__extension__ static_assert( !std::is_convertible_v<unsigned __int128, mclo::int128_t> );
	__extension__ static_assert( std::is_constructible_v<mclo::int128_t, unsigned __int128> );

	__extension__ constexpr unsigned __int128 native_u =
		( static_cast<unsigned __int128>( 0x1122334455667788ULL ) << 64 ) | 0x99AABBCCDDEEFF01ULL;
	__extension__ constexpr __int128 native_s = -static_cast<__int128>( native_u );
	CONSTEVAL_CHECK( mclo::uint128_t( native_u ) == parts );
	CONSTEVAL_CHECK( static_cast<unsigned __int128>( parts ) == native_u );
	CONSTEVAL_CHECK( static_cast<__int128>( mclo::int128_t( native_s ) ) == native_s );
	CONSTEVAL_CHECK( mclo::uint128_t( native_s ) == static_cast<mclo::uint128_t>( mclo::int128_t( native_s ) ) );
	CONSTEVAL_CHECK( mclo::int128_t( native_u ) == static_cast<mclo::int128_t>( parts ) );
#endif
}

TEST_CASE( "uint128_t and int128_t, user-defined literals, parse decimal hex binary and octal", "[numeric][int128]" )
{
	CONSTEVAL_CHECK( 0_u128 == 0u );
	CONSTEVAL_CHECK( 0_i128 == 0 );
	CONSTEVAL_CHECK( 42_u128 == 42u );
	CONSTEVAL_CHECK( 340282366920938463463374607431768211455_u128 == std::numeric_limits<mclo::uint128_t>::max() );
	CONSTEVAL_CHECK( 170141183460469231731687303715884105727_i128 == std::numeric_limits<mclo::int128_t>::max() );
	CONSTEVAL_CHECK( -170141183460469231731687303715884105727_i128 - 1 == std::numeric_limits<mclo::int128_t>::min() );

	CONSTEVAL_CHECK(
		0x0123'4567'89AB'CDEF'FEDC'BA98'7654'3210_u128
		== mclo::uint128_t::from_parts( 0x0123456789ABCDEFULL, 0xFEDCBA9876543210ULL )
	);
	CONSTEVAL_CHECK( 0b1010'0101_u128 == 0xA5u );
	CONSTEVAL_CHECK( 0777_u128 == 511u );
	CONSTEVAL_CHECK( 0x7FFF'FFFF'FFFF'FFFF'FFFF'FFFF'FFFF'FFFF_i128 == std::numeric_limits<mclo::int128_t>::max() );
}

TEST_CASE( "uint128_t, add sub and mul, carry across 64-bit word boundary and wrap modulo 2^128", "[numeric][int128]" )
{
	constexpr auto max64 = std::numeric_limits<std::uint64_t>::max();
	constexpr auto max128 = std::numeric_limits<mclo::uint128_t>::max();

	CONSTEVAL_CHECK( mclo::uint128_t( max64 ) + 1u == mclo::uint128_t::from_parts( 1ULL, 0ULL ) );
	CONSTEVAL_CHECK( mclo::uint128_t::from_parts( 1ULL, 0ULL ) - 1u == mclo::uint128_t( max64 ) );
	CONSTEVAL_CHECK( max128 + 1u == 0u );
	CONSTEVAL_CHECK( mclo::uint128_t( 0u ) - 1u == max128 );
	CONSTEVAL_CHECK( -mclo::uint128_t( 0u ) == 0u );
	CONSTEVAL_CHECK( -mclo::uint128_t( 1u ) == max128 );

	// 64x64 -> 128 multiplication: (2^64 - 1)^2 = 2^128 - 2^65 + 1 = { 2^64 - 2, 1 }.
	CONSTEVAL_CHECK(
		mclo::uint128_t( max64 ) * mclo::uint128_t( max64 ) == mclo::uint128_t::from_parts( max64 - 1ULL, 1ULL )
	);

	// 128x128 multiplication with cross terms.
	constexpr auto a = mclo::uint128_t::from_parts( 3ULL, 0x100000000ULL );
	constexpr auto b = mclo::uint128_t::from_parts( 5ULL, 0x200000000ULL );
	CONSTEVAL_CHECK( a * b == mclo::uint128_t::from_parts( 0xB00000002ULL, 0ULL ) );

	// Increment / decrement and compound assignments.
	constexpr auto seq = []() constexpr {
		mclo::uint128_t v = std::numeric_limits<std::uint64_t>::max();
		const auto prev = v++;
		++v;
		v -= 2u;
		const auto prev2 = v--;
		--v;
		return prev == std::numeric_limits<std::uint64_t>::max() && prev2 == std::numeric_limits<std::uint64_t>::max()
			&& v == std::numeric_limits<std::uint64_t>::max() - 2ULL;
	}();
	CONSTEVAL_CHECK( seq );
}

TEST_CASE( "uint128_t, division and modulo, handle all divisor widths and Knuth edge cases", "[numeric][int128]" )
{
	constexpr auto max128 = std::numeric_limits<mclo::uint128_t>::max();
	constexpr auto max64 = std::numeric_limits<std::uint64_t>::max();

	// Fast paths: dividend < divisor, dividend == divisor, divisor == 1, 64/64.
	CONSTEVAL_CHECK( mclo::uint128_t( 5u ) / 10u == 0u );
	CONSTEVAL_CHECK( mclo::uint128_t( 5u ) % 10u == 5u );
	CONSTEVAL_CHECK( max128 / max128 == 1u );
	CONSTEVAL_CHECK( max128 % max128 == 0u );
	CONSTEVAL_CHECK( max128 / 1u == max128 );
	CONSTEVAL_CHECK( max128 % 1u == 0u );

	// 128-bit / 64-bit divisors.
	CONSTEVAL_CHECK( max128 / max64 == mclo::uint128_t::from_parts( 1ULL, 1ULL ) );
	CONSTEVAL_CHECK( max128 % max64 == 0u );
	constexpr auto just_below = mclo::uint128_t::from_parts( max64 - 1, max64 );
	CONSTEVAL_CHECK( just_below / max64 == max64 );
	CONSTEVAL_CHECK( just_below % max64 == max64 - 1 );
	CONSTEVAL_CHECK( mclo::uint128_t::from_parts( 1ULL, 0ULL ) / 10u == 1844674407370955161ULL );
	CONSTEVAL_CHECK( mclo::uint128_t::from_parts( 1ULL, 0ULL ) % 10u == 6u );

	// General 128-bit / 128-bit edge cases (n = 63, high = 1, max dividend, quotient correction).
	constexpr auto d1 = mclo::uint128_t::from_parts( 1ULL, 1ULL ); // 2^64 + 1
	CONSTEVAL_CHECK( ( d1 + 1 ) / d1 == 1 );
	CONSTEVAL_CHECK( ( d1 + 1 ) % d1 == 1 );
	CONSTEVAL_CHECK( max128 / d1 == max64 );
	CONSTEVAL_CHECK( max128 % d1 == 0u );

	constexpr auto d2 = mclo::uint128_t::from_parts( 1ULL, max64 ); // 2^65 - 1
	CONSTEVAL_CHECK( max128 / d2 == ( std::uint64_t{ 1 } << 63 ) );
	CONSTEVAL_CHECK( max128 % d2 == ( std::uint64_t{ 1 } << 63 ) - 1ULL );

	// Divisor where trial quotient overestimates by 1: (2^128 - 2^64) / (2^64 + 2^64 - 1).
	constexpr auto n3 = mclo::uint128_t::from_parts( max64, 0ULL );
	constexpr auto d3 = mclo::uint128_t::from_parts( 1ULL, max64 );
	CONSTEVAL_CHECK( ( n3 / d3 ) * d3 + ( n3 % d3 ) == n3 );
	CONSTEVAL_CHECK( n3 % d3 < d3 );

	// Deterministic pseudo-random sweep verifying q * d + r == n && r < d across all bit widths.
	std::uint64_t rng = 0x123456789ABCDEF0ULL;
	for ( int i = 0; i < 2000; ++i )
	{
		const std::uint64_t n_hi = ( i % 5 == 0 ) ? 0ULL : next_splitmix64( rng );
		const std::uint64_t n_lo = next_splitmix64( rng );
		std::uint64_t d_hi = ( i % 3 == 0 ) ? 0ULL : ( next_splitmix64( rng ) >> ( i % 64 ) );
		std::uint64_t d_lo = next_splitmix64( rng );
		if ( d_hi == 0ULL && d_lo == 0ULL )
		{
			d_lo = 1ULL;
		}

		const auto n = mclo::uint128_t::from_parts( n_hi, n_lo );
		const auto d = mclo::uint128_t::from_parts( d_hi, d_lo );
		const auto q = n / d;
		const auto r = n % d;
		REQUIRE( q * d + r == n );
		REQUIRE( r < d );
	}
}

TEST_CASE( "int128_t, signed arithmetic division and comparisons, follow two's-complement rules", "[numeric][int128]" )
{
	constexpr auto min128 = std::numeric_limits<mclo::int128_t>::min();
	constexpr auto max128 = std::numeric_limits<mclo::int128_t>::max();

	CONSTEVAL_CHECK( min128 < max128 );
	CONSTEVAL_CHECK( min128 < mclo::int128_t( 0 ) );
	CONSTEVAL_CHECK( mclo::int128_t( -1 ) < mclo::int128_t( 0 ) );
	CONSTEVAL_CHECK( mclo::int128_t( -5 ) + 3 == -2 );
	CONSTEVAL_CHECK( mclo::int128_t( -5 ) * -7 == 35 );
	CONSTEVAL_CHECK( mclo::int128_t( -5 ) * 7 == -35 );
	CONSTEVAL_CHECK( mclo::abs( mclo::int128_t( -42 ) ) == 42 );
	CONSTEVAL_CHECK( mclo::abs( max128 ) == max128 );
	CONSTEVAL_CHECK( min128 + max128 == -1 );
	CONSTEVAL_CHECK( min128 - min128 == 0 );
	CONSTEVAL_CHECK( min128 * 1 == min128 );
	CONSTEVAL_CHECK( min128 * 0 == 0 );
	CONSTEVAL_CHECK( ( mclo::int128_t( -1 ) << 64 ) * ( mclo::int128_t( 1 ) << 63 ) == min128 );
	CONSTEVAL_CHECK( max128 / -1 == -max128 );
	CONSTEVAL_CHECK( max128 % -1 == 0 );

	// Truncation toward zero across all 4 sign combinations.
	CONSTEVAL_CHECK( mclo::int128_t( 17 ) / 5 == 3 );
	CONSTEVAL_CHECK( mclo::int128_t( 17 ) % 5 == 2 );
	CONSTEVAL_CHECK( mclo::int128_t( -17 ) / 5 == -3 );
	CONSTEVAL_CHECK( mclo::int128_t( -17 ) % 5 == -2 );
	CONSTEVAL_CHECK( mclo::int128_t( 17 ) / -5 == -3 );
	CONSTEVAL_CHECK( mclo::int128_t( 17 ) % -5 == 2 );
	CONSTEVAL_CHECK( mclo::int128_t( -17 ) / -5 == 3 );
	CONSTEVAL_CHECK( mclo::int128_t( -17 ) % -5 == -2 );

	// INT128_MIN division without overflow UB.
	CONSTEVAL_CHECK( min128 / 1 == min128 );
	CONSTEVAL_CHECK( min128 % 1 == 0 );
	CONSTEVAL_CHECK( min128 / 2 == mclo::int128_t::from_parts( -( std::int64_t{ 1 } << 62 ), 0ULL ) );
	CONSTEVAL_CHECK( min128 / -2 == mclo::int128_t::from_parts( std::int64_t{ 1 } << 62, 0ULL ) );
	CONSTEVAL_CHECK( ( min128 / -3 ) * -3 + ( min128 % -3 ) == min128 );
	CONSTEVAL_CHECK( min128 % -3 == -2 );
}

TEST_CASE( "uint128_t and int128_t, bitwise operations and shifts, handle all shift boundaries", "[numeric][int128]" )
{
	constexpr auto v = mclo::uint128_t::from_parts( 0xF0F0F0F0F0F0F0F0ULL, 0x0F0F0F0F0F0F0F0FULL );

	CONSTEVAL_CHECK( ( v << 0 ) == v );
	CONSTEVAL_CHECK( ( v >> 0 ) == v );
	CONSTEVAL_CHECK( ( ( 1_u128 << 127_u128 ) >> 127_u128 ) == 1 );
	CONSTEVAL_CHECK( ( mclo::uint128_t( 1u ) << 64 ) == mclo::uint128_t::from_parts( 1ULL, 0ULL ) );
	CONSTEVAL_CHECK(
		( mclo::uint128_t( 1u ) << 127 ) == mclo::uint128_t::from_parts( std::uint64_t{ 1 } << 63, 0ULL )
	);
	CONSTEVAL_CHECK( ( ( mclo::uint128_t( 1u ) << 127 ) >> 127 ) == 1u );
	CONSTEVAL_CHECK( ( ( mclo::uint128_t( 1u ) << 127 ) >> 64 ) == ( std::uint64_t{ 1 } << 63 ) );
	CONSTEVAL_CHECK( ( v << 4 ) == mclo::uint128_t::from_parts( 0x0F0F0F0F0F0F0F00ULL, 0xF0F0F0F0F0F0F0F0ULL ) );
	CONSTEVAL_CHECK( ( v >> 4 ) == mclo::uint128_t::from_parts( 0x0F0F0F0F0F0F0F0FULL, 0x00F0F0F0F0F0F0F0ULL ) );
	CONSTEVAL_CHECK( ( v & ~v ) == 0u );
	CONSTEVAL_CHECK( ( v | ~v ) == std::numeric_limits<mclo::uint128_t>::max() );
	CONSTEVAL_CHECK( ( v ^ v ) == 0u );

	// Arithmetic right shift for negative int128_t sign-extends across both words.
	constexpr auto min128 = std::numeric_limits<mclo::int128_t>::min();
	CONSTEVAL_CHECK( ( min128 >> 0 ) == min128 );
	CONSTEVAL_CHECK(
		( min128 >> 1 ) == mclo::int128_t::from_parts( static_cast<std::int64_t>( 0xC000000000000000ULL ), 0ULL )
	);
	CONSTEVAL_CHECK( ( min128 >> 64 ) == mclo::int128_t::from_parts( -1, std::uint64_t{ 1 } << 63 ) );
	CONSTEVAL_CHECK( ( min128 >> 127 ) == -1 );
	CONSTEVAL_CHECK( ( ( -1_i128 << 127_i128 ) >> 127_i128 ) == -1 );
	CONSTEVAL_CHECK( ( mclo::int128_t( -16 ) >> 2 ) == -4 );
}

TEST_CASE(
	"uint128_t and int128_t, floating-point conversions, round accurately without double-rounding", "[numeric][int128]"
)
{
	CONSTEVAL_CHECK( static_cast<double>( mclo::uint128_t( 0u ) ) == 0.0 );
	CONSTEVAL_CHECK( static_cast<double>( mclo::uint128_t::from_parts( 1ULL, 0ULL ) ) == 18446744073709551616.0 );
	CONSTEVAL_CHECK( static_cast<float>( mclo::uint128_t::from_parts( 1ULL, 0ULL ) ) == 18446744073709551616.0f );

	// Double rounding check for uint128_t -> double:
	// Value = 2^100 + 2^47 (exact halfway between 2^100 (even) and 2^100 + 2^48 (odd)) -> ties to even = 2^100.
	// Value + 1 = 2^100 + 2^47 + 1 (strictly above halfway, sticky bit in bit 0) -> rounds up to 2^100 + 2^48.
	constexpr mclo::uint128_t two_100 = mclo::uint128_t( 1u ) << 100;
	constexpr mclo::uint128_t half_ulp = mclo::uint128_t( 1u ) << 47;
	constexpr double d_two_100 = 1267650600228229401496703205376.0; // 2^100
	constexpr double d_ulp = 281474976710656.0;                     // 2^48

	CONSTEVAL_CHECK( static_cast<double>( two_100 + half_ulp ) == d_two_100 );
	CONSTEVAL_CHECK( static_cast<double>( two_100 + half_ulp + 1u ) == d_two_100 + d_ulp );

	// Float overflow boundary: max finite float is 2^128 - 2^104; UINT128_MAX rounds to +inf in float.
	constexpr mclo::uint128_t flt_max_u128 =
		std::numeric_limits<mclo::uint128_t>::max() - ( ( mclo::uint128_t( 1u ) << 104 ) - 1u );
	CONSTEVAL_CHECK( static_cast<float>( flt_max_u128 ) == std::numeric_limits<float>::max() );
	constexpr auto overflow_midpoint = flt_max_u128 + ( 1_u128 << 103 );
	CONSTEVAL_CHECK( static_cast<float>( overflow_midpoint - 1 ) == std::numeric_limits<float>::max() );
	CONSTEVAL_CHECK( static_cast<float>( overflow_midpoint ) == std::numeric_limits<float>::infinity() );
	CONSTEVAL_CHECK(
		static_cast<float>( std::numeric_limits<mclo::uint128_t>::max() ) == std::numeric_limits<float>::infinity()
	);

	// Signed int128_t -> double, including INT128_MIN (-2^127).
	constexpr double neg_two_127 = -170141183460469231731687303715884105728.0;
	CONSTEVAL_CHECK( static_cast<double>( std::numeric_limits<mclo::int128_t>::min() ) == neg_two_127 );
	CONSTEVAL_CHECK( static_cast<double>( mclo::int128_t( -42 ) ) == -42.0 );

	// Float / double -> uint128_t and int128_t (truncation toward zero).
	CONSTEVAL_CHECK( mclo::uint128_t( -0.0 ) == 0u );
	CONSTEVAL_CHECK( mclo::uint128_t( -0.5 ) == 0u );
	CONSTEVAL_CHECK( mclo::uint128_t( -0x1.fffffep-1f ) == 0u );
	CONSTEVAL_CHECK( mclo::uint128_t( -0x1.fffffffffffffp-1 ) == 0u );
	CONSTEVAL_CHECK( mclo::uint128_t( 0.9 ) == 0u );
	CONSTEVAL_CHECK( mclo::uint128_t( 42.9 ) == 42u );
	CONSTEVAL_CHECK( mclo::uint128_t( d_two_100 ) == two_100 );
	CONSTEVAL_CHECK( mclo::int128_t( -42.9 ) == -42 );
	CONSTEVAL_CHECK( mclo::int128_t( -0.9 ) == 0 );
	CONSTEVAL_CHECK( mclo::int128_t( neg_two_127 ) == std::numeric_limits<mclo::int128_t>::min() );

	CONSTEVAL_CHECK(
		mclo::uint128_t( 0x1p53L + 1 )
		== ( std::numeric_limits<long double>::digits > 53 ? 9007199254740993ULL : 9007199254740992ULL )
	);
	CONSTEVAL_CHECK(
		mclo::int128_t( -( 0x1p53L + 1 ) )
		== ( std::numeric_limits<long double>::digits > 53 ? -9007199254740993LL : -9007199254740992LL )
	);
	CONSTEVAL_CHECK( static_cast<long double>( std::numeric_limits<mclo::uint128_t>::max() ) == 0x1p128L );
}

#ifdef FE_UPWARD
TEST_CASE( "upward rounding mode, convert 128-bit integers, still round to nearest even", "[numeric][int128]" )
{
	const int previous = std::fegetround();
	REQUIRE( previous != -1 );
	mclo::scope_exit restore( [ previous ] { std::fesetround( previous ); } );
	REQUIRE( std::fesetround( FE_UPWARD ) == 0 );
	volatile std::uint64_t one = 1;
	const auto value = mclo::uint128_t::from_parts( one, one );
	CHECK( static_cast<float>( value ) == 0x1p64f );
	CHECK( static_cast<double>( value ) == 0x1p64 );
	CHECK( static_cast<double>( -mclo::int128_t( value ) ) == -0x1p64 );
	CHECK( static_cast<float>( mclo::uint128_t( one ) + ( 1_u128 << 24 ) ) == 0x1p24f );
}
#endif

TEST_CASE( "uint128_t and int128_t, numeric_limits and hash, satisfy standard contracts", "[numeric][int128]" )
{
	using ulimits = std::numeric_limits<mclo::uint128_t>;
	using slimits = std::numeric_limits<mclo::int128_t>;

	STATIC_CHECK( ulimits::is_specialized );
	STATIC_CHECK_FALSE( ulimits::is_signed );
	STATIC_CHECK( ulimits::is_integer );
	STATIC_CHECK( ulimits::is_exact );
	STATIC_CHECK( ulimits::is_bounded );
	STATIC_CHECK( ulimits::is_modulo );
	STATIC_CHECK( ulimits::digits == 128 );
	STATIC_CHECK( ulimits::digits10 == 38 );
	STATIC_CHECK( ulimits::min() == 0u );
	STATIC_CHECK( ulimits::max() == mclo::uint128_t::from_parts( ~std::uint64_t{ 0 }, ~std::uint64_t{ 0 } ) );

	STATIC_CHECK( slimits::is_specialized );
	STATIC_CHECK( slimits::is_signed );
	STATIC_CHECK( slimits::is_integer );
	STATIC_CHECK( slimits::is_exact );
	STATIC_CHECK( slimits::is_bounded );
	STATIC_CHECK_FALSE( slimits::is_modulo );
	STATIC_CHECK( slimits::digits == 127 );
	STATIC_CHECK( slimits::digits10 == 38 );
	STATIC_CHECK( slimits::min() == slimits::lowest() );
	STATIC_CHECK( slimits::min() < slimits::max() );

	std::unordered_set<mclo::uint128_t> uset;
	uset.insert( 0_u128 );
	uset.insert( 1_u128 );
	uset.insert( mclo::uint128_t::from_parts( 1ULL, 0ULL ) );
	uset.insert( std::numeric_limits<mclo::uint128_t>::max() );
	CHECK( uset.size() == 4 );

	std::unordered_set<mclo::int128_t> sset;
	sset.insert( std::numeric_limits<mclo::int128_t>::min() );
	sset.insert( -1_i128 );
	sset.insert( 0_i128 );
	sset.insert( std::numeric_limits<mclo::int128_t>::max() );
	CHECK( sset.size() == 4 );
}

TEST_CASE(
	"uint128_t and int128_t, std::format, supports decimal hex octal binary signs width and alignment",
	"[numeric][int128]"
)
{
	CHECK( std::format( "{}", 0_u128 ) == "0" );
	CHECK( std::format( "{}<{}>{:}^", 42_u128, -1_i128, 0_u128 ) == "42<-1>0^" );
	CHECK(
		std::format( "{}", std::numeric_limits<mclo::uint128_t>::max() ) == "340282366920938463463374607431768211455"
	);
	CHECK(
		std::format( "{}", std::numeric_limits<mclo::int128_t>::max() ) == "170141183460469231731687303715884105727"
	);
	CHECK(
		std::format( "{}", std::numeric_limits<mclo::int128_t>::min() ) == "-170141183460469231731687303715884105728"
	);

	CHECK( std::format( "{:x}", 0xdeadbeef_u128 ) == "deadbeef" );
	CHECK( std::format( "{:#X}", 0xdeadbeef_u128 ) == "0XDEADBEEF" );
	CHECK( std::format( "{:#x}", 0_u128 ) == "0x0" );
	CHECK( std::format( "{:#o}", 0_u128 ) == "0" );
	CHECK( std::format( "{:#o}", 64_u128 ) == "0100" );
	CHECK( std::format( "{:#b}", 10_u128 ) == "0b1010" );
	CHECK( std::format( "{:#B}", 10_u128 ) == "0B1010" );

	CHECK( std::format( "{:+}", 42_i128 ) == "+42" );
	CHECK( std::format( "{: }", 42_i128 ) == " 42" );
	CHECK( std::format( "{:08x}", 0xff_u128 ) == "000000ff" );
	CHECK( std::format( "{:#08x}", 0xff_u128 ) == "0x0000ff" );
	CHECK( std::format( "{:*<6}", 42_u128 ) == "42****" );
	CHECK( std::format( "{:*>6}", 42_u128 ) == "****42" );
	CHECK( std::format( "{:*^6}", 42_u128 ) == "**42**" );
	CHECK( std::format( "{:#08x}", mclo::int128_t( -255 ) ) == "-0x000ff" );
}

TEST_CASE(
	"uint128_t and int128_t, stream insertion and extraction, roundtrip and validate bounds", "[numeric][int128]"
)
{
	SECTION( "roundtrip extreme decimal values" )
	{
		std::stringstream ss;
		ss << std::numeric_limits<mclo::uint128_t>::max() << ' ' << std::numeric_limits<mclo::int128_t>::min() << ' '
		   << std::numeric_limits<mclo::int128_t>::max();

		mclo::uint128_t u{};
		mclo::int128_t smin{};
		mclo::int128_t smax{};
		ss >> u >> smin >> smax;

		CHECK( static_cast<bool>( ss ) );
		CHECK( u == std::numeric_limits<mclo::uint128_t>::max() );
		CHECK( smin == std::numeric_limits<mclo::int128_t>::min() );
		CHECK( smax == std::numeric_limits<mclo::int128_t>::max() );
	}

	SECTION( "hex oct showbase width and fill formatting" )
	{
		std::ostringstream os;
		os << std::hex << std::showbase << std::uppercase << 0xabcd_u128;
		CHECK( os.str() == "0XABCD" );

		// Standard ostream showbase omits prefix for zero.
		os.str( "" );
		os << std::hex << std::showbase << 0_u128;
		CHECK( os.str() == "0" );

		// Standard ostream prints negative signed integers as two's-complement unsigned in hex and oct.
		os.str( "" );
		os << std::hex << std::noshowbase << std::nouppercase << mclo::int128_t( -1 );
		CHECK( os.str() == "ffffffffffffffffffffffffffffffff" );

		os.str( "" );
		os << std::oct << mclo::int128_t( -1 );
		CHECK( os.str() == "3777777777777777777777777777777777777777777" );

		os.str( "" );
		os << std::dec << std::noshowbase << std::setw( 6 ) << std::setfill( '_' ) << std::internal
		   << mclo::int128_t( -42 );
		CHECK( os.str() == "-___42" );
	}

	SECTION( "internal padding uses only the emitted sign or hex prefix" )
	{
		std::ostringstream os;
		os << std::showpos << std::internal << std::showbase << std::setfill( '_' );
		os << std::setw( 9 ) << 42_u128 << ' ' << std::setw( 9 ) << 42_i128;
		CHECK( os.str() == "_______42 +______42" );
		os.str( "" );
		os << std::hex << std::setw( 9 ) << 42_i128 << ' ' << std::oct << std::setw( 9 ) << 42_u128;
		CHECK( os.str() == "0x_____2a ______052" );
		os.str( "" );
		os << std::hex << std::noshowbase << std::setw( 1024 ) << 42_u128 << '!';
		CHECK( os.str() == std::string( 1022, '_' ) + "2a!" );

		// Failed stream must not clobber width when sentry fails.
		os.setstate( std::ios_base::failbit );
		os.width( 12 );
		os << std::internal << std::dec << mclo::int128_t( -42 );
		CHECK( os.width() == 12 );
	}

	SECTION( "negative signed values roundtrip through hexadecimal and octal bit patterns" )
	{
		for ( auto base : { std::hex, std::oct } )
		{
			for ( const auto original : { -1_i128, -42_i128, std::numeric_limits<mclo::int128_t>::min() } )
			{
				std::wstringstream ss;
				ss << base << std::showbase << original << L'!';
				mclo::int128_t result{};
				ss >> std::setbase( 0 ) >> result;
				CHECK( result == original );
				CHECK( ss.peek() == L'!' );
			}
		}
		std::istringstream over( "100000000000000000000000000000000" );
		auto result = 42_i128;
		over >> std::hex >> result;
		CHECK( over.fail() );
		CHECK( result == 42_i128 );
	}

	SECTION( "streambuf exceptions set badbit and respect the exception mask" )
	{
		throwing_streambuf buffer;
		std::ostream out( &buffer );
		out << 123_u128;
		CHECK( out.bad() );
		out.clear();
		out.exceptions( std::ios_base::badbit );
		CHECK_THROWS_AS( out << 123_i128, std::logic_error );

		std::istream in( &buffer );
		auto result = 42_i128;
		in >> std::noskipws >> result;
		CHECK( in.bad() );
		CHECK( result == 42_i128 );
		in.clear();
		in.exceptions( std::ios_base::badbit );
		CHECK_THROWS_AS( in >> result, std::logic_error );
	}

	SECTION( "extraction leaves trailing characters and rejects overflow or negative unsigned" )
	{
		std::istringstream partial( "12345abc" );
		mclo::uint128_t parsed{};
		std::string tail;
		partial >> parsed >> tail;
		CHECK( parsed == 12345u );
		CHECK( tail == "abc" );

		// Overflow UINT128_MAX + 1.
		std::istringstream over_u( "340282366920938463463374607431768211456" );
		mclo::uint128_t u_out = 7u;
		over_u >> u_out;
		CHECK( over_u.fail() );
		CHECK( u_out == 7u );

		// Overflow INT128_MAX + 1.
		std::istringstream over_s( "170141183460469231731687303715884105728" );
		mclo::int128_t s_out = 9;
		over_s >> s_out;
		CHECK( over_s.fail() );
		CHECK( s_out == 9 );

		// Negative into uint128_t fails.
		std::istringstream neg_u( "-1" );
		neg_u >> u_out;
		CHECK( neg_u.fail() );
		CHECK( u_out == 7u );

		// Hex prefix extraction.
		std::istringstream hex_in( "0x10000000000000001" );
		hex_in >> std::hex >> u_out;
		CHECK( static_cast<bool>( hex_in ) );
		CHECK( u_out == mclo::uint128_t::from_parts( 1ULL, 1ULL ) );
	}
}

TEST_CASE(
	"detail::soft_u128, portable software backend, matches algebraic invariants on all compilers", "[numeric][int128]"
)
{
	using soft = mclo::detail::soft_u128;

	// Verify constexpr software paths explicitly even when the compiler has native __int128.
	constexpr soft a = soft::make( 0xFFFFFFFFFFFFFFFFULL, 0x0123456789ABCDEFULL );
	constexpr soft b = soft::make( 0x0000000000000002ULL, 0x0000000000000003ULL );
	CONSTEVAL_CHECK( soft::eq( soft::sub( soft::add( a, b ), b ), a ) );
	CONSTEVAL_CHECK( soft::eq( soft::add( a, soft::neg( a ) ), soft::make( 0ULL, 0ULL ) ) );

	constexpr auto dm = soft::divmod_unsigned( a, b );
	CONSTEVAL_CHECK( soft::eq( soft::add( soft::mul( dm.quotient, b ), dm.remainder ), a ) );
	CONSTEVAL_CHECK( soft::lt_unsigned( dm.remainder, b ) );

	// Signed multiplication overflow bounds without division.
	constexpr soft min_s = soft::make( 0ULL, std::uint64_t{ 1 } << 63 );
	constexpr soft neg_one = soft::make( ~std::uint64_t{ 0 }, ~std::uint64_t{ 0 } );
	constexpr soft two_63 = soft::make( std::uint64_t{ 1 } << 63, 0ULL );
	constexpr soft two_64 = soft::make( 0ULL, 1ULL );
	CONSTEVAL_CHECK( soft::mul_signed_fits( min_s, soft::make( 1ULL, 0ULL ) ) );
	CONSTEVAL_CHECK_FALSE( soft::mul_signed_fits( min_s, neg_one ) );
	CONSTEVAL_CHECK( soft::mul_signed_fits( soft::neg( two_63 ), two_64 ) );
	CONSTEVAL_CHECK_FALSE( soft::mul_signed_fits( two_63, two_64 ) );
	CONSTEVAL_CHECK_FALSE( soft::mul_signed_fits( two_64, two_64 ) );

	// Differential test against native __int128 where available, plus algebraic verification everywhere.
	std::uint64_t rng = 0xCAFEBABE12345678ULL;
	for ( int i = 0; i < 1000; ++i )
	{
		const std::uint64_t x_hi = next_splitmix64( rng );
		const std::uint64_t x_lo = next_splitmix64( rng );
		const std::uint64_t y_hi = ( i % 3 == 0 ) ? 0ULL : ( next_splitmix64( rng ) >> ( i % 64 ) );
		std::uint64_t y_lo = next_splitmix64( rng );
		if ( y_hi == 0ULL && y_lo == 0ULL )
		{
			y_lo = 1ULL;
		}

		const soft x = soft::make( x_lo, x_hi );
		const soft y = soft::make( y_lo, y_hi );

		const auto [ uq, ur ] = soft::divmod_unsigned( x, y );
		REQUIRE( soft::eq( soft::add( soft::mul( uq, y ), ur ), x ) );
		REQUIRE( soft::lt_unsigned( ur, y ) );

		const auto [ sq, sr ] = soft::divmod_signed( x, y );
		REQUIRE( soft::eq( soft::add( soft::mul( sq, y ), sr ), x ) );

#if defined( MCLO_COMPILER_GCC_COMPATIBLE ) && defined( __SIZEOF_INT128__ )
		__extension__ const unsigned __int128 nx = ( static_cast<unsigned __int128>( x_hi ) << 64 ) | x_lo;
		__extension__ const unsigned __int128 ny = ( static_cast<unsigned __int128>( y_hi ) << 64 ) | y_lo;
		const auto check_same = []( const soft s, const unsigned __int128 n ) {
			REQUIRE( s.low == static_cast<std::uint64_t>( n ) );
			REQUIRE( s.high == static_cast<std::uint64_t>( n >> 64 ) );
		};

		check_same( soft::add( x, y ), nx + ny );
		check_same( soft::sub( x, y ), nx - ny );
		check_same( soft::mul( x, y ), nx * ny );
		const unsigned int sh = static_cast<unsigned int>( i % 128 );
		check_same( soft::shl( x, sh ), nx << sh );
		check_same( soft::shr( x, sh ), nx >> sh );
		__extension__ const __int128 snx = static_cast<__int128>( nx );
		check_same( soft::sar( x, sh ), static_cast<unsigned __int128>( snx >> sh ) );
#if !defined( _MSC_VER )
		check_same( uq, nx / ny );
		check_same( ur, nx % ny );
		__extension__ const __int128 sny = static_cast<__int128>( ny );
		check_same( sq, static_cast<unsigned __int128>( snx / sny ) );
		check_same( sr, static_cast<unsigned __int128>( snx % sny ) );
#endif
#endif
	}
}
