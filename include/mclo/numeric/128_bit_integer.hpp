#pragma once

#include "mclo/debug/assert.hpp"
#include "mclo/platform/arch_detection.hpp"
#include "mclo/platform/builtins.hpp"
#include "mclo/platform/compiler_detection.hpp"
#include "mclo/platform/warnings.hpp"

#include <bit>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <type_traits>

#if defined( MCLO_COMPILER_MSVC )
#include <intrin.h>
#endif

#if defined( MCLO_COMPILER_GCC_COMPATIBLE ) && defined( __SIZEOF_INT128__ )
#define MCLO_DETAIL_HAS_NATIVE_INT128 1
#else
#define MCLO_DETAIL_HAS_NATIVE_INT128 0
#endif

// Clang targeting Windows (MSVC ABI) defines __SIZEOF_INT128__ and _MSC_VER, but links against the MSVC CRT, which
// lacks compiler-rt's 128-bit division/modulo (__udivti3/__divti3) and float conversion (__floatuntidf/__fixunsdfti)
// runtime helpers. Keep native __int128 for add/sub/mul/shifts/bitwise and route divmod/float casts through
// detail::soft_u128 when targeting the MSVC ABI.
#if MCLO_DETAIL_HAS_NATIVE_INT128 && !defined( _MSC_VER )
#define MCLO_DETAIL_HAS_FULL_NATIVE_INT128 1
#else
#define MCLO_DETAIL_HAS_FULL_NATIVE_INT128 0
#endif

namespace mclo
{
	class uint128_t;
	class int128_t;

	namespace detail
	{
		template <std::integral Shift>
		[[nodiscard]] constexpr unsigned int checked_shift_count( const Shift shift ) noexcept
		{
			if constexpr ( std::is_signed_v<Shift> )
			{
				MCLO_ASSUME( shift >= 0, "128-bit shift count must be non-negative" );
			}
			MCLO_ASSUME( shift < 128, "128-bit shift count must be less than 128" );
			return static_cast<unsigned int>( shift );
		}

		[[nodiscard]] constexpr unsigned int checked_shift_count(
			const std::integral auto high, const std::uint64_t low
		) noexcept
		{
			MCLO_ASSUME( high == 0 && low < 128, "128-bit shift count must be in [0, 127]" );
			return static_cast<unsigned int>( low );
		}

		// Non-constexpr trap called only on invalid consteval 128-bit literals to trigger a compile error.
		inline void invalid_int128_literal() noexcept
		{
		}

		struct soft_u128_divmod;

		struct alignas( 16 ) soft_u128
		{
#if defined( MCLO_COMPILER_GCC_COMPATIBLE ) && defined( __BYTE_ORDER__ ) && defined( __ORDER_BIG_ENDIAN__ )            \
	&& __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
			std::uint64_t high;
			std::uint64_t low;
#else
			std::uint64_t low;
			std::uint64_t high;
#endif

			struct div64_result
			{
				std::uint64_t quotient;
				std::uint64_t remainder;
			};

			[[nodiscard]] static constexpr soft_u128 make(
				const std::uint64_t lo, const std::uint64_t hi = 0u
			) noexcept
			{
#if defined( MCLO_COMPILER_GCC_COMPATIBLE ) && defined( __BYTE_ORDER__ ) && defined( __ORDER_BIG_ENDIAN__ )            \
	&& __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
				return soft_u128{ hi, lo };
#else
				return soft_u128{ lo, hi };
#endif
			}

			[[nodiscard]] static constexpr bool eq( const soft_u128 a, const soft_u128 b ) noexcept
			{
				return a.low == b.low && a.high == b.high;
			}

			[[nodiscard]] static constexpr bool lt_unsigned( const soft_u128 a, const soft_u128 b ) noexcept
			{
				return a.high < b.high || ( a.high == b.high && a.low < b.low );
			}

			[[nodiscard]] static constexpr std::strong_ordering cmp_unsigned(
				const soft_u128 a, const soft_u128 b
			) noexcept
			{
				if ( const auto hi_cmp = a.high <=> b.high; hi_cmp != 0 )
				{
					return hi_cmp;
				}
				return a.low <=> b.low;
			}

			[[nodiscard]] static constexpr std::strong_ordering cmp_signed(
				const soft_u128 a, const soft_u128 b
			) noexcept
			{
				const auto a_hi = static_cast<std::int64_t>( a.high );
				const auto b_hi = static_cast<std::int64_t>( b.high );
				if ( const auto hi_cmp = a_hi <=> b_hi; hi_cmp != 0 )
				{
					return hi_cmp;
				}
				return a.low <=> b.low;
			}

			[[nodiscard]] static constexpr soft_u128 add( const soft_u128 a, const soft_u128 b ) noexcept
			{
#if defined( MCLO_COMPILER_MSVC ) && defined( MCLO_ARCH_X86 ) && defined( MCLO_ARCH_64BIT )
				if ( !std::is_constant_evaluated() )
				{
					unsigned __int64 lo;
					unsigned __int64 hi;
					const unsigned char carry = _addcarry_u64( 0, a.low, b.low, &lo );
					_addcarry_u64( carry, a.high, b.high, &hi );
					return make( lo, hi );
				}
#endif
				const std::uint64_t lo = a.low + b.low;
				const std::uint64_t carry = ( lo < a.low ) ? 1ULL : 0ULL;
				return make( lo, a.high + b.high + carry );
			}

			[[nodiscard]] static constexpr soft_u128 sub( const soft_u128 a, const soft_u128 b ) noexcept
			{
#if defined( MCLO_COMPILER_MSVC ) && defined( MCLO_ARCH_X86 ) && defined( MCLO_ARCH_64BIT )
				if ( !std::is_constant_evaluated() )
				{
					unsigned __int64 lo;
					unsigned __int64 hi;
					const unsigned char borrow = _subborrow_u64( 0, a.low, b.low, &lo );
					_subborrow_u64( borrow, a.high, b.high, &hi );
					return make( lo, hi );
				}
#endif
				const std::uint64_t lo = a.low - b.low;
				const std::uint64_t borrow = ( a.low < b.low ) ? 1ULL : 0ULL;
				return make( lo, a.high - b.high - borrow );
			}

			[[nodiscard]] static constexpr soft_u128 neg( const soft_u128 a ) noexcept
			{
				const std::uint64_t lo = std::uint64_t{ 0 } - a.low;
				const std::uint64_t hi = ~a.high + ( lo == 0ULL ? 1ULL : 0ULL );
				return make( lo, hi );
			}

			[[nodiscard]] static constexpr soft_u128 mul64( const std::uint64_t a, const std::uint64_t b ) noexcept
			{
#if MCLO_DETAIL_HAS_NATIVE_INT128
				__extension__ const auto product = static_cast<unsigned __int128>( a ) * b;
				return make( static_cast<std::uint64_t>( product ), static_cast<std::uint64_t>( product >> 64 ) );
#else
#if defined( MCLO_COMPILER_MSVC ) && defined( MCLO_ARCH_X86 ) && defined( MCLO_ARCH_64BIT )
				if ( !std::is_constant_evaluated() )
				{
					unsigned __int64 hi;
					const unsigned __int64 lo = _umul128( a, b, &hi );
					return make( lo, hi );
				}
#elif defined( MCLO_COMPILER_MSVC ) && defined( MCLO_ARCH_ARM ) && defined( MCLO_ARCH_64BIT )
				if ( !std::is_constant_evaluated() )
				{
					return make( a * b, __umulh( a, b ) );
				}
#endif
				constexpr std::uint64_t lo_mask = 0xFFFFFFFFULL;
				const std::uint64_t a0 = a & lo_mask;
				const std::uint64_t a1 = a >> 32;
				const std::uint64_t b0 = b & lo_mask;
				const std::uint64_t b1 = b >> 32;

				const std::uint64_t p00 = a0 * b0;
				const std::uint64_t p01 = a0 * b1;
				const std::uint64_t p10 = a1 * b0;
				const std::uint64_t p11 = a1 * b1;

				const std::uint64_t mid = ( p00 >> 32 ) + ( p01 & lo_mask ) + ( p10 & lo_mask );
				const std::uint64_t lo = ( p00 & lo_mask ) | ( mid << 32 );
				const std::uint64_t hi = p11 + ( p01 >> 32 ) + ( p10 >> 32 ) + ( mid >> 32 );
				return make( lo, hi );
#endif
			}

			[[nodiscard]] static constexpr soft_u128 mul( const soft_u128 a, const soft_u128 b ) noexcept
			{
				soft_u128 prod = mul64( a.low, b.low );
				prod.high += a.low * b.high + a.high * b.low;
				return prod;
			}

			[[nodiscard]] static constexpr bool mul_signed_fits( const soft_u128 lhs, const soft_u128 rhs ) noexcept
			{
				const bool neg_lhs = static_cast<std::int64_t>( lhs.high ) < 0;
				const bool neg_rhs = static_cast<std::int64_t>( rhs.high ) < 0;
				const soft_u128 a = neg_lhs ? neg( lhs ) : lhs;
				const soft_u128 b = neg_rhs ? neg( rhs ) : rhs;
				if ( a.high != 0ULL && b.high != 0ULL )
				{
					return false;
				}
				const soft_u128 p0 = mul64( a.low, b.low );
				const soft_u128 cross = a.high != 0ULL ? mul64( a.high, b.low ) : mul64( a.low, b.high );
				const std::uint64_t hi = p0.high + cross.low;
				if ( cross.high != 0ULL || hi < p0.high )
				{
					return false;
				}
				const bool negative = neg_lhs != neg_rhs;
				const soft_u128 limit = negative ? make( 0ULL, std::uint64_t{ 1 } << 63 )
												 : make( ~std::uint64_t{ 0 }, ( std::uint64_t{ 1 } << 63 ) - 1ULL );
				return !lt_unsigned( limit, make( p0.low, hi ) );
			}

			[[nodiscard]] static constexpr soft_u128 bit_not( const soft_u128 a ) noexcept
			{
				return make( ~a.low, ~a.high );
			}

			[[nodiscard]] static constexpr soft_u128 bit_and( const soft_u128 a, const soft_u128 b ) noexcept
			{
				return make( a.low & b.low, a.high & b.high );
			}

			[[nodiscard]] static constexpr soft_u128 bit_or( const soft_u128 a, const soft_u128 b ) noexcept
			{
				return make( a.low | b.low, a.high | b.high );
			}

			[[nodiscard]] static constexpr soft_u128 bit_xor( const soft_u128 a, const soft_u128 b ) noexcept
			{
				return make( a.low ^ b.low, a.high ^ b.high );
			}

			[[nodiscard]] static constexpr soft_u128 shl( const soft_u128 a, const unsigned int shift ) noexcept
			{
				MCLO_ASSUME( shift < 128u, "128-bit shift count must be less than 128" );
				if ( shift == 0u )
				{
					return a;
				}
				if ( shift < 64u )
				{
					return make( a.low << shift, ( a.high << shift ) | ( a.low >> ( 64u - shift ) ) );
				}
				return make( 0ULL, a.low << ( shift - 64u ) );
			}

			[[nodiscard]] static constexpr soft_u128 shr( const soft_u128 a, const unsigned int shift ) noexcept
			{
				MCLO_ASSUME( shift < 128u, "128-bit shift count must be less than 128" );
				if ( shift == 0u )
				{
					return a;
				}
				if ( shift < 64u )
				{
					return make( ( a.low >> shift ) | ( a.high << ( 64u - shift ) ), a.high >> shift );
				}
				return make( a.high >> ( shift - 64u ), 0ULL );
			}

			[[nodiscard]] static constexpr soft_u128 sar( const soft_u128 a, const unsigned int shift ) noexcept
			{
				MCLO_ASSUME( shift < 128u, "128-bit shift count must be less than 128" );
				if ( shift == 0u )
				{
					return a;
				}
				const auto signed_hi = static_cast<std::int64_t>( a.high );
				if ( shift < 64u )
				{
					return make(
						( a.low >> shift ) | ( a.high << ( 64u - shift ) ),
						static_cast<std::uint64_t>( signed_hi >> shift )
					);
				}
				return make(
					static_cast<std::uint64_t>( signed_hi >> ( shift - 64u ) ),
					static_cast<std::uint64_t>( signed_hi >> 63 )
				);
			}

			[[nodiscard]] static constexpr int countl_zero( const soft_u128 a ) noexcept
			{
				return a.high != 0ULL ? std::countl_zero( a.high ) : 64 + std::countl_zero( a.low );
			}

			[[nodiscard]] static constexpr int bit_width( const soft_u128 a ) noexcept
			{
				return 128 - countl_zero( a );
			}

			// Divides the 128-bit unsigned value (hi * 2^64 + lo) by d, requiring hi < d.
			[[nodiscard]] static constexpr div64_result divmod_2by1(
				const std::uint64_t hi, const std::uint64_t lo, const std::uint64_t d
			) noexcept
			{
				MCLO_ASSUME( hi < d, "divmod_2by1 requires hi < d" );

#if defined( MCLO_COMPILER_MSVC ) && defined( MCLO_ARCH_X86 ) && defined( MCLO_ARCH_64BIT )
				if ( !std::is_constant_evaluated() )
				{
					// Use the combined intrinsic even for 64/64: MSVC emits separate divides for / and %.
					unsigned __int64 rem;
					const unsigned __int64 q = _udiv128( hi, lo, d, &rem );
					return { q, rem };
				}
#endif
				if ( hi == 0 )
				{
					return { lo / d, lo % d };
				}
#if defined( MCLO_COMPILER_GCC_COMPATIBLE ) && defined( MCLO_ARCH_X86 ) && defined( MCLO_ARCH_64BIT )
				if ( !std::is_constant_evaluated() )
				{
					// Clang on Windows has neither _udiv128 nor a runtime helper for __int128 division.
					std::uint64_t q = lo;
					std::uint64_t rem = hi;
					__asm__( "div{q} %2" : "+a"( q ), "+d"( rem ) : "r"( d ) : "cc" );
					return { q, rem };
				}
#endif

				// Knuth Algorithm D specialized to 2 base-2^32 quotient digits.
				constexpr std::uint64_t base = std::uint64_t{ 1 } << 32;
				constexpr std::uint64_t lo_mask = 0xFFFFFFFFULL;

				const int s = std::countl_zero( d );
				const std::uint64_t vn = d << s;
				const std::uint64_t vn1 = vn >> 32;
				const std::uint64_t vn0 = vn & lo_mask;

				const std::uint64_t un64 = ( s == 0 ) ? hi : ( ( hi << s ) | ( lo >> ( 64 - s ) ) );
				const std::uint64_t un10 = lo << s;
				const std::uint64_t un1 = un10 >> 32;
				const std::uint64_t un0 = un10 & lo_mask;

				std::uint64_t q1 = un64 / vn1;
				std::uint64_t rhat = un64 - q1 * vn1;
				while ( q1 >= base || q1 * vn0 > base * rhat + un1 )
				{
					--q1;
					rhat += vn1;
					if ( rhat >= base )
					{
						break;
					}
				}

				const std::uint64_t un21 = un64 * base + un1 - q1 * vn;

				std::uint64_t q0 = un21 / vn1;
				rhat = un21 - q0 * vn1;
				while ( q0 >= base || q0 * vn0 > base * rhat + un0 )
				{
					--q0;
					rhat += vn1;
					if ( rhat >= base )
					{
						break;
					}
				}

				const std::uint64_t rem = ( un21 * base + un0 - q0 * vn ) >> s;
				return { ( q1 << 32 ) | q0, rem };
			}

			[[nodiscard]] static constexpr soft_u128_divmod divmod_unsigned(
				const soft_u128 dividend, const soft_u128 divisor
			) noexcept;

			[[nodiscard]] static constexpr soft_u128_divmod divmod_signed(
				const soft_u128 dividend, const soft_u128 divisor
			) noexcept;

			template <std::floating_point Float>
			[[nodiscard]] static constexpr Float to_floating_point( const soft_u128 a ) noexcept
			{
				using limits = std::numeric_limits<Float>;
				const int width = bit_width( a );
				if ( width > limits::max_exponent )
				{
					return limits::infinity();
				}
				if ( width <= limits::digits && a.high == 0 )
				{
					return static_cast<Float>( a.low );
				}

				// Align discarded bits to bit 127 so the halfway test works across either word.
				unsigned int shift = 0;
				soft_u128 sig = a;
				if ( width > limits::digits )
				{
					shift = static_cast<unsigned int>( width - limits::digits );
					sig = shr( a, shift );
					const soft_u128 dropped = shl( a, 128u - shift );
					constexpr std::uint64_t half = std::uint64_t{ 1 } << 63;
					if ( dropped.high > half || ( dropped.high == half && ( dropped.low || ( sig.low & 1u ) ) ) )
					{
						sig = add( sig, make( 1 ) );
					}
				}

				// Both the significand conversion and power-of-two scaling are now exact.
				const Float scale = static_cast<Float>( std::bit_cast<double>( std::uint64_t{ 1023u + shift } << 52 ) );
				if constexpr ( limits::digits < 64 )
				{
					if ( width == limits::max_exponent && sig.low == ( std::uint64_t{ 1 } << limits::digits ) )
					{
						return limits::infinity();
					}
					return static_cast<Float>( static_cast<Float>( sig.low ) * scale );
				}
				else
				{
					return ( static_cast<Float>( sig.high ) * static_cast<Float>( 0x1p64L )
							 + static_cast<Float>( sig.low ) )
						* scale;
				}
			}

			template <std::floating_point Float>
			[[nodiscard]] static constexpr soft_u128 from_floating_point( const Float value ) noexcept
			{
				if constexpr ( std::numeric_limits<Float>::digits > std::numeric_limits<double>::digits )
				{
					const Float magnitude = value < 0 ? -value : value;
					constexpr Float base = static_cast<Float>( 0x1p64L );
					const auto hi = static_cast<std::uint64_t>( magnitude / base );
					const auto lo = static_cast<std::uint64_t>( magnitude - static_cast<Float>( hi ) * base );
					const soft_u128 result = make( lo, hi );
					return value < 0 ? neg( result ) : result;
				}
				const std::uint64_t bits = std::bit_cast<std::uint64_t>( static_cast<double>( value ) );
				const bool negative = ( bits >> 63 ) != 0ULL;
				const int exp = static_cast<int>( ( bits >> 52 ) & 0x7FFULL ) - 1023;
				const std::uint64_t mant = ( bits & 0x000FFFFFFFFFFFFFULL ) | 0x0010000000000000ULL;

				if ( exp < 0 )
				{
					return make( 0ULL, 0ULL );
				}
				const soft_u128 mag = ( exp <= 52 ) ? make( mant >> ( 52 - exp ), 0ULL )
													: shl( make( mant, 0ULL ), static_cast<unsigned int>( exp - 52 ) );
				return negative ? neg( mag ) : mag;
			}
		};

		static_assert( sizeof( soft_u128 ) == 16 );
		static_assert( alignof( soft_u128 ) == 16 );
		static_assert( std::is_trivially_copyable_v<soft_u128> );

		struct soft_u128_divmod
		{
			soft_u128 quotient;
			soft_u128 remainder;
		};

		constexpr soft_u128_divmod soft_u128::divmod_unsigned(
			const soft_u128 dividend, const soft_u128 divisor
		) noexcept
		{
			MCLO_ASSUME( divisor.high != 0ULL || divisor.low != 0ULL, "Division by zero" );

			if ( dividend.high <= divisor.high )
			{
				if ( dividend.high < divisor.high || dividend.low < divisor.low )
				{
					return { make( 0ULL ), dividend };
				}
				// Equal nonzero high words leave a remainder smaller than any two-word divisor.
				if ( divisor.high != 0ULL || dividend.low == divisor.low )
				{
					return { make( 1ULL ), make( dividend.low - divisor.low ) };
				}
			}
			if ( divisor.high == 0ULL )
			{
				const std::uint64_t d = divisor.low;
				if ( d == 1ULL )
				{
					return { dividend, make( 0ULL, 0ULL ) };
				}
				if ( dividend.high < d )
				{
					const auto [ q, rem ] = divmod_2by1( dividend.high, dividend.low, d );
					return { make( q ), make( rem ) };
				}
				const auto [ q_hi, r_hi ] = divmod_2by1( 0, dividend.high, d );
				const auto [ q_lo, rem ] = divmod_2by1( r_hi, dividend.low, d );
				return { make( q_lo, q_hi ), make( rem, 0ULL ) };
			}

			// General 128/128 division with divisor >= 2^64 (so quotient fits in uint64_t).
			// Normalize divisor so its MSB is bit 127, divide (dividend >> 1) by v1.high, then unscale.
			const auto n = static_cast<unsigned int>( std::countl_zero( divisor.high ) );
			const soft_u128 v1 = shl( divisor, n );
			const soft_u128 u1 = shr( dividend, 1u );
			const auto [ q1, unused_rem ] = divmod_2by1( u1.high, u1.low, v1.high );
			( void )unused_rem;

			std::uint64_t q = q1 >> ( 63u - n );
			// dividend > divisor and true_q <= q <= true_q + 1. Decrement before multiplying to avoid overflow.
			MCLO_ASSUME( q != 0, "Trial quotient must be positive" );
			--q;

			soft_u128 rem = sub( dividend, mul( make( q, 0ULL ), divisor ) );
			if ( !lt_unsigned( rem, divisor ) )
			{
				++q;
				rem = sub( rem, divisor );
			}
			return { make( q, 0ULL ), rem };
		}

		constexpr soft_u128_divmod soft_u128::divmod_signed(
			const soft_u128 dividend, const soft_u128 divisor
		) noexcept
		{
			const bool neg_dividend = static_cast<std::int64_t>( dividend.high ) < 0;
			const bool neg_divisor = static_cast<std::int64_t>( divisor.high ) < 0;

			const soft_u128 abs_dividend = neg_dividend ? neg( dividend ) : dividend;
			const soft_u128 abs_divisor = neg_divisor ? neg( divisor ) : divisor;

			auto [ q, r ] = divmod_unsigned( abs_dividend, abs_divisor );
			if ( neg_dividend != neg_divisor )
			{
				q = neg( q );
			}
			if ( neg_dividend )
			{
				r = neg( r );
			}
			return { q, r };
		}

		[[nodiscard]] constexpr int char_to_digit( const int ch ) noexcept
		{
			if ( ch >= '0' && ch <= '9' )
			{
				return ch - '0';
			}
			if ( ch >= 'a' && ch <= 'z' )
			{
				return ch - 'a' + 10;
			}
			if ( ch >= 'A' && ch <= 'Z' )
			{
				return ch - 'A' + 10;
			}
			return -1;
		}

		template <bool IsSigned, char... Chars>
		[[nodiscard]] consteval soft_u128 parse_int128_literal() noexcept
		{
			constexpr char raw[] = { Chars... };
			constexpr std::size_t len = sizeof...( Chars );

			std::size_t i = 0;
			std::uint64_t base = 10u;

			if ( len >= 2 && raw[ 0 ] == '0' )
			{
				if ( raw[ 1 ] == 'x' || raw[ 1 ] == 'X' )
				{
					base = 16u;
					i = 2;
				}
				else if ( raw[ 1 ] == 'b' || raw[ 1 ] == 'B' )
				{
					base = 2u;
					i = 2;
				}
				else
				{
					base = 8u;
					i = 1;
				}
			}

			constexpr soft_u128 max_val = IsSigned
				? soft_u128::make( ~std::uint64_t{ 0 }, ( std::uint64_t{ 1 } << 63 ) - 1ULL )
				: soft_u128::make( ~std::uint64_t{ 0 }, ~std::uint64_t{ 0 } );

			const soft_u128 base_u128 = soft_u128::make( base, 0ULL );
			const auto [ max_before_mul, max_rem ] = soft_u128::divmod_unsigned( max_val, base_u128 );
			const std::uint64_t max_last_digit = max_rem.low;

			soft_u128 acc = soft_u128::make( 0ULL, 0ULL );
			bool any_digit = false;

			for ( ; i < len; ++i )
			{
				if ( raw[ i ] == '\'' )
				{
					continue;
				}
				const int digit = char_to_digit( static_cast<unsigned char>( raw[ i ] ) );
				if ( digit < 0 || static_cast<std::uint64_t>( digit ) >= base )
				{
					invalid_int128_literal();
				}
				any_digit = true;
				if ( soft_u128::lt_unsigned( max_before_mul, acc )
					 || ( soft_u128::eq( acc, max_before_mul )
						  && static_cast<std::uint64_t>( digit ) > max_last_digit ) )
				{
					invalid_int128_literal();
				}
				acc = soft_u128::add(
					soft_u128::mul( acc, base_u128 ), soft_u128::make( static_cast<std::uint64_t>( digit ), 0ULL )
				);
			}

			if ( !any_digit && !( len == 1 && raw[ 0 ] == '0' ) )
			{
				invalid_int128_literal();
			}

			return acc;
		}
	}

	/// @brief Unsigned 128-bit integer class with modular arithmetic.
	/// @details Uses compiler-native @c unsigned @c __int128 in the backend when available and a portable
	/// @c constexpr-capable two-word representation with hardware intrinsics otherwise.
	class uint128_t
	{
	public:
		/// @brief Trivially default-constructs a @c uint128_t (value-initialization yields @c 0).
		constexpr uint128_t() noexcept = default;

		/// @brief Constructs a @c uint128_t from its high and low 64-bit words.
		/// @param high The upper 64 bits.
		/// @param low The lower 64 bits.
		[[nodiscard]] static constexpr uint128_t from_parts(
			const std::uint64_t high, const std::uint64_t low
		) noexcept
		{
			return uint128_t( detail::soft_u128::make( low, high ) );
		}

		/// @brief Implicitly converts any integral value up to 64 bits to @c uint128_t (with sign extension for
		/// negative signed inputs).
		/// @tparam Int Any integral type with width at most 64 bits.
		template <std::integral Int>
			requires( sizeof( Int ) <= sizeof( std::uint64_t ) )
		constexpr uint128_t( const Int value ) noexcept
		{
			if constexpr ( std::same_as<Int, bool> )
			{
				set_parts( 0ULL, value ? 1ULL : 0ULL );
			}
			else if constexpr ( std::is_signed_v<Int> )
			{
				const auto extended = static_cast<std::int64_t>( value );
				set_parts(
					extended < 0 ? ~std::uint64_t{ 0 } : std::uint64_t{ 0 }, static_cast<std::uint64_t>( extended )
				);
			}
			else
			{
				set_parts( 0ULL, static_cast<std::uint64_t>( value ) );
			}
		}

#if MCLO_DETAIL_HAS_NATIVE_INT128
		/// @brief Explicitly converts a native @c unsigned @c __int128 to @c uint128_t.
		__extension__ constexpr explicit uint128_t( const unsigned __int128 value ) noexcept
			: m_value( value )
		{
		}

		/// @brief Explicitly converts a native @c __int128 to @c uint128_t preserving its two's-complement bit pattern.
		__extension__ constexpr explicit uint128_t( const __int128 value ) noexcept
			: m_value( static_cast<unsigned __int128>( value ) )
		{
		}
#endif

		/// @brief Explicitly converts a signed @c int128_t to @c uint128_t preserving its two's-complement bit pattern.
		constexpr explicit uint128_t( const int128_t value ) noexcept;

		/// @brief Explicitly converts a floating-point value to @c uint128_t, truncating toward zero.
		/// @pre The truncated value must be representable: `-1 < value < 2^128`.
		/// @note Negative fractions greater than @c -1 truncate to zero. @c -1.0 itself is out of range.
		template <std::floating_point Float>
		constexpr explicit uint128_t( const Float value ) noexcept
		{
			MCLO_ASSUME( value > -1 && value < 0x1p128L, "Floating-point value out of range for uint128_t" );
#if MCLO_DETAIL_HAS_FULL_NATIVE_INT128
			m_value = static_cast<native_type>( value );
#else
			const auto raw = detail::soft_u128::from_floating_point( value );
			set_parts( raw.high, raw.low );
#endif
		}

		/// @brief Returns the lower 64 bits of this value.
		[[nodiscard]] constexpr std::uint64_t low() const noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return static_cast<std::uint64_t>( m_value );
#else
			return m_value.low;
#endif
		}

		/// @brief Returns the upper 64 bits of this value.
		[[nodiscard]] constexpr std::uint64_t high() const noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return static_cast<std::uint64_t>( m_value >> 64 );
#else
			return m_value.high;
#endif
		}

		/// @brief Returns @c true if this value is non-zero.
		[[nodiscard]] constexpr explicit operator bool() const noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return m_value != 0;
#else
			return m_value.low != 0ULL || m_value.high != 0ULL;
#endif
		}

		/// @brief Explicitly truncates this value to an integral type up to 64 bits.
		template <std::integral Int>
			requires( !std::same_as<Int, bool> && sizeof( Int ) <= sizeof( std::uint64_t ) )
		[[nodiscard]] constexpr explicit operator Int() const noexcept
		{
			return static_cast<Int>( low() );
		}

#if MCLO_DETAIL_HAS_NATIVE_INT128
		/// @brief Explicitly converts this value to native @c unsigned @c __int128.
		__extension__ [[nodiscard]] constexpr explicit operator unsigned __int128() const noexcept
		{
			return m_value;
		}

		/// @brief Explicitly converts this value to native @c __int128 preserving its two's-complement bit pattern.
		__extension__ [[nodiscard]] constexpr explicit operator __int128() const noexcept
		{
			return static_cast<__int128>( m_value );
		}
#endif

		/// @brief Explicitly converts this value to a floating-point type using exact IEEE 754 round-to-nearest-even.
		template <std::floating_point Float>
		[[nodiscard]] constexpr explicit operator Float() const noexcept
		{
			return detail::soft_u128::to_floating_point<Float>( to_soft() );
		}

		/// @brief Unary plus, returning the value unchanged.
		[[nodiscard]] constexpr uint128_t operator+() const noexcept
		{
			return *this;
		}

		/// @brief Unary negation modulo @c 2^128.
		[[nodiscard]] constexpr uint128_t operator-() const noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return uint128_t( native_tag{}, static_cast<native_type>( 0 ) - m_value );
#else
			return uint128_t( detail::soft_u128::neg( m_value ) );
#endif
		}

		/// @brief Bitwise complement.
		[[nodiscard]] constexpr uint128_t operator~() const noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return uint128_t( native_tag{}, ~m_value );
#else
			return uint128_t( detail::soft_u128::bit_not( m_value ) );
#endif
		}

		/// @brief Prefix increment.
		constexpr uint128_t& operator++() noexcept
		{
			*this += uint128_t( 1u );
			return *this;
		}

		/// @brief Postfix increment.
		constexpr uint128_t operator++( int ) noexcept
		{
			const uint128_t prev = *this;
			++( *this );
			return prev;
		}

		/// @brief Prefix decrement.
		constexpr uint128_t& operator--() noexcept
		{
			*this -= uint128_t( 1u );
			return *this;
		}

		/// @brief Postfix decrement.
		constexpr uint128_t operator--( int ) noexcept
		{
			const uint128_t prev = *this;
			--( *this );
			return prev;
		}

		/// @brief Adds @p rhs modulo @c 2^128.
		constexpr uint128_t& operator+=( const uint128_t rhs ) noexcept
		{
			*this = *this + rhs;
			return *this;
		}

		/// @brief Subtracts @p rhs modulo @c 2^128.
		constexpr uint128_t& operator-=( const uint128_t rhs ) noexcept
		{
			*this = *this - rhs;
			return *this;
		}

		/// @brief Multiplies by @p rhs modulo @c 2^128.
		constexpr uint128_t& operator*=( const uint128_t rhs ) noexcept
		{
			*this = *this * rhs;
			return *this;
		}

		/// @brief Divides by @p rhs.
		/// @pre @p rhs must not be zero.
		constexpr uint128_t& operator/=( const uint128_t rhs ) noexcept
		{
			*this = *this / rhs;
			return *this;
		}

		/// @brief Computes remainder after division by @p rhs.
		/// @pre @p rhs must not be zero.
		constexpr uint128_t& operator%=( const uint128_t rhs ) noexcept
		{
			*this = *this % rhs;
			return *this;
		}

		/// @brief Bitwise AND assignment.
		constexpr uint128_t& operator&=( const uint128_t rhs ) noexcept
		{
			*this = *this & rhs;
			return *this;
		}

		/// @brief Bitwise OR assignment.
		constexpr uint128_t& operator|=( const uint128_t rhs ) noexcept
		{
			*this = *this | rhs;
			return *this;
		}

		/// @brief Bitwise XOR assignment.
		constexpr uint128_t& operator^=( const uint128_t rhs ) noexcept
		{
			*this = *this ^ rhs;
			return *this;
		}

		/// @brief Left-shifts by @p shift bits.
		/// @pre @p shift must be in @c [0, 127].
		template <std::integral Shift>
		constexpr uint128_t& operator<<=( const Shift shift ) noexcept
		{
			*this = *this << shift;
			return *this;
		}

		/// @brief Left-shifts by @p shift bits.
		/// @pre @p shift must be in @c [0, 127].
		constexpr uint128_t& operator<<=( const uint128_t shift ) noexcept
		{
			*this = *this << shift;
			return *this;
		}

		/// @brief Logical right-shifts by @p shift bits.
		/// @pre @p shift must be in @c [0, 127].
		template <std::integral Shift>
		constexpr uint128_t& operator>>=( const Shift shift ) noexcept
		{
			*this = *this >> shift;
			return *this;
		}

		/// @brief Logical right-shifts by @p shift bits.
		/// @pre @p shift must be in @c [0, 127].
		constexpr uint128_t& operator>>=( const uint128_t shift ) noexcept
		{
			*this = *this >> shift;
			return *this;
		}

		/// @brief Compares two @c uint128_t values for equality.
		[[nodiscard]] friend constexpr bool operator==( const uint128_t lhs, const uint128_t rhs ) noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return lhs.m_value == rhs.m_value;
#else
			return detail::soft_u128::eq( lhs.m_value, rhs.m_value );
#endif
		}

		/// @brief Three-way unsigned comparison.
		[[nodiscard]] friend constexpr std::strong_ordering operator<=>(
			const uint128_t lhs, const uint128_t rhs
		) noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return lhs.m_value <=> rhs.m_value;
#else
			return detail::soft_u128::cmp_unsigned( lhs.m_value, rhs.m_value );
#endif
		}

		/// @brief Adds two @c uint128_t values modulo @c 2^128.
		[[nodiscard]] friend constexpr uint128_t operator+( const uint128_t lhs, const uint128_t rhs ) noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return uint128_t( native_tag{}, lhs.m_value + rhs.m_value );
#else
			return uint128_t( detail::soft_u128::add( lhs.m_value, rhs.m_value ) );
#endif
		}

		/// @brief Subtracts @p rhs from @p lhs modulo @c 2^128.
		[[nodiscard]] friend constexpr uint128_t operator-( const uint128_t lhs, const uint128_t rhs ) noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return uint128_t( native_tag{}, lhs.m_value - rhs.m_value );
#else
			return uint128_t( detail::soft_u128::sub( lhs.m_value, rhs.m_value ) );
#endif
		}

		/// @brief Multiplies two @c uint128_t values modulo @c 2^128.
		[[nodiscard]] friend constexpr uint128_t operator*( const uint128_t lhs, const uint128_t rhs ) noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return uint128_t( native_tag{}, lhs.m_value * rhs.m_value );
#else
			return uint128_t( detail::soft_u128::mul( lhs.m_value, rhs.m_value ) );
#endif
		}

		/// @brief Divides @p lhs by @p rhs.
		/// @pre @p rhs must not be zero.
		[[nodiscard]] friend constexpr uint128_t operator/( const uint128_t lhs, const uint128_t rhs ) noexcept
		{
			const bool nonzero = static_cast<bool>( rhs );
			MCLO_ASSUME( nonzero, "Division by zero" );
#if MCLO_DETAIL_HAS_FULL_NATIVE_INT128
			return uint128_t( native_tag{}, lhs.m_value / rhs.m_value );
#else
			return uint128_t( detail::soft_u128::divmod_unsigned( lhs.to_soft(), rhs.to_soft() ).quotient );
#endif
		}

		/// @brief Computes @p lhs modulo @p rhs.
		/// @pre @p rhs must not be zero.
		[[nodiscard]] friend constexpr uint128_t operator%( const uint128_t lhs, const uint128_t rhs ) noexcept
		{
			const bool nonzero = static_cast<bool>( rhs );
			MCLO_ASSUME( nonzero, "Division by zero" );
#if MCLO_DETAIL_HAS_FULL_NATIVE_INT128
			return uint128_t( native_tag{}, lhs.m_value % rhs.m_value );
#else
			return uint128_t( detail::soft_u128::divmod_unsigned( lhs.to_soft(), rhs.to_soft() ).remainder );
#endif
		}

		/// @brief Bitwise AND.
		[[nodiscard]] friend constexpr uint128_t operator&( const uint128_t lhs, const uint128_t rhs ) noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return uint128_t( native_tag{}, lhs.m_value & rhs.m_value );
#else
			return uint128_t( detail::soft_u128::bit_and( lhs.m_value, rhs.m_value ) );
#endif
		}

		/// @brief Bitwise OR.
		[[nodiscard]] friend constexpr uint128_t operator|( const uint128_t lhs, const uint128_t rhs ) noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return uint128_t( native_tag{}, lhs.m_value | rhs.m_value );
#else
			return uint128_t( detail::soft_u128::bit_or( lhs.m_value, rhs.m_value ) );
#endif
		}

		/// @brief Bitwise XOR.
		[[nodiscard]] friend constexpr uint128_t operator^( const uint128_t lhs, const uint128_t rhs ) noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return uint128_t( native_tag{}, lhs.m_value ^ rhs.m_value );
#else
			return uint128_t( detail::soft_u128::bit_xor( lhs.m_value, rhs.m_value ) );
#endif
		}

		/// @brief Left-shifts @p lhs by @p shift bits.
		/// @pre @p shift must be in @c [0, 127].
		template <std::integral Shift>
		[[nodiscard]] friend constexpr uint128_t operator<<( const uint128_t lhs, const Shift shift ) noexcept
		{
			const auto s = detail::checked_shift_count( shift );
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return uint128_t( native_tag{}, lhs.m_value << s );
#else
			return uint128_t( detail::soft_u128::shl( lhs.m_value, s ) );
#endif
		}

		/// @brief Left-shifts @p lhs by @p shift bits.
		/// @pre @p shift must be in @c [0, 127].
		[[nodiscard]] friend constexpr uint128_t operator<<( const uint128_t lhs, const uint128_t shift ) noexcept
		{
			return lhs << detail::checked_shift_count( shift.high(), shift.low() );
		}

		/// @brief Logical right-shifts @p lhs by @p shift bits.
		/// @pre @p shift must be in @c [0, 127].
		template <std::integral Shift>
		[[nodiscard]] friend constexpr uint128_t operator>>( const uint128_t lhs, const Shift shift ) noexcept
		{
			const auto s = detail::checked_shift_count( shift );
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return uint128_t( native_tag{}, lhs.m_value >> s );
#else
			return uint128_t( detail::soft_u128::shr( lhs.m_value, s ) );
#endif
		}

		/// @brief Logical right-shifts @p lhs by @p shift bits.
		/// @pre @p shift must be in @c [0, 127].
		[[nodiscard]] friend constexpr uint128_t operator>>( const uint128_t lhs, const uint128_t shift ) noexcept
		{
			return lhs >> detail::checked_shift_count( shift.high(), shift.low() );
		}

	private:
		friend class int128_t;

#if MCLO_DETAIL_HAS_NATIVE_INT128
		__extension__ using native_type = unsigned __int128;

		struct native_tag
		{
		};

		constexpr uint128_t( native_tag, const native_type value ) noexcept
			: m_value( value )
		{
		}
#endif

		constexpr explicit uint128_t( const detail::soft_u128 raw ) noexcept
		{
			set_parts( raw.high, raw.low );
		}

		constexpr void set_parts( const std::uint64_t hi, const std::uint64_t lo ) noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128
			m_value = ( static_cast<native_type>( hi ) << 64 ) | static_cast<native_type>( lo );
#else
			m_value = detail::soft_u128::make( lo, hi );
#endif
		}

		[[nodiscard]] constexpr detail::soft_u128 to_soft() const noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return detail::soft_u128::make( low(), high() );
#else
			return m_value;
#endif
		}

#if MCLO_DETAIL_HAS_NATIVE_INT128
		native_type m_value;
#else
		detail::soft_u128 m_value;
#endif
	};

	/// @brief Signed 128-bit two's-complement integer class.
	/// @details Uses compiler-native @c __int128 in the backend when available and a portable @c constexpr-capable
	/// two-word representation with hardware intrinsics otherwise.
	/// @warning As for built-in signed integers, overflow in arithmetic (including negation, increment, decrement
	/// and compound assignments) is undefined behaviour. Debug builds assert on overflow.
	class int128_t
	{
	public:
		/// @brief Trivially default-constructs an @c int128_t (value-initialization yields @c 0).
		constexpr int128_t() noexcept = default;

		/// @brief Constructs an @c int128_t from its signed upper 64 bits and unsigned lower 64 bits.
		/// @param high The upper 64 bits (including sign bit).
		/// @param low The lower 64 bits.
		[[nodiscard]] static constexpr int128_t from_parts( const std::int64_t high, const std::uint64_t low ) noexcept
		{
			return int128_t( detail::soft_u128::make( low, static_cast<std::uint64_t>( high ) ) );
		}

		/// @brief Implicitly converts any integral value up to 64 bits to @c int128_t.
		/// @tparam Int Any integral type with width at most 64 bits.
		template <std::integral Int>
			requires( sizeof( Int ) <= sizeof( std::uint64_t ) )
		constexpr int128_t( const Int value ) noexcept
		{
			if constexpr ( std::same_as<Int, bool> )
			{
				set_parts( 0ULL, value ? 1ULL : 0ULL );
			}
			else if constexpr ( std::is_signed_v<Int> )
			{
				const auto extended = static_cast<std::int64_t>( value );
				set_parts(
					extended < 0 ? ~std::uint64_t{ 0 } : std::uint64_t{ 0 }, static_cast<std::uint64_t>( extended )
				);
			}
			else
			{
				set_parts( 0ULL, static_cast<std::uint64_t>( value ) );
			}
		}

#if MCLO_DETAIL_HAS_NATIVE_INT128
		/// @brief Explicitly converts a native @c __int128 to @c int128_t.
		__extension__ constexpr explicit int128_t( const __int128 value ) noexcept
			: m_value( value )
		{
		}

		/// @brief Explicitly converts a native @c unsigned @c __int128 to @c int128_t preserving its two's-complement
		/// bit pattern.
		__extension__ constexpr explicit int128_t( const unsigned __int128 value ) noexcept
			: m_value( static_cast<__int128>( value ) )
		{
		}
#endif

		/// @brief Explicitly converts an unsigned @c uint128_t to @c int128_t preserving its two's-complement bits.
		constexpr explicit int128_t( const uint128_t value ) noexcept
		{
			set_parts( value.high(), value.low() );
		}

		/// @brief Explicitly converts a floating-point value to @c int128_t, truncating toward zero.
		/// @pre @p value must be finite and in the range @c [-2^127, 2^127).
		template <std::floating_point Float>
		constexpr explicit int128_t( const Float value ) noexcept
		{
			MCLO_ASSUME( value >= -0x1p127L && value < 0x1p127L, "Floating-point value out of range for int128_t" );
#if MCLO_DETAIL_HAS_FULL_NATIVE_INT128
			m_value = static_cast<native_type>( value );
#else
			const auto raw = detail::soft_u128::from_floating_point( value );
			set_parts( raw.high, raw.low );
#endif
		}

		/// @brief Returns the unsigned lower 64 bits of this value's two's-complement representation.
		[[nodiscard]] constexpr std::uint64_t low() const noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return static_cast<std::uint64_t>( static_cast<unsigned_native_type>( m_value ) );
#else
			return m_value.low;
#endif
		}

		/// @brief Returns the signed upper 64 bits of this value's two's-complement representation.
		[[nodiscard]] constexpr std::int64_t high() const noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return static_cast<std::int64_t>( static_cast<unsigned_native_type>( m_value ) >> 64 );
#else
			return static_cast<std::int64_t>( m_value.high );
#endif
		}

		/// @brief Returns @c true if this value is non-zero.
		[[nodiscard]] constexpr explicit operator bool() const noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return m_value != 0;
#else
			return m_value.low != 0ULL || m_value.high != 0ULL;
#endif
		}

		/// @brief Explicitly truncates this value to an integral type up to 64 bits.
		template <std::integral Int>
			requires( !std::same_as<Int, bool> && sizeof( Int ) <= sizeof( std::uint64_t ) )
		[[nodiscard]] constexpr explicit operator Int() const noexcept
		{
			return static_cast<Int>( low() );
		}

#if MCLO_DETAIL_HAS_NATIVE_INT128
		/// @brief Explicitly converts this value to native @c __int128.
		__extension__ [[nodiscard]] constexpr explicit operator __int128() const noexcept
		{
			return m_value;
		}

		/// @brief Explicitly converts this value to native @c unsigned @c __int128 preserving its two's-complement bit
		/// pattern.
		__extension__ [[nodiscard]] constexpr explicit operator unsigned __int128() const noexcept
		{
			return static_cast<unsigned __int128>( m_value );
		}
#endif

		/// @brief Explicitly converts this value to a floating-point type using exact IEEE 754 round-to-nearest-even.
		template <std::floating_point Float>
		[[nodiscard]] constexpr explicit operator Float() const noexcept
		{
			const bool negative = high() < 0;
			const auto mag = negative ? detail::soft_u128::neg( to_soft() ) : to_soft();
			const Float result = detail::soft_u128::to_floating_point<Float>( mag );
			return negative ? -result : result;
		}

		/// @brief Unary plus, returning the value unchanged.
		[[nodiscard]] constexpr int128_t operator+() const noexcept
		{
			return *this;
		}

		/// @brief Two's-complement unary negation.
		/// @pre The value must not be @c INT128_MIN.
		[[nodiscard]] constexpr int128_t operator-() const noexcept
		{
			const bool overflow = is_min();
			MCLO_ASSUME( !overflow, "Signed 128-bit negation overflow" );
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return int128_t( native_tag{}, -m_value );
#else
			return int128_t( detail::soft_u128::neg( m_value ) );
#endif
		}

		/// @brief Bitwise complement.
		[[nodiscard]] constexpr int128_t operator~() const noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return int128_t( native_tag{}, ~m_value );
#else
			return int128_t( detail::soft_u128::bit_not( m_value ) );
#endif
		}

		/// @brief Prefix increment.
		constexpr int128_t& operator++() noexcept
		{
			*this += int128_t( 1 );
			return *this;
		}

		/// @brief Postfix increment.
		constexpr int128_t operator++( int ) noexcept
		{
			const int128_t prev = *this;
			++( *this );
			return prev;
		}

		/// @brief Prefix decrement.
		constexpr int128_t& operator--() noexcept
		{
			*this -= int128_t( 1 );
			return *this;
		}

		/// @brief Postfix decrement.
		constexpr int128_t operator--( int ) noexcept
		{
			const int128_t prev = *this;
			--( *this );
			return prev;
		}

		/// @brief Adds @p rhs.
		constexpr int128_t& operator+=( const int128_t rhs ) noexcept
		{
			*this = *this + rhs;
			return *this;
		}

		/// @brief Subtracts @p rhs.
		constexpr int128_t& operator-=( const int128_t rhs ) noexcept
		{
			*this = *this - rhs;
			return *this;
		}

		/// @brief Multiplies by @p rhs.
		constexpr int128_t& operator*=( const int128_t rhs ) noexcept
		{
			*this = *this * rhs;
			return *this;
		}

		/// @brief Divides by @p rhs, truncating toward zero.
		/// @pre @p rhs must not be zero, and the quotient must be representable.
		constexpr int128_t& operator/=( const int128_t rhs ) noexcept
		{
			*this = *this / rhs;
			return *this;
		}

		/// @brief Computes remainder after signed division by @p rhs.
		/// @pre @p rhs must not be zero, and the quotient must be representable.
		constexpr int128_t& operator%=( const int128_t rhs ) noexcept
		{
			*this = *this % rhs;
			return *this;
		}

		/// @brief Bitwise AND assignment.
		constexpr int128_t& operator&=( const int128_t rhs ) noexcept
		{
			*this = *this & rhs;
			return *this;
		}

		/// @brief Bitwise OR assignment.
		constexpr int128_t& operator|=( const int128_t rhs ) noexcept
		{
			*this = *this | rhs;
			return *this;
		}

		/// @brief Bitwise XOR assignment.
		constexpr int128_t& operator^=( const int128_t rhs ) noexcept
		{
			*this = *this ^ rhs;
			return *this;
		}

		/// @brief Left-shifts by @p shift bits.
		/// @pre @p shift must be in @c [0, 127].
		template <std::integral Shift>
		constexpr int128_t& operator<<=( const Shift shift ) noexcept
		{
			*this = *this << shift;
			return *this;
		}

		/// @brief Left-shifts by @p shift bits.
		/// @pre @p shift must be in @c [0, 127].
		constexpr int128_t& operator<<=( const int128_t shift ) noexcept
		{
			*this = *this << shift;
			return *this;
		}

		/// @brief Arithmetic right-shifts by @p shift bits.
		/// @pre @p shift must be in @c [0, 127].
		template <std::integral Shift>
		constexpr int128_t& operator>>=( const Shift shift ) noexcept
		{
			*this = *this >> shift;
			return *this;
		}

		/// @brief Arithmetic right-shifts by @p shift bits.
		/// @pre @p shift must be in @c [0, 127].
		constexpr int128_t& operator>>=( const int128_t shift ) noexcept
		{
			*this = *this >> shift;
			return *this;
		}

		/// @brief Compares two @c int128_t values for equality.
		[[nodiscard]] friend constexpr bool operator==( const int128_t lhs, const int128_t rhs ) noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return lhs.m_value == rhs.m_value;
#else
			return detail::soft_u128::eq( lhs.m_value, rhs.m_value );
#endif
		}

		/// @brief Three-way signed comparison.
		[[nodiscard]] friend constexpr std::strong_ordering operator<=>(
			const int128_t lhs, const int128_t rhs
		) noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return lhs.m_value <=> rhs.m_value;
#else
			return detail::soft_u128::cmp_signed( lhs.m_value, rhs.m_value );
#endif
		}

		/// @brief Adds two @c int128_t values.
		[[nodiscard]] friend constexpr int128_t operator+( const int128_t lhs, const int128_t rhs ) noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128 && MCLO_HAS_BUILTIN( __builtin_add_overflow )
			int128_t result;
			const bool overflow = __builtin_add_overflow( lhs.m_value, rhs.m_value, &result.m_value );
#else
			const int128_t result( uint128_t( lhs ) + uint128_t( rhs ) );
			const bool overflow =
				( lhs.high() < 0 ) == ( rhs.high() < 0 ) && ( result.high() < 0 ) != ( lhs.high() < 0 );
#endif
			MCLO_ASSUME( !overflow, "Signed 128-bit addition overflow" );
			return result;
		}

		/// @brief Subtracts @p rhs from @p lhs.
		[[nodiscard]] friend constexpr int128_t operator-( const int128_t lhs, const int128_t rhs ) noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128 && MCLO_HAS_BUILTIN( __builtin_sub_overflow )
			int128_t result;
			const bool overflow = __builtin_sub_overflow( lhs.m_value, rhs.m_value, &result.m_value );
#else
			const int128_t result( uint128_t( lhs ) - uint128_t( rhs ) );
			const bool overflow =
				( lhs.high() < 0 ) != ( rhs.high() < 0 ) && ( result.high() < 0 ) != ( lhs.high() < 0 );
#endif
			MCLO_ASSUME( !overflow, "Signed 128-bit subtraction overflow" );
			return result;
		}

		/// @brief Multiplies two @c int128_t values.
		[[nodiscard]] friend constexpr int128_t operator*( const int128_t lhs, const int128_t rhs ) noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128 && MCLO_HAS_BUILTIN( __builtin_mul_overflow )
			int128_t result;
			const bool overflow = __builtin_mul_overflow( lhs.m_value, rhs.m_value, &result.m_value );
			MCLO_ASSUME( !overflow, "Signed 128-bit multiplication overflow" );
			return result;
#else
			const auto lhs_raw = lhs.to_soft();
			const auto rhs_raw = rhs.to_soft();
			MCLO_ASSUME(
				detail::soft_u128::mul_signed_fits( lhs_raw, rhs_raw ), "Signed 128-bit multiplication overflow"
			);
			return int128_t( detail::soft_u128::mul( lhs_raw, rhs_raw ) );
#endif
		}

		/// @brief Divides @p lhs by @p rhs, truncating toward zero.
		/// @pre @p rhs must not be zero, and @p lhs / @p rhs must not be @c INT128_MIN / -1.
		[[nodiscard]] friend constexpr int128_t operator/( const int128_t lhs, const int128_t rhs ) noexcept
		{
			assume_valid_division( lhs, rhs );
#if MCLO_DETAIL_HAS_FULL_NATIVE_INT128
			return int128_t( native_tag{}, lhs.m_value / rhs.m_value );
#else
			return int128_t( detail::soft_u128::divmod_signed( lhs.to_soft(), rhs.to_soft() ).quotient );
#endif
		}

		/// @brief Computes signed remainder of @p lhs divided by @p rhs (sign matches @p lhs).
		/// @pre @p rhs must not be zero, and @p lhs % @p rhs must not be @c INT128_MIN % -1.
		[[nodiscard]] friend constexpr int128_t operator%( const int128_t lhs, const int128_t rhs ) noexcept
		{
			assume_valid_division( lhs, rhs );
#if MCLO_DETAIL_HAS_FULL_NATIVE_INT128
			return int128_t( native_tag{}, lhs.m_value % rhs.m_value );
#else
			return int128_t( detail::soft_u128::divmod_signed( lhs.to_soft(), rhs.to_soft() ).remainder );
#endif
		}

		/// @brief Bitwise AND.
		[[nodiscard]] friend constexpr int128_t operator&( const int128_t lhs, const int128_t rhs ) noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return int128_t( native_tag{}, lhs.m_value & rhs.m_value );
#else
			return int128_t( detail::soft_u128::bit_and( lhs.m_value, rhs.m_value ) );
#endif
		}

		/// @brief Bitwise OR.
		[[nodiscard]] friend constexpr int128_t operator|( const int128_t lhs, const int128_t rhs ) noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return int128_t( native_tag{}, lhs.m_value | rhs.m_value );
#else
			return int128_t( detail::soft_u128::bit_or( lhs.m_value, rhs.m_value ) );
#endif
		}

		/// @brief Bitwise XOR.
		[[nodiscard]] friend constexpr int128_t operator^( const int128_t lhs, const int128_t rhs ) noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return int128_t( native_tag{}, lhs.m_value ^ rhs.m_value );
#else
			return int128_t( detail::soft_u128::bit_xor( lhs.m_value, rhs.m_value ) );
#endif
		}

		/// @brief Left-shifts @p lhs by @p shift bits.
		/// @pre @p shift must be in @c [0, 127].
		template <std::integral Shift>
		[[nodiscard]] friend constexpr int128_t operator<<( const int128_t lhs, const Shift shift ) noexcept
		{
			const auto s = detail::checked_shift_count( shift );
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return int128_t(
				native_tag{}, static_cast<native_type>( static_cast<unsigned_native_type>( lhs.m_value ) << s )
			);
#else
			return int128_t( detail::soft_u128::shl( lhs.m_value, s ) );
#endif
		}

		/// @brief Left-shifts @p lhs by @p shift bits.
		/// @pre @p shift must be in @c [0, 127].
		[[nodiscard]] friend constexpr int128_t operator<<( const int128_t lhs, const int128_t shift ) noexcept
		{
			return lhs << detail::checked_shift_count( shift.high(), shift.low() );
		}

		/// @brief Arithmetic right-shifts @p lhs by @p shift bits (sign-extending negative values).
		/// @pre @p shift must be in @c [0, 127].
		template <std::integral Shift>
		[[nodiscard]] friend constexpr int128_t operator>>( const int128_t lhs, const Shift shift ) noexcept
		{
			const auto s = detail::checked_shift_count( shift );
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return int128_t( native_tag{}, lhs.m_value >> s );
#else
			return int128_t( detail::soft_u128::sar( lhs.m_value, s ) );
#endif
		}

		/// @brief Arithmetic right-shifts @p lhs by @p shift bits (sign-extending negative values).
		/// @pre @p shift must be in @c [0, 127].
		[[nodiscard]] friend constexpr int128_t operator>>( const int128_t lhs, const int128_t shift ) noexcept
		{
			return lhs >> detail::checked_shift_count( shift.high(), shift.low() );
		}

	private:
		friend class uint128_t;

		[[nodiscard]] constexpr bool is_min() const noexcept
		{
			return high() == std::numeric_limits<std::int64_t>::min() && low() == 0;
		}

		static constexpr void assume_valid_division( const int128_t lhs, const int128_t rhs ) noexcept
		{
			const bool nonzero = static_cast<bool>( rhs );
			const bool overflow = lhs.is_min() && rhs == -1;
			MCLO_ASSUME( nonzero, "Division by zero" );
			MCLO_ASSUME( !overflow, "Signed 128-bit division overflow" );
		}

#if MCLO_DETAIL_HAS_NATIVE_INT128
		__extension__ using native_type = __int128;
		__extension__ using unsigned_native_type = unsigned __int128;

		struct native_tag
		{
		};

		constexpr int128_t( native_tag, const native_type value ) noexcept
			: m_value( value )
		{
		}
#endif

		constexpr explicit int128_t( const detail::soft_u128 raw ) noexcept
		{
			set_parts( raw.high, raw.low );
		}

		constexpr void set_parts( const std::uint64_t hi, const std::uint64_t lo ) noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128
			m_value = static_cast<native_type>(
				( static_cast<unsigned_native_type>( hi ) << 64 ) | static_cast<unsigned_native_type>( lo )
			);
#else
			m_value = detail::soft_u128::make( lo, hi );
#endif
		}

		[[nodiscard]] constexpr detail::soft_u128 to_soft() const noexcept
		{
#if MCLO_DETAIL_HAS_NATIVE_INT128
			return detail::soft_u128::make( low(), static_cast<std::uint64_t>( high() ) );
#else
			return m_value;
#endif
		}

#if MCLO_DETAIL_HAS_NATIVE_INT128
		native_type m_value;
#else
		detail::soft_u128 m_value;
#endif
	};

	constexpr uint128_t::uint128_t( const int128_t value ) noexcept
	{
		set_parts( static_cast<std::uint64_t>( value.high() ), value.low() );
	}

	static_assert( sizeof( uint128_t ) == 16 );
	static_assert( alignof( uint128_t ) == 16 );
	static_assert( std::is_trivially_copyable_v<uint128_t> );
	static_assert( std::is_trivially_default_constructible_v<uint128_t> );

	static_assert( sizeof( int128_t ) == 16 );
	static_assert( alignof( int128_t ) == 16 );
	static_assert( std::is_trivially_copyable_v<int128_t> );
	static_assert( std::is_trivially_default_constructible_v<int128_t> );

	/// @brief Returns the absolute value of an @c int128_t.
	/// @pre @p value must not be @c std::numeric_limits<int128_t>::min().
	[[nodiscard]] constexpr int128_t abs( const int128_t value ) noexcept
	{
		return value < 0 ? -value : value;
	}

	inline namespace literals
	{
		inline namespace int128_literals
		{
			/// @brief User-defined literal producing a @c uint128_t from a decimal, @c 0x hex, @c 0b binary, or @c 0
			/// octal integer literal with optional @c ' digit separators.
			template <char... Chars>
			[[nodiscard]] consteval uint128_t operator""_u128() noexcept
			{
				const auto raw = detail::parse_int128_literal<false, Chars...>();
				return uint128_t::from_parts( raw.high, raw.low );
			}

			/// @brief User-defined literal producing an @c int128_t from a decimal, @c 0x hex, @c 0b binary, or @c 0
			/// octal integer literal with optional @c ' digit separators.
			template <char... Chars>
			[[nodiscard]] consteval int128_t operator""_i128() noexcept
			{
				const auto raw = detail::parse_int128_literal<true, Chars...>();
				return int128_t::from_parts( static_cast<std::int64_t>( raw.high ), raw.low );
			}
		}
	}
}

template <>
class std::numeric_limits<mclo::uint128_t>
{
	using type = mclo::uint128_t;

public:
	static constexpr bool is_specialized = true;
	static constexpr bool is_signed = false;
	static constexpr bool is_integer = true;
	static constexpr bool is_exact = true;
	static constexpr bool has_infinity = false;
	static constexpr bool has_quiet_NaN = false;
	static constexpr bool has_signaling_NaN = false;
	MCLO_DISABLE_WARNINGS( MCLO_WARNING_DEPRECATED )
	static constexpr std::float_denorm_style has_denorm = std::denorm_absent;
	static constexpr bool has_denorm_loss = false;
	MCLO_RESTORE_WARNINGS
	static constexpr std::float_round_style round_style = std::round_toward_zero;
	static constexpr bool is_iec559 = false;
	static constexpr bool is_bounded = true;
	static constexpr bool is_modulo = true;
	static constexpr int digits = 128;
	static constexpr int digits10 = 38;
	static constexpr int max_digits10 = 0;
	static constexpr int radix = 2;
	static constexpr int min_exponent = 0;
	static constexpr int min_exponent10 = 0;
	static constexpr int max_exponent = 0;
	static constexpr int max_exponent10 = 0;
	static constexpr bool traps = false;
	static constexpr bool tinyness_before = false;

	[[nodiscard]] static constexpr type min() noexcept
	{
		return type( 0u );
	}

	[[nodiscard]] static constexpr type lowest() noexcept
	{
		return type( 0u );
	}

	[[nodiscard]] static constexpr type max() noexcept
	{
		return type::from_parts( ~std::uint64_t{ 0 }, ~std::uint64_t{ 0 } );
	}

	[[nodiscard]] static constexpr type epsilon() noexcept
	{
		return type( 0u );
	}

	[[nodiscard]] static constexpr type round_error() noexcept
	{
		return type( 0u );
	}

	[[nodiscard]] static constexpr type infinity() noexcept
	{
		return type( 0u );
	}

	[[nodiscard]] static constexpr type quiet_NaN() noexcept
	{
		return type( 0u );
	}

	[[nodiscard]] static constexpr type signaling_NaN() noexcept
	{
		return type( 0u );
	}

	[[nodiscard]] static constexpr type denorm_min() noexcept
	{
		return type( 0u );
	}
};

template <>
class std::numeric_limits<mclo::int128_t>
{
	using type = mclo::int128_t;

public:
	static constexpr bool is_specialized = true;
	static constexpr bool is_signed = true;
	static constexpr bool is_integer = true;
	static constexpr bool is_exact = true;
	static constexpr bool has_infinity = false;
	static constexpr bool has_quiet_NaN = false;
	static constexpr bool has_signaling_NaN = false;
	MCLO_DISABLE_WARNINGS( MCLO_WARNING_DEPRECATED )
	static constexpr std::float_denorm_style has_denorm = std::denorm_absent;
	static constexpr bool has_denorm_loss = false;
	MCLO_RESTORE_WARNINGS
	static constexpr std::float_round_style round_style = std::round_toward_zero;
	static constexpr bool is_iec559 = false;
	static constexpr bool is_bounded = true;
	static constexpr bool is_modulo = false;
	static constexpr int digits = 127;
	static constexpr int digits10 = 38;
	static constexpr int max_digits10 = 0;
	static constexpr int radix = 2;
	static constexpr int min_exponent = 0;
	static constexpr int min_exponent10 = 0;
	static constexpr int max_exponent = 0;
	static constexpr int max_exponent10 = 0;
	static constexpr bool traps = false;
	static constexpr bool tinyness_before = false;

	[[nodiscard]] static constexpr type min() noexcept
	{
		return type::from_parts( std::numeric_limits<std::int64_t>::min(), 0ULL );
	}

	[[nodiscard]] static constexpr type lowest() noexcept
	{
		return min();
	}

	[[nodiscard]] static constexpr type max() noexcept
	{
		return type::from_parts( std::numeric_limits<std::int64_t>::max(), ~std::uint64_t{ 0 } );
	}

	[[nodiscard]] static constexpr type epsilon() noexcept
	{
		return type( 0 );
	}

	[[nodiscard]] static constexpr type round_error() noexcept
	{
		return type( 0 );
	}

	[[nodiscard]] static constexpr type infinity() noexcept
	{
		return type( 0 );
	}

	[[nodiscard]] static constexpr type quiet_NaN() noexcept
	{
		return type( 0 );
	}

	[[nodiscard]] static constexpr type signaling_NaN() noexcept
	{
		return type( 0 );
	}

	[[nodiscard]] static constexpr type denorm_min() noexcept
	{
		return type( 0 );
	}
};

template <>
struct std::hash<mclo::uint128_t>
{
	[[nodiscard]] std::size_t operator()( const mclo::uint128_t value ) const noexcept
	{
		const std::size_t h1 = std::hash<std::uint64_t>{}( value.low() );
		const std::size_t h2 = std::hash<std::uint64_t>{}( value.high() );
		return h1 ^ ( h2 + static_cast<std::size_t>( 0x9e3779b97f4a7c15ULL ) + ( h1 << 6 ) + ( h1 >> 2 ) );
	}
};

template <>
struct std::hash<mclo::int128_t>
{
	[[nodiscard]] std::size_t operator()( const mclo::int128_t value ) const noexcept
	{
		return std::hash<mclo::uint128_t>{}( static_cast<mclo::uint128_t>( value ) );
	}
};

#undef MCLO_DETAIL_HAS_NATIVE_INT128
#undef MCLO_DETAIL_HAS_FULL_NATIVE_INT128
