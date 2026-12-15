#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "consteval_check.hpp"

#include "mclo/numeric/fixed_point.hpp"
#include "mclo/numeric/fixed_point_io.hpp"

#include <algorithm>
#include <cstdint>
#include <format>
#include <iterator>
#include <sstream>
#include <string>

using namespace Catch::Matchers;

namespace
{
	// Binary, 16 fractional bits, scale 65536
	using binary = mclo::fixed_point<std::int32_t, 16>;
	// Unsigned binary, same scale
	using ubinary = mclo::fixed_point<std::uint32_t, 16>;
	// Decimal, 4 fractional digits, scale 10000
	using decimal = mclo::fixed_point<std::int32_t, 4, mclo::fixed_point_base::decimal>;

	constexpr std::int32_t binary_scale = 65536;
	constexpr std::int32_t decimal_scale = 10000;

	template <typename Rep>
	concept valid_rep = requires { typename mclo::fixed_point<Rep, 4>; };

	static_assert( !valid_rep<const int> );
	static_assert( !valid_rep<volatile unsigned> );

	template <typename T>
	concept accepts_scalar = requires( binary x, T y ) { x * y; } || requires( binary x, T y ) { y * x; }
		|| requires( binary x, T y ) { x / y; } || requires( binary x, T y ) { x *= y; }
		|| requires( binary x, T y ) { x /= y; };

	static_assert( !accepts_scalar<double> );

	struct string_format_context
	{
		using iterator = std::back_insert_iterator<std::string>;
		std::string text;

		iterator out()
		{
			return std::back_inserter( text );
		}
	};

	struct custom_traits : std::char_traits<char>
	{
	};
}

TEST_CASE( "fixed_point default construction is zero", "[math][fixed_point]" )
{
	CONSTEVAL_CHECK( binary().underlying() == 0 );
	CONSTEVAL_CHECK( decimal().underlying() == 0 );
	CONSTEVAL_CHECK( static_cast<double>( binary() ) == 0.0 );
}

TEST_CASE( "fixed_point construction from whole integer", "[math][fixed_point]" )
{
	CONSTEVAL_CHECK( binary( 3 ).underlying() == 3 * binary_scale );
	CONSTEVAL_CHECK( decimal( 3 ).underlying() == 3 * decimal_scale );
	CONSTEVAL_CHECK( binary( -2 ).underlying() == -2 * binary_scale );
}

TEST_CASE( "fixed_point construction from underlying", "[math][fixed_point]" )
{
	CONSTEVAL_CHECK( binary( mclo::from_underlying, binary_scale ).underlying() == binary_scale );
	CONSTEVAL_CHECK( static_cast<double>( binary( mclo::from_underlying, binary_scale ) ) == 1.0 );
}

TEST_CASE( "fixed_point construction from floating point truncates toward zero", "[math][fixed_point]" )
{
	// Decimal represents tenths/hundredths exactly
	CONSTEVAL_CHECK( decimal( 1.25 ).underlying() == 12500 );
	CONSTEVAL_CHECK( decimal( -1.25 ).underlying() == -12500 );

	// Binary represents halves and quarters exactly
	CONSTEVAL_CHECK( binary( 0.5 ).underlying() == binary_scale / 2 );
	CONSTEVAL_CHECK( binary( 0.25 ).underlying() == binary_scale / 4 );
}

TEST_CASE( "fixed_point converts back to floating point", "[math][fixed_point]" )
{
	CHECK_THAT( static_cast<double>( decimal( 1.25 ) ), WithinRel( 1.25 ) );
	CHECK_THAT( static_cast<double>( binary( 0.75 ) ), WithinRel( 0.75 ) );
}

TEST_CASE(
	"fixed_point from float near a precision boundary, scale, preserves representable raw values", "[math][fixed_point]"
)
{
	using cents = mclo::fixed_point<std::int32_t, 2, mclo::fixed_point_base::decimal>;
	using whole = mclo::fixed_point<std::uint64_t, 0>;

	CONSTEVAL_CHECK( cents( 21474836.0f ).underlying() == 2147483600 );
	CONSTEVAL_CHECK( mclo::fixed_d32( 134219.0f ).underlying() == 134219000 );
	CONSTEVAL_CHECK( mclo::fixed_b64( -2147483648.0 ) == std::numeric_limits<mclo::fixed_b64>::lowest() );
	CONSTEVAL_CHECK( whole( 0x1.fffffffffffffp63 ).underlying() == 18446744073709549568ULL );
}

TEST_CASE( "fixed_point addition and subtraction", "[math][fixed_point]" )
{
	CONSTEVAL_CHECK( binary( 2 ) + binary( 3 ) == binary( 5 ) );
	CONSTEVAL_CHECK( binary( 5 ) - binary( 3 ) == binary( 2 ) );

	// Decimal addition is exact for base 10 fractions
	CONSTEVAL_CHECK( ( decimal( 1.25 ) + decimal( 2.50 ) ).underlying() == 37500 );
	CONSTEVAL_CHECK( ( decimal( 0.30 ) + decimal( 0.30 ) + decimal( 0.30 ) ).underlying() == 9000 );
}

TEST_CASE( "fixed_point multiplication", "[math][fixed_point]" )
{
	CONSTEVAL_CHECK( binary( 2 ) * binary( 3 ) == binary( 6 ) );
	CONSTEVAL_CHECK( ( binary( 1.5 ) * binary( 2 ) ).underlying() == 3 * binary_scale );

	CONSTEVAL_CHECK( ( decimal( 1.5 ) * decimal( 2 ) ).underlying() == 3 * decimal_scale );
	CONSTEVAL_CHECK( ( decimal( 0.5 ) * decimal( 0.5 ) ).underlying() == 2500 );
}

TEST_CASE( "fixed_point division truncates toward zero", "[math][fixed_point]" )
{
	CONSTEVAL_CHECK( binary( 6 ) / binary( 2 ) == binary( 3 ) );
	CONSTEVAL_CHECK( ( binary( 1 ) / binary( 2 ) ).underlying() == binary_scale / 2 );

	CONSTEVAL_CHECK( decimal( 6 ) / decimal( 2 ) == decimal( 3 ) );
	CONSTEVAL_CHECK( ( decimal( 1 ) / decimal( 4 ) ).underlying() == 2500 );
}

TEST_CASE( "fixed_point scalar multiplication and division", "[math][fixed_point]" )
{
	CONSTEVAL_CHECK( ( binary( 1.5 ) * 2 ).underlying() == 3 * binary_scale );
	CONSTEVAL_CHECK( ( 2 * binary( 1.5 ) ).underlying() == 3 * binary_scale );
	CONSTEVAL_CHECK( ( binary( 3 ) / 2 ).underlying() == binary( 1.5 ).underlying() );
}

TEST_CASE(
	"fixed_point with mixed integer scalars, multiply and divide, widens before arithmetic", "[math][fixed_point]"
)
{
	using small = mclo::fixed_b16;
	using large = mclo::fixed_b64;
	constexpr auto minimum = std::numeric_limits<large>::lowest();

	CONSTEVAL_CHECK( small( -1 ) * std::int16_t( -1 ) == small( 1 ) );
	CONSTEVAL_CHECK( -1 * small( -1 ) == small( 1 ) );
	CONSTEVAL_CHECK( small( 2 ) / 65536 == small( 0 ) );
	CONSTEVAL_CHECK( small( -4 ) / 2u == small( -2 ) );
	CONSTEVAL_CHECK( minimum / -1 == minimum );
	CONSTEVAL_CHECK( minimum / std::numeric_limits<std::uint64_t>::max() == large( 0 ) );

	small value( -1 );
	value *= -1;
	CHECK( value == small( 1 ) );
	value /= 65536;
	CHECK( value == small( 0 ) );
}

TEST_CASE( "fixed_point unary negation", "[math][fixed_point]" )
{
	CONSTEVAL_CHECK( ( -binary( 3 ) ).underlying() == -3 * binary_scale );
	CONSTEVAL_CHECK( -binary( 3 ) == binary( -3 ) );
	CONSTEVAL_CHECK( -decimal( 1.25 ) == decimal( -1.25 ) );
}

TEST_CASE( "fixed_point compound assignment", "[math][fixed_point]" )
{
	binary value( 1 );
	value += binary( 2 );
	CHECK( value == binary( 3 ) );
	value -= binary( 1 );
	CHECK( value == binary( 2 ) );
	value *= binary( 3 );
	CHECK( value == binary( 6 ) );
	value /= binary( 2 );
	CHECK( value == binary( 3 ) );
	value *= 2;
	CHECK( value == binary( 6 ) );
	value /= 2;
	CHECK( value == binary( 3 ) );
}

TEST_CASE( "fixed_point increment and decrement", "[math][fixed_point]" )
{
	binary value( 1 );
	CHECK( ++value == binary( 2 ) );
	CHECK( value == binary( 2 ) );
	CHECK( value++ == binary( 2 ) );
	CHECK( value == binary( 3 ) );
	CHECK( --value == binary( 2 ) );
	CHECK( value == binary( 2 ) );
	CHECK( value-- == binary( 2 ) );
	CHECK( value == binary( 1 ) );

	decimal frac( 1.25 );
	++frac;
	CHECK( frac == decimal( 2.25 ) );
	--frac;
	CHECK( frac == decimal( 1.25 ) );
}

TEST_CASE( "fixed_point comparison", "[math][fixed_point]" )
{
	CONSTEVAL_CHECK( binary( 1 ) < binary( 2 ) );
	CONSTEVAL_CHECK( binary( 2 ) > binary( 1 ) );
	CONSTEVAL_CHECK( binary( 2 ) == binary( 2 ) );
	CONSTEVAL_CHECK( binary( 1 ) != binary( 2 ) );
	CONSTEVAL_CHECK( decimal( -1.5 ) < decimal( 1.5 ) );
}

TEST_CASE( "fixed_point overflow wraps like a built in integer", "[math][fixed_point]" )
{
	using limits = std::numeric_limits<binary>;
	const binary wrapped = limits::max() + limits::epsilon();
	CONSTEVAL_CHECK( ( limits::max() + limits::epsilon() ).underlying() == std::numeric_limits<std::int32_t>::min() );
	CHECK( wrapped.underlying() == std::numeric_limits<std::int32_t>::min() );
}

TEST_CASE( "fixed_point unsigned representation", "[math][fixed_point]" )
{
	CONSTEVAL_CHECK( ubinary( 2 ) + ubinary( 3 ) == ubinary( 5 ) );
	CONSTEVAL_CHECK( ( ubinary( 1.5 ) * ubinary( 2 ) ).underlying() == 3u * binary_scale );
	CONSTEVAL_CHECK( !std::numeric_limits<ubinary>::is_signed );
}

TEST_CASE( "fixed_point 64 bit instantiations", "[math][fixed_point]" )
{
	// 128 bit intermediary arithmetic, exercised at compile time since the extended integer is constexpr capable
	CONSTEVAL_CHECK( mclo::fixed_b64( 2 ) * mclo::fixed_b64( 3 ) == mclo::fixed_b64( 6 ) );
	CONSTEVAL_CHECK( mclo::fixed_b64( 6 ) / mclo::fixed_b64( 2 ) == mclo::fixed_b64( 3 ) );
	CONSTEVAL_CHECK( ( mclo::fixed_d64( 1.5 ) * mclo::fixed_d64( 2 ) ).underlying() == 3 * 1000000000LL );
	CHECK_THAT( static_cast<double>( mclo::fixed_d64( 1.25 ) ), WithinRel( 1.25 ) );
}

TEST_CASE( "fixed_point numeric_limits", "[math][fixed_point]" )
{
	using binary_limits = std::numeric_limits<binary>;
	STATIC_CHECK( binary_limits::is_specialized );
	STATIC_CHECK( binary_limits::is_signed );
	STATIC_CHECK_FALSE( binary_limits::is_integer );
	STATIC_CHECK( binary_limits::is_exact );
	STATIC_CHECK( binary_limits::is_bounded );
	STATIC_CHECK( binary_limits::is_modulo );
	STATIC_CHECK( binary_limits::radix == 2 );
	STATIC_CHECK( binary_limits::digits == std::numeric_limits<std::int32_t>::digits );
	STATIC_CHECK( binary_limits::epsilon().underlying() == 1 );
	STATIC_CHECK( binary_limits::max().underlying() == std::numeric_limits<std::int32_t>::max() );
	STATIC_CHECK( binary_limits::min() == binary_limits::lowest() );
	STATIC_CHECK( binary_limits::lowest().underlying() == std::numeric_limits<std::int32_t>::lowest() );
	STATIC_CHECK( std::numeric_limits<ubinary>::min() == ubinary( 0 ) );
	STATIC_CHECK( binary_limits::infinity() == binary() );
	STATIC_CHECK( binary_limits::quiet_NaN() == binary() );
	STATIC_CHECK( binary_limits::signaling_NaN() == binary() );
	STATIC_CHECK( binary_limits::denorm_min() == binary() );

	STATIC_CHECK( std::numeric_limits<decimal>::radix == 10 );
	STATIC_CHECK( std::numeric_limits<decimal>::digits == std::numeric_limits<std::int32_t>::digits10 );
}

TEST_CASE( "fixed_point user defined literals", "[math][fixed_point]" )
{
	using namespace mclo::literals;

	CONSTEVAL_CHECK( 1.5_fb16 == mclo::fixed_b16( 1.5 ) );
	CONSTEVAL_CHECK( 3_fb16 == mclo::fixed_b16( 3 ) );
	CONSTEVAL_CHECK( 1.5_fb32 == mclo::fixed_b32( 1.5 ) );
	CONSTEVAL_CHECK( 3_fb32 == mclo::fixed_b32( 3 ) );
	CONSTEVAL_CHECK( 1.25_fd32 == mclo::fixed_d32( 1.25 ) );
	CONSTEVAL_CHECK( 3_fd32 == mclo::fixed_d32( 3 ) );

	CHECK( 1.5_fb64 == mclo::fixed_b64( 1.5 ) );
	CHECK( 3_fb64 == mclo::fixed_b64( 3 ) );
	CHECK( 1.25_fd64 == mclo::fixed_d64( 1.25 ) );
	CHECK( 3_fd64 == mclo::fixed_d64( 3 ) );
}

TEST_CASE(
	"fixed_point literals at representation boundaries, convert, preserve every raw digit", "[math][fixed_point]"
)
{
	using namespace mclo::literals;

	STATIC_CHECK( ( 1.001_fd32 ).underlying() == 1001 );
	STATIC_CHECK( 127.99609375_fb16 == std::numeric_limits<mclo::fixed_b16>::max() );
	STATIC_CHECK( 32767.9999847412109375_fb32 == std::numeric_limits<mclo::fixed_b32>::max() );
	STATIC_CHECK( 2147483647.99999999976716935634613037109375_fb64 == std::numeric_limits<mclo::fixed_b64>::max() );
	STATIC_CHECK( 2147483.647_fd32 == std::numeric_limits<mclo::fixed_d32>::max() );
	STATIC_CHECK( 9223372036.854775807_fd64 == std::numeric_limits<mclo::fixed_d64>::max() );
	STATIC_CHECK( ( 0.00000000023283064365386962890625_fb64 ).underlying() == 1 );
}

TEST_CASE( "inexact binary fixed_point literals, convert, truncate toward zero", "[math][fixed_point]" )
{
	using namespace mclo::literals;

	STATIC_CHECK( ( 0.1_fb16 ).underlying() == 25 );
	STATIC_CHECK( ( -0.1_fb32 ).underlying() == -6553 );
	STATIC_CHECK( ( 0.1_fb64 ).underlying() == 429496729 );
	STATIC_CHECK( 0x1p-33_fb64 == 0_fb64 );
	STATIC_CHECK( 1e-100000_fb16 == 0_fb16 );
}

TEST_CASE(
	"fixed_point literals with excess decimal precision or overflow, parse, reject before truncation",
	"[math][fixed_point]"
)
{
	using mclo::detail::parse_fixed_point_literal;

	STATIC_CHECK_FALSE( parse_fixed_point_literal<mclo::fixed_d32>( "1.2345" ).has_value() );
	STATIC_CHECK_FALSE( parse_fixed_point_literal<mclo::fixed_d64>( "0x1p-10" ).has_value() );
	STATIC_CHECK_FALSE( parse_fixed_point_literal<mclo::fixed_b16>( "128" ).has_value() );
	STATIC_CHECK_FALSE( parse_fixed_point_literal<mclo::fixed_b16>( "127.996093751" ).has_value() );
	STATIC_CHECK_FALSE( parse_fixed_point_literal<mclo::fixed_d64>( "9223372036.854775808" ).has_value() );
}

TEST_CASE(
	"fixed_point literals with separators and exponents, convert, respect the source radix", "[math][fixed_point]"
)
{
	using namespace mclo::literals;

	STATIC_CHECK( 0b1'010_fb16 == 10_fb16 );
	STATIC_CHECK( 012_fb32 == 10_fb32 );
	STATIC_CHECK( 0x1e_fd32 == 30_fd32 );
	STATIC_CHECK( 1'001e-3_fd32 == 1.001_fd32 );
	STATIC_CHECK( .00125e+3_fd64 == 1.25_fd64 );
	STATIC_CHECK( 0x1.8p-1_fb16 == 0.75_fb16 );
	STATIC_CHECK( 0x1p-32_fb64 == std::numeric_limits<mclo::fixed_b64>::epsilon() );
	STATIC_CHECK( 0X1.FP+3_fd32 == 15.5_fd32 );
}

TEST_CASE( "fixed_point abs", "[math][fixed_point]" )
{
	CONSTEVAL_CHECK( abs( binary( -2 ) ) == binary( 2 ) );
	CONSTEVAL_CHECK( abs( binary( 2 ) ) == binary( 2 ) );
	CONSTEVAL_CHECK( abs( binary( 1.5 ) ) == binary( 1.5 ) );
	CONSTEVAL_CHECK( abs( binary( -1.5 ) ) == binary( 1.5 ) );
}

TEST_CASE( "fixed_point floor", "[math][fixed_point]" )
{
	CONSTEVAL_CHECK( floor( binary( 1.5 ) ) == binary( 1 ) );
	CONSTEVAL_CHECK( floor( binary( -1.5 ) ) == binary( -2 ) );
	CONSTEVAL_CHECK( floor( binary( 2 ) ) == binary( 2 ) );
	CONSTEVAL_CHECK( floor( ubinary( 1.5 ) ) == ubinary( 1 ) );
}

TEST_CASE( "fixed_point ceil", "[math][fixed_point]" )
{
	CONSTEVAL_CHECK( ceil( binary( 1.5 ) ) == binary( 2 ) );
	CONSTEVAL_CHECK( ceil( binary( -1.5 ) ) == binary( -1 ) );
	CONSTEVAL_CHECK( ceil( binary( 2 ) ) == binary( 2 ) );
	CONSTEVAL_CHECK( ceil( ubinary( 1.5 ) ) == ubinary( 2 ) );
}

TEST_CASE( "fixed_point trunc", "[math][fixed_point]" )
{
	CONSTEVAL_CHECK( trunc( binary( 1.5 ) ) == binary( 1 ) );
	CONSTEVAL_CHECK( trunc( binary( -1.5 ) ) == binary( -1 ) );
	CONSTEVAL_CHECK( trunc( binary( 2 ) ) == binary( 2 ) );
}

TEST_CASE( "fixed_point round", "[math][fixed_point]" )
{
	CONSTEVAL_CHECK( round( binary( 1.5 ) ) == binary( 2 ) );
	CONSTEVAL_CHECK( round( binary( 1.25 ) ) == binary( 1 ) );
	CONSTEVAL_CHECK( round( binary( -1.5 ) ) == binary( -2 ) );
	CONSTEVAL_CHECK( round( binary( -1.25 ) ) == binary( -1 ) );
}

TEST_CASE( "fixed_point frac", "[math][fixed_point]" )
{
	CONSTEVAL_CHECK( frac( binary( 1.5 ) ) == binary( 0.5 ) );
	CONSTEVAL_CHECK( frac( binary( -1.5 ) ) == binary( -0.5 ) );
	CONSTEVAL_CHECK( frac( binary( 2 ) ) == binary( 0 ) );
}

TEST_CASE( "fixed_point lerp", "[math][fixed_point]" )
{
	CONSTEVAL_CHECK( lerp( binary( 2 ), binary( 4 ), binary( 0 ) ) == binary( 2 ) );
	CONSTEVAL_CHECK( lerp( binary( 2 ), binary( 4 ), binary( 1 ) ) == binary( 4 ) );
	CONSTEVAL_CHECK( lerp( binary( 2 ), binary( 4 ), binary( 0.5 ) ) == binary( 3 ) );
}

TEST_CASE( "fixed_point endpoints wider than the representation, lerp, preserves the midpoint", "[math][fixed_point]" )
{
	using small = mclo::fixed_b16;
	using large = mclo::fixed_b64;
	using limits = std::numeric_limits<large>;
	using ularge = mclo::fixed_point<std::uint64_t, 63>;

	CONSTEVAL_CHECK( lerp( small( -100 ), small( 100 ), small( 0.5 ) ) == small( 0 ) );
	CONSTEVAL_CHECK( lerp( ubinary( 4 ), ubinary( 2 ), ubinary( 0.5 ) ) == ubinary( 3 ) );
	CONSTEVAL_CHECK( lerp( limits::lowest(), limits::max(), large( 0.5 ) ).underlying() == -1 );
	CONSTEVAL_CHECK( lerp( limits::max(), limits::lowest(), large( 0.5 ) ) == large( 0 ) );
	CONSTEVAL_CHECK( lerp( ularge( 1 ), ularge( 0 ), ularge( 0.5 ) ) == ularge( 0.5 ) );
}

TEST_CASE( "fixed_point clamp", "[math][fixed_point]" )
{
	CONSTEVAL_CHECK( clamp( binary( 5 ), binary( 0 ), binary( 3 ) ) == binary( 3 ) );
	CONSTEVAL_CHECK( clamp( binary( -1 ), binary( 0 ), binary( 3 ) ) == binary( 0 ) );
	CONSTEVAL_CHECK( clamp( binary( 2 ), binary( 0 ), binary( 3 ) ) == binary( 2 ) );
}

TEST_CASE( "fixed_point std min max clamp work via spaceship", "[math][fixed_point]" )
{
	CONSTEVAL_CHECK( std::min( binary( 2 ), binary( 3 ) ) == binary( 2 ) );
	CONSTEVAL_CHECK( std::max( binary( 2 ), binary( 3 ) ) == binary( 3 ) );
	CONSTEVAL_CHECK( std::clamp( binary( 5 ), binary( 0 ), binary( 3 ) ) == binary( 3 ) );
}

TEST_CASE( "fixed_point converting construction preserves value when widening", "[math][fixed_point]" )
{
	using narrow = mclo::fixed_point<std::int32_t, 8>;
	using wide = mclo::fixed_point<std::int64_t, 16>;
	CONSTEVAL_CHECK( wide( narrow( 1.5 ) ) == wide( 1.5 ) );
	CONSTEVAL_CHECK( narrow( wide( 1.5 ) ) == narrow( 1.5 ) );
}

TEST_CASE( "fixed_point converting construction between bases", "[math][fixed_point]" )
{
	CONSTEVAL_CHECK( decimal( binary( 2 ) ) == decimal( 2 ) );
	CONSTEVAL_CHECK( binary( decimal( 2 ) ) == binary( 2 ) );
	// 0.5 is exact in both representations
	CONSTEVAL_CHECK( decimal( binary( 0.5 ) ) == decimal( 0.5 ) );
}

TEST_CASE( "fixed_point converting construction truncates lost precision toward zero", "[math][fixed_point]" )
{
	using coarse = mclo::fixed_point<std::int32_t, 1, mclo::fixed_point_base::decimal>;
	// 0.45 in decimal<4> rescaled to decimal<1> keeps only 0.4
	CONSTEVAL_CHECK( coarse( decimal( 0.45 ) ) == coarse( 0.4 ) );
}

TEST_CASE( "fixed_point hashing", "[math][fixed_point]" )
{
	const std::size_t a = std::hash<binary>{}( binary( 1.5 ) );
	const std::size_t b = std::hash<binary>{}( binary( 1.5 ) );
	const std::size_t c = std::hash<binary>{}( binary( 2.5 ) );
	CHECK( a == b );
	CHECK( a != c );
}

TEST_CASE( "fixed_point stream output is exact", "[math][fixed_point]" )
{
	std::ostringstream os;
	os << binary( 1.5 );
	CHECK( os.str() == "1.5" );

	std::ostringstream negative;
	negative << binary( -2.5 );
	CHECK( negative.str() == "-2.5" );

	std::ostringstream whole;
	whole << decimal( 3 );
	CHECK( whole.str() == "3" );
}

TEST_CASE( "fixed_point stream output beats a double round trip", "[math][fixed_point]" )
{
	// 9223372036.854775807 needs 19 significant digits, more than a double can hold exactly
	std::ostringstream os;
	os << mclo::fixed_d64( mclo::from_underlying, 9223372036854775807LL );
	CHECK( os.str() == "9223372036.854775807" );

	// 2^-32 expands to exactly 32 decimal digits, reproduced exactly from the binary representation
	std::ostringstream binary_exact;
	binary_exact << mclo::fixed_b64( mclo::from_underlying, 1 );
	CHECK( binary_exact.str() == "0.00000000023283064365386962890625" );
}

TEST_CASE( "fixed_point stream input parses exactly", "[math][fixed_point]" )
{
	std::istringstream is( "2.25" );
	binary value;
	is >> value;
	CHECK( value == binary( 2.25 ) );

	std::istringstream negative( "-3.5" );
	binary neg;
	negative >> neg;
	CHECK( neg == binary( -3.5 ) );
}

TEST_CASE( "fixed_point stream input rejects malformed text", "[math][fixed_point]" )
{
	std::istringstream is( "abc" );
	binary value;
	is >> value;
	CHECK( is.fail() );
}

TEST_CASE( "fixed_point stream round trip", "[math][fixed_point]" )
{
	std::stringstream stream;
	stream << decimal( 3.75 );
	decimal value;
	stream >> value;
	CHECK( value == decimal( 3.75 ) );
}

TEST_CASE( "fixed_point at the finest binary scale, stream round trip, preserves low bits", "[math][fixed_point]" )
{
	using fine = mclo::fixed_point<std::uint64_t, 63>;
	const fine original( mclo::from_underlying, 7 );
	std::stringstream stream;
	fine restored;

	stream << original;
	stream >> restored;

	CHECK_FALSE( stream.fail() );
	CHECK( restored == original );
}

TEST_CASE(
	"fixed_point with long fractional input, stream extraction, rounds exact ties away from zero", "[math][fixed_point]"
)
{
	using fine_decimal = mclo::fixed_point<std::uint64_t, 19, mclo::fixed_point_base::decimal>;
	std::istringstream stream(
		"-0.000000000116415321826934814453125 0.0000000001164153218269348144531249999 0.00000000000000000005"
	);
	mclo::fixed_b64 tie, below;
	fine_decimal decimal_tie;

	stream >> tie >> below >> decimal_tie;

	CHECK_FALSE( stream.fail() );
	CHECK( tie.underlying() == -1 );
	CHECK( below.underlying() == 0 );
	CHECK( decimal_tie.underlying() == 1 );
}

TEST_CASE( "fixed_point with custom stream traits, insert, preserves the stream traits", "[math][fixed_point]" )
{
	std::basic_ostringstream<char, custom_traits> stream;

	stream << binary( -1.5 );

	CHECK( stream.str() == "-1.5" );
}

TEST_CASE( "fixed_point format default is exact and trimmed", "[math][fixed_point]" )
{
	CHECK( std::format( "{}", binary( 1.5 ) ) == "1.5" );
	CHECK( std::format( "{}", decimal( 3 ) ) == "3" );
	CHECK(
		std::format( "{}", mclo::fixed_d64( mclo::from_underlying, 9223372036854775807LL ) ) == "9223372036.854775807"
	);
}

TEST_CASE( "fixed_point format with precision rounds half away from zero", "[math][fixed_point]" )
{
	CHECK( std::format( "{:.2}", binary( 1.5 ) ) == "1.50" );
	CHECK( std::format( "{:.0}", binary( 1.5 ) ) == "2" );
	// 1.0050 exactly, rounded to two decimals rounds the half up
	CHECK( std::format( "{:.2}", decimal( mclo::from_underlying, 10050 ) ) == "1.01" );
}

TEST_CASE(
	"fixed_point with excess precision, format, emits all significant digits and padding", "[math][fixed_point]"
)
{
	using whole = mclo::fixed_point<int, 0>;
	using fine = mclo::fixed_point<std::uint64_t, 63>;
	const fine value( mclo::from_underlying, 7 );

	CHECK( std::format( "{:.80}", mclo::fixed_b16( 1.5 ) ) == "1.5" + std::string( 79, '0' ) );
	CHECK( std::format( L"{:.64}", whole( 2 ) ) == L"2." + std::wstring( 64, L'0' ) );
	CHECK( std::format( "{:.45}", value ) == "0.000000000000000000758941520739853103805216961" );
}

TEST_CASE(
	"fixed_point formatter with previous precision, parse empty spec, restores exact output", "[math][fixed_point]"
)
{
	std::formatter<binary> formatter;
	std::format_parse_context first( ".1}" ), second( "}" ), overflow( ".2147483648}" );
	string_format_context context;

	formatter.parse( first );
	formatter.parse( second );
	formatter.format( binary( 1.25 ), context );

	CHECK( context.text == "1.25" );
	CHECK_THROWS_AS( formatter.parse( overflow ), std::format_error );
}

TEST_CASE( "unsigned fixed_point, stream parse negative input, sets failbit", "[math][fixed_point]" )
{
	std::istringstream is( "-1.5" );
	ubinary value( 3 );

	is >> value;

	CHECK( is.fail() );
	CHECK( value == ubinary( 3 ) );
}

TEST_CASE( "fixed_point, stream parse overflowing integer with fraction, sets failbit", "[math][fixed_point]" )
{
	std::istringstream is( "99999999999999999999999999.5" );
	binary value( 3 );

	is >> value;

	CHECK( is.fail() );
	CHECK( value == binary( 3 ) );
}

TEST_CASE(
	"fixed_point with zero fractional digits, format with precision, pads trailing zeros", "[math][fixed_point]"
)
{
	using whole_only = mclo::fixed_point<std::int32_t, 0>;

	CHECK( std::format( "{:.2}", whole_only( 5 ) ) == "5.00" );
	CHECK( std::format( "{:.0}", whole_only( 5 ) ) == "5" );
}

TEST_CASE( "fixed_point near max, round, wraps cleanly without signed overflow UB", "[math][fixed_point]" )
{
	constexpr mclo::fixed_b16 near_max( mclo::from_underlying, std::numeric_limits<std::int16_t>::max() );

	CONSTEVAL_CHECK( round( near_max ).underlying() == std::numeric_limits<std::int16_t>::min() );
}

TEST_CASE(
	"binary fixed_point, converting negative value to coarser scale, truncates toward zero", "[math][fixed_point]"
)
{
	using coarse = mclo::fixed_point<std::int32_t, 8>;

	CONSTEVAL_CHECK( coarse( binary( -1.5 ) ) == coarse( -1.5 ) );
	CONSTEVAL_CHECK( coarse( binary( mclo::from_underlying, -1 ) ).underlying() == 0 );
}

TEST_CASE(
	"narrow int8_t fixed_point, stream parse multi-digit fractional value, rounds accurately without premature "
	"truncation",
	"[math][fixed_point]"
)
{
	using q1_6 = mclo::fixed_point<std::int8_t, 6>;
	// 0.008 > 0.5 / 64 (0.0078125), so it must round to 1/64 rather than truncating after 2 digits to 0.00
	std::istringstream is( "0.008" );
	q1_6 value;

	is >> value;

	CHECK_FALSE( is.fail() );
	CHECK( value.underlying() == 1 );
}

TEST_CASE( "fixed_b16, stream parse boundary values, accepts -128 and rejects +128", "[math][fixed_point]" )
{
	std::istringstream min_stream( "-128" );
	mclo::fixed_b16 min_val;
	min_stream >> min_val;
	CHECK_FALSE( min_stream.fail() );
	CHECK( min_val.underlying() == std::numeric_limits<std::int16_t>::min() );

	std::istringstream overflow_stream( "128" );
	mclo::fixed_b16 overflow_val( 5 );
	overflow_stream >> overflow_val;
	CHECK( overflow_stream.fail() );
	CHECK( overflow_val == mclo::fixed_b16( 5 ) );
}

TEST_CASE( "small negative fixed_point, format rounding to zero, omits negative sign", "[math][fixed_point]" )
{
	CHECK( std::format( "{:.0}", mclo::fixed_d32( -0.1 ) ) == "0" );
	CHECK( std::format( "{:.1}", mclo::fixed_d32( -0.01 ) ) == "0.0" );
	CHECK( std::format( "{:.1}", mclo::fixed_d32( -0.06 ) ) == "-0.1" );
}
