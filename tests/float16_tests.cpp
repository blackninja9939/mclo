#include <catch2/catch_test_macros.hpp>

#include "consteval_check.hpp"
#include "mclo/numeric/float16.hpp"
#include "mclo/numeric/float16_io.hpp"

#include <bit>
#include <cmath>
#include <compare>
#include <cstdint>
#include <format>
#include <limits>
#include <locale>
#include <sstream>
#include <string>
#include <type_traits>
#include <unordered_set>

using namespace mclo::float16_literals;

static_assert( sizeof( mclo::float16_t ) == sizeof( std::uint16_t ) );
static_assert( alignof( mclo::float16_t ) == alignof( std::uint16_t ) );
static_assert( std::is_trivially_copyable_v<mclo::float16_t> );
static_assert( std::is_trivially_default_constructible_v<mclo::float16_t> );
static_assert( std::three_way_comparable<mclo::float16_t, std::partial_ordering> );

namespace
{
	struct decimal_comma : std::numpunct<wchar_t>
	{
		wchar_t do_decimal_point() const override
		{
			return L',';
		}

		wchar_t do_thousands_sep() const override
		{
			return L'.';
		}

		std::string do_grouping() const override
		{
			return "\3";
		}
	};

	struct unlimited_upper_grouping : std::numpunct<char>
	{
		char do_thousands_sep() const override
		{
			return ',';
		}

		std::string do_grouping() const override
		{
			return std::string{ 3, std::numeric_limits<char>::max() };
		}
	};

	[[nodiscard]] double reference_binary16_to_double( const std::uint16_t bits ) noexcept
	{
		const bool negative = ( bits & 0x8000u ) != 0u;
		const int exp = static_cast<int>( ( bits >> 10 ) & 0x1Fu );
		const int mant = static_cast<int>( bits & 0x03FFu );

		double value = 0.0;
		if ( exp == 0 )
		{
			value = std::ldexp( static_cast<double>( mant ), -24 );
		}
		else if ( exp == 0x1F )
		{
			value = ( mant == 0 ) ? std::numeric_limits<double>::infinity() : std::numeric_limits<double>::quiet_NaN();
		}
		else
		{
			value = std::ldexp( static_cast<double>( 1024 + mant ), exp - 25 );
		}

		return negative ? -value : value;
	}

	[[nodiscard]] constexpr std::uint16_t to_bits( const mclo::float16_t value ) noexcept
	{
		return std::bit_cast<std::uint16_t>( value );
	}

	[[nodiscard]] constexpr mclo::float16_t from_bits( const std::uint16_t bits ) noexcept
	{
		return std::bit_cast<mclo::float16_t>( bits );
	}
}

TEST_CASE(
	"float16_t, exhaustive 65536 bit patterns, roundtrip through float and double matches IEEE 754",
	"[numeric][float16]"
)
{
	for ( std::uint32_t raw = 0; raw <= 0xFFFFu; ++raw )
	{
		const auto bits = static_cast<std::uint16_t>( raw );
		const mclo::float16_t h = from_bits( bits );
		const float as_float = static_cast<float>( h );
		const double expected = reference_binary16_to_double( bits );

		if ( mclo::isnan( h ) )
		{
			REQUIRE( std::isnan( as_float ) );
			REQUIRE( std::signbit( as_float ) == mclo::signbit( h ) );
			const mclo::float16_t back_from_float( as_float );
			REQUIRE( mclo::isnan( back_from_float ) );
			REQUIRE( mclo::signbit( back_from_float ) == mclo::signbit( h ) );
		}
		else
		{
			REQUIRE( static_cast<double>( as_float ) == expected );
			REQUIRE( std::signbit( as_float ) == std::signbit( expected ) );

			const mclo::float16_t back_from_float( as_float );
			REQUIRE( to_bits( back_from_float ) == bits );

			const mclo::float16_t back_from_double( expected );
			REQUIRE( to_bits( back_from_double ) == bits );
		}
	}
}

TEST_CASE( "float16_t, special values and signs, preserve IEEE 754 bit patterns", "[numeric][float16]" )
{
	CONSTEVAL_CHECK( to_bits( mclo::float16_t{} ) == 0x0000u );
	CONSTEVAL_CHECK( to_bits( mclo::float16_t( 0.0f ) ) == 0x0000u );
	CONSTEVAL_CHECK( to_bits( mclo::float16_t( -0.0f ) ) == 0x8000u );
	CONSTEVAL_CHECK( to_bits( mclo::float16_t( 1.0f ) ) == 0x3C00u );
	CONSTEVAL_CHECK( to_bits( mclo::float16_t( -1.0f ) ) == 0xBC00u );
	CONSTEVAL_CHECK( to_bits( mclo::float16_t( -2.0f ) ) == 0xC000u );
	CONSTEVAL_CHECK( to_bits( mclo::float16_t( 65504.0f ) ) == 0x7BFFu );
	CONSTEVAL_CHECK( to_bits( mclo::float16_t( -65504.0f ) ) == 0xFBFFu );
	CONSTEVAL_CHECK( to_bits( mclo::float16_t( std::numeric_limits<float>::infinity() ) ) == 0x7C00u );
	CONSTEVAL_CHECK( to_bits( mclo::float16_t( -std::numeric_limits<float>::infinity() ) ) == 0xFC00u );
	CONSTEVAL_CHECK( mclo::isnan( mclo::float16_t( std::numeric_limits<float>::quiet_NaN() ) ) );

	// A float NaN whose payload only occupies the low 13 bits must still convert to a float16 NaN, never infinity.
	constexpr float low_payload_nan = std::bit_cast<float>( 0x7F800001u );
	CONSTEVAL_CHECK( mclo::isnan( mclo::float16_t( low_payload_nan ) ) );
	CONSTEVAL_CHECK_FALSE( mclo::isinf( mclo::float16_t( low_payload_nan ) ) );
}

TEST_CASE( "float16_t, normal and subnormal rounding boundaries, round to nearest ties to even", "[numeric][float16]" )
{
	// Normal midpoint ties to even: 1.0 is 0x3C00 (even), next is 1.0 + 2^-10 (0x3C01, odd).
	// Halfway between 1.0 and 1.0 + 2^-10 is 1.0 + 2^-11 -> ties to even -> 0x3C00.
	CONSTEVAL_CHECK( to_bits( mclo::float16_t( 1.0f + 1.0f / 2048.0f ) ) == 0x3C00u );
	// Slightly above halfway -> rounds up to 0x3C01.
	CONSTEVAL_CHECK( to_bits( mclo::float16_t( 1.0f + 1.0f / 2048.0f + 1.0f / 4194304.0f ) ) == 0x3C01u );
	// Halfway between 0x3C01 (odd) and 0x3C02 (even) -> ties to even -> 0x3C02.
	CONSTEVAL_CHECK( to_bits( mclo::float16_t( 1.0f + 3.0f / 2048.0f ) ) == 0x3C02u );

	// Overflow boundary: max finite is 65504.0 (0x7BFF, odd). Midpoint to 2^16 is 65520.0 -> ties to even -> +inf.
	CONSTEVAL_CHECK( to_bits( mclo::float16_t( 65519.0f ) ) == 0x7BFFu );
	CONSTEVAL_CHECK( to_bits( mclo::float16_t( 65519.996f ) ) == 0x7BFFu );
	CONSTEVAL_CHECK( to_bits( mclo::float16_t( 65520.0f ) ) == 0x7C00u );
	CONSTEVAL_CHECK( to_bits( mclo::float16_t( -65520.0f ) ) == 0xFC00u );
	CONSTEVAL_CHECK( to_bits( mclo::float16_t( 1e30f ) ) == 0x7C00u );

	// Subnormal underflow boundary: denorm_min is 2^-24 (0x0001). Halfway is 2^-25.
	constexpr float half_denorm_min = 1.0f / 33554432.0f; // 2^-25
	CONSTEVAL_CHECK( to_bits( mclo::float16_t( half_denorm_min ) ) == 0x0000u );
	CONSTEVAL_CHECK( to_bits( mclo::float16_t( -half_denorm_min ) ) == 0x8000u );
	CONSTEVAL_CHECK( to_bits( mclo::float16_t( half_denorm_min * 1.0001f ) ) == 0x0001u );
	CONSTEVAL_CHECK( to_bits( mclo::float16_t( -half_denorm_min * 1.0001f ) ) == 0x8001u );
	// Tie between 0x0001 (odd) and 0x0002 (even) -> 0x0002.
	CONSTEVAL_CHECK( to_bits( mclo::float16_t( 3.0f * half_denorm_min ) ) == 0x0002u );
	// Tie between 0x0002 (even) and 0x0003 (odd) -> 0x0002.
	CONSTEVAL_CHECK( to_bits( mclo::float16_t( 5.0f * half_denorm_min ) ) == 0x0002u );
	// Subnormal carrying into smallest normal 0x0400 (2^-14).
	constexpr float subnormal_to_normal_tie = 2047.0f * half_denorm_min;
	CONSTEVAL_CHECK( to_bits( mclo::float16_t( subnormal_to_normal_tie ) ) == 0x0400u );

	// Direct double conversion avoids double-rounding:
	// 1.0 + 2^-11 + 2^-40 rounds to 1.0 + 2^-11 in float (which would tie-to-even down to 0x3C00),
	// but in double it is strictly above the midpoint and must round directly up to 0x3C01.
	constexpr double just_above_midpoint = 1.0 + ( 1.0 / 2048.0 ) + ( 1.0 / 1099511627776.0 );
	CONSTEVAL_CHECK( to_bits( mclo::float16_t( just_above_midpoint ) ) == 0x3C01u );
	constexpr auto extended = 1.0L + 0x1p-11L + 0x1p-60L;
	CONSTEVAL_CHECK(
		to_bits( mclo::float16_t( extended ) ) == ( std::numeric_limits<long double>::digits > 53 ? 0x3C01u : 0x3C00u )
	);
	CONSTEVAL_CHECK( to_bits( mclo::float16_t( -0.0L ) ) == 0x8000u );
	CONSTEVAL_CHECK( to_bits( mclo::float16_t( std::numeric_limits<long double>::max() ) ) == 0x7C00u );
}

TEST_CASE( "float16_t, integer conversions, handle exact and overflowing values", "[numeric][float16]" )
{
	CONSTEVAL_CHECK( static_cast<float>( mclo::float16_t( 0 ) ) == 0.0f );
	CONSTEVAL_CHECK( static_cast<float>( mclo::float16_t( 42 ) ) == 42.0f );
	CONSTEVAL_CHECK( static_cast<float>( mclo::float16_t( -2048 ) ) == -2048.0f );
	CONSTEVAL_CHECK( static_cast<float>( mclo::float16_t( 2048 ) ) == 2048.0f );
	// 2049 is halfway between 2048 (even) and 2050 (odd) -> ties to even -> 2048.
	CONSTEVAL_CHECK( static_cast<float>( mclo::float16_t( 2049 ) ) == 2048.0f );
	// 2051 is halfway between 2050 (odd) and 2052 (even) -> ties to even -> 2052.
	CONSTEVAL_CHECK( static_cast<float>( mclo::float16_t( 2051 ) ) == 2052.0f );
	CONSTEVAL_CHECK( mclo::isinf( mclo::float16_t( 100000 ) ) );
	CONSTEVAL_CHECK( mclo::isinf( mclo::float16_t( std::numeric_limits<std::uint64_t>::max() ) ) );
	CONSTEVAL_CHECK( mclo::isinf( mclo::float16_t( std::numeric_limits<std::int64_t>::min() ) ) );
}

TEST_CASE( "float16_t, arithmetic operations, match IEEE 754 binary16", "[numeric][float16]" )
{
	constexpr mclo::float16_t a( 1.5f );
	constexpr mclo::float16_t b( 2.25f );

	CONSTEVAL_CHECK( static_cast<float>( +a ) == 1.5f );
	CONSTEVAL_CHECK( static_cast<float>( -a ) == -1.5f );
	CONSTEVAL_CHECK( to_bits( -mclo::float16_t( 0.0f ) ) == 0x8000u );
	CONSTEVAL_CHECK( static_cast<float>( a + b ) == 3.75f );
	CONSTEVAL_CHECK( static_cast<float>( b - a ) == 0.75f );
	CONSTEVAL_CHECK( static_cast<float>( a * b ) == 3.375f );
	CONSTEVAL_CHECK( static_cast<float>( b / a ) == 1.5f );

	constexpr auto compound_result = []() constexpr {
		mclo::float16_t v( 2.0f );
		v += mclo::float16_t( 3.0f );
		v -= mclo::float16_t( 1.0f );
		v *= mclo::float16_t( 2.5f );
		v /= mclo::float16_t( 2.0f );
		return v;
	}();
	CONSTEVAL_CHECK( static_cast<float>( compound_result ) == 5.0f );

	// Mixed float16_t + float widens to float without ambiguity.
	constexpr auto mixed = a + 0.5f;
	static_assert( std::same_as<decltype( mixed ), const float> );
	CONSTEVAL_CHECK( mixed == 2.0f );
}

TEST_CASE( "float16_t, comparisons, obey IEEE 754 ordering including signed zero and NaN", "[numeric][float16]" )
{
	constexpr mclo::float16_t pos_zero( 0.0f );
	constexpr mclo::float16_t neg_zero( -0.0f );
	constexpr mclo::float16_t one( 1.0f );
	constexpr mclo::float16_t neg_one( -1.0f );
	constexpr mclo::float16_t inf = std::numeric_limits<mclo::float16_t>::infinity();
	constexpr mclo::float16_t nan = std::numeric_limits<mclo::float16_t>::quiet_NaN();

	CONSTEVAL_CHECK( pos_zero == neg_zero );
	CONSTEVAL_CHECK( ( pos_zero <=> neg_zero ) == std::partial_ordering::equivalent );
	CONSTEVAL_CHECK( ( neg_one <=> neg_one ) == std::partial_ordering::equivalent );
	CONSTEVAL_CHECK( ( inf <=> inf ) == std::partial_ordering::equivalent );
	CONSTEVAL_CHECK( neg_one < pos_zero );
	CONSTEVAL_CHECK( pos_zero < one );
	CONSTEVAL_CHECK( one < inf );
	CONSTEVAL_CHECK( -inf < neg_one );

	CONSTEVAL_CHECK_FALSE( nan == nan );
	CONSTEVAL_CHECK( nan != nan );
	CONSTEVAL_CHECK_FALSE( nan < one );
	CONSTEVAL_CHECK_FALSE( nan > one );
	CONSTEVAL_CHECK( ( nan <=> one ) == std::partial_ordering::unordered );
	CONSTEVAL_CHECK( ( nan <=> nan ) == std::partial_ordering::unordered );
}

TEST_CASE( "float16_t, numeric_limits, matches IEEE 754 binary16 constants", "[numeric][float16]" )
{
	using limits = std::numeric_limits<mclo::float16_t>;

	STATIC_CHECK( limits::is_specialized );
	STATIC_CHECK( limits::is_signed );
	STATIC_CHECK_FALSE( limits::is_integer );
	STATIC_CHECK_FALSE( limits::is_exact );
	STATIC_CHECK( limits::has_infinity );
	STATIC_CHECK( limits::has_quiet_NaN );
	STATIC_CHECK( limits::has_signaling_NaN );
	STATIC_CHECK( limits::is_iec559 );
	STATIC_CHECK( limits::is_bounded );
	STATIC_CHECK_FALSE( limits::is_modulo );
	STATIC_CHECK( limits::digits == 11 );
	STATIC_CHECK( limits::digits10 == 3 );
	STATIC_CHECK( limits::max_digits10 == 5 );
	STATIC_CHECK( limits::radix == 2 );
	STATIC_CHECK( limits::min_exponent == -13 );
	STATIC_CHECK( limits::min_exponent10 == -4 );
	STATIC_CHECK( limits::max_exponent == 16 );
	STATIC_CHECK( limits::max_exponent10 == 4 );

	CONSTEVAL_CHECK( static_cast<float>( limits::max() ) == 65504.0f );
	CONSTEVAL_CHECK( static_cast<float>( limits::lowest() ) == -65504.0f );
	CONSTEVAL_CHECK( static_cast<float>( limits::min() ) == 1.0f / 16384.0f );
	CONSTEVAL_CHECK( static_cast<float>( limits::denorm_min() ) == 1.0f / 16777216.0f );
	CONSTEVAL_CHECK( static_cast<float>( limits::epsilon() ) == 1.0f / 1024.0f );
	CONSTEVAL_CHECK( static_cast<float>( limits::round_error() ) == 0.5f );
	CONSTEVAL_CHECK( mclo::isinf( limits::infinity() ) );
	CONSTEVAL_CHECK_FALSE( mclo::signbit( limits::infinity() ) );
	CONSTEVAL_CHECK( mclo::isnan( limits::quiet_NaN() ) );
	CONSTEVAL_CHECK( mclo::isnan( limits::signaling_NaN() ) );
}

TEST_CASE( "float16_t, math helpers, match IEEE 754 semantics", "[numeric][float16]" )
{
	CONSTEVAL_CHECK( mclo::abs( -3.5_f16 ) == 3.5_f16 );
	CONSTEVAL_CHECK( to_bits( mclo::abs( mclo::float16_t( -0.0f ) ) ) == 0x0000u );
	CONSTEVAL_CHECK( mclo::signbit( -1.0_f16 ) );
	CONSTEVAL_CHECK_FALSE( mclo::signbit( 1.0_f16 ) );
	CONSTEVAL_CHECK( mclo::copysign( 2.0_f16, -1.0_f16 ) == -2.0_f16 );
	CONSTEVAL_CHECK( mclo::copysign( -2.0_f16, 1.0_f16 ) == 2.0_f16 );
	CONSTEVAL_CHECK( mclo::isfinite( 1.0_f16 ) );
	CONSTEVAL_CHECK_FALSE( mclo::isfinite( std::numeric_limits<mclo::float16_t>::infinity() ) );
	CONSTEVAL_CHECK_FALSE( mclo::isfinite( std::numeric_limits<mclo::float16_t>::quiet_NaN() ) );

	CHECK( mclo::floor( 2.75_f16 ) == 2.0_f16 );
	CHECK( mclo::floor( -2.25_f16 ) == -3.0_f16 );
	CHECK( mclo::ceil( 2.25_f16 ) == 3.0_f16 );
	CHECK( mclo::ceil( -2.75_f16 ) == -2.0_f16 );
	CHECK( mclo::trunc( -2.75_f16 ) == -2.0_f16 );
	CHECK( mclo::round( 2.5_f16 ) == 3.0_f16 );
	CHECK( mclo::round( -2.5_f16 ) == -3.0_f16 );
	CHECK( mclo::sqrt( 9.0_f16 ) == 3.0_f16 );
	CHECK( mclo::fma( 2.0_f16, 3.0_f16, 1.5_f16 ) == 7.5_f16 );
	CHECK( mclo::fmin( 2.0_f16, 3.0_f16 ) == 2.0_f16 );
	CHECK( mclo::fmin( std::numeric_limits<mclo::float16_t>::quiet_NaN(), 3.0_f16 ) == 3.0_f16 );
	CHECK( mclo::fmax( 2.0_f16, 3.0_f16 ) == 3.0_f16 );
	CHECK( mclo::fmax( 2.0_f16, std::numeric_limits<mclo::float16_t>::quiet_NaN() ) == 2.0_f16 );
}

TEST_CASE( "float16_t, hash, produces equal hashes for positive and negative zero", "[numeric][float16]" )
{
	const std::hash<mclo::float16_t> hasher;
	CHECK( hasher( mclo::float16_t( 0.0f ) ) == hasher( mclo::float16_t( -0.0f ) ) );

	std::unordered_set<mclo::float16_t> set;
	set.insert( 0.0_f16 );
	set.insert( mclo::float16_t( -0.0f ) );
	set.insert( 1.5_f16 );
	CHECK( set.size() == 2 );
	CHECK( set.contains( 1.5_f16 ) );
}

TEST_CASE( "float16_t, literals, produce expected compile-time values", "[numeric][float16]" )
{
	CONSTEVAL_CHECK( static_cast<float>( 1.5_f16 ) == 1.5f );
	CONSTEVAL_CHECK( static_cast<float>( -0.25_f16 ) == -0.25f );
	CONSTEVAL_CHECK( static_cast<float>( 42_f16 ) == 42.0f );
}

TEST_CASE( "float16_t, formatting and streams, roundtrip decimal text", "[numeric][float16]" )
{
	CHECK( std::format( "{}", 1.5_f16 ) == "1.5" );
	CHECK( std::format( "{:.2f}", 3.25_f16 ) == "3.25" );

	std::stringstream ss;
	ss << -2.5_f16;
	CHECK( ss.str() == "-2.5" );

	mclo::float16_t parsed{};
	ss >> parsed;
	CHECK( parsed == -2.5_f16 );
}

#if !defined( __STDCPP_FLOAT16_T__ ) || !__has_include( <stdfloat> )
TEST_CASE(
	"float16_t decimal input, extract near midpoints, round once and preserve trailing characters", "[numeric][float16]"
)
{
	std::istringstream input(
		"1.00048828125000001 1.00048828125 -1.00146484374999999999999999999999999 "
		"65519.9999999999999 -2.98023223876953125e-8 +.29802322387695312500000000000001E-7!"
	);
	for ( const auto bits : { 0x3C01u, 0x3C00u, 0xBC01u, 0x7BFFu, 0x8000u, 0x0001u } )
	{
		mclo::float16_t parsed{};
		input >> parsed;
		CHECK_FALSE( input.fail() );
		CHECK( to_bits( parsed ) == bits );
	}
	CHECK( input.peek() == '!' );

	std::wistringstream localized( L"1.234,5" );
	localized.imbue( std::locale( std::locale::classic(), new decimal_comma ) );
	mclo::float16_t parsed{};
	localized >> parsed;
	CHECK( parsed == 1234.5_f16 );
	CHECK( localized.eof() );

	std::istringstream unlimited( "12,345.5" );
	unlimited.imbue( std::locale( std::locale::classic(), new unlimited_upper_grouping ) );
	unlimited >> parsed;
	CHECK_FALSE( unlimited.fail() );
	CHECK( parsed == 12345.5_f16 );

	std::istringstream extra_separator( "0,01,234" );
	extra_separator.imbue( unlimited.getloc() );
	extra_separator >> parsed;
	CHECK( extra_separator.fail() );
	CHECK( parsed == 12345.5_f16 );
}

TEST_CASE( "float16_t stream input, non-finite literals, parse inf infinity and nan like float", "[numeric][float16]" )
{
	std::istringstream input( "inf -INF +Infinity -InFiNiTy nan -NaN nan(123_abc) inf!" );
	mclo::float16_t v{};

	input >> v;
	CHECK( mclo::isinf( v ) );
	CHECK_FALSE( mclo::signbit( v ) );

	input >> v;
	CHECK( mclo::isinf( v ) );
	CHECK( mclo::signbit( v ) );

	input >> v;
	CHECK( mclo::isinf( v ) );
	CHECK_FALSE( mclo::signbit( v ) );

	input >> v;
	CHECK( mclo::isinf( v ) );
	CHECK( mclo::signbit( v ) );

	input >> v;
	CHECK( mclo::isnan( v ) );
	CHECK_FALSE( mclo::signbit( v ) );

	input >> v;
	CHECK( mclo::isnan( v ) );
	CHECK( mclo::signbit( v ) );

	input >> v;
	CHECK( mclo::isnan( v ) );
	CHECK_FALSE( mclo::signbit( v ) );

	input >> v;
	CHECK( mclo::isinf( v ) );
	CHECK( input.peek() == '!' );

	// Stream roundtrip for +/-infinity and NaN.
	std::stringstream rt;
	rt << std::numeric_limits<mclo::float16_t>::infinity() << ' ' << -std::numeric_limits<mclo::float16_t>::infinity()
	   << ' ' << std::numeric_limits<mclo::float16_t>::quiet_NaN();
	mclo::float16_t r1{}, r2{}, r3{};
	rt >> r1 >> r2 >> r3;
	CHECK_FALSE( rt.fail() );
	CHECK( mclo::isinf( r1 ) );
	CHECK_FALSE( mclo::signbit( r1 ) );
	CHECK( mclo::isinf( r2 ) );
	CHECK( mclo::signbit( r2 ) );
	CHECK( mclo::isnan( r3 ) );
}

TEST_CASE(
	"float16_t decimal input, extract invalid or overflowing values, fail without modifying destination",
	"[numeric][float16]"
)
{
	for ( const char* text :
		  { "65520",
			"99999.99999999999999999999999999",
			"-1e9",
			"1e999999999999999999999",
			"123456789e9223372036854775799",
			"1e-",
			".",
			"in",
			"infi",
			"na",
			"nan(abc",
			"nan(a+b)",
			"xyz" } )
	{
		std::istringstream input( text );
		auto parsed = 42_f16;
		input >> parsed;
		CHECK( input.fail() );
		CHECK( parsed == 42_f16 );
	}

	// The low byte of each non-ASCII character would match an ASCII letter if narrowed first.
	for ( const wchar_t* text : { L"\u0169nf", L"nan(\u0161)" } )
	{
		std::wistringstream input( text );
		auto parsed = 42_f16;
		input >> parsed;
		CHECK( input.fail() );
		CHECK( parsed == 42_f16 );
	}
}
#endif
