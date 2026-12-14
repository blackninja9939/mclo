#pragma once

#include "mclo/debug/assert.hpp"
#include "mclo/numeric/standard_integer_type.hpp"
#include "mclo/platform/compiler_detection.hpp"

#include <limits>
#include <utility>

#ifdef MCLO_COMPILER_MSVC
#include <intrin.h>
#endif

namespace mclo::detail
{
	template <standard_integral T>
	[[nodiscard]] constexpr bool overflowing_add_manual( const T x, const T y, T& result ) noexcept
	{
		if constexpr ( standard_unsigned_integral<T> )
		{
			result = static_cast<T>( x + y );
			return result < x;
		}
		else
		{
			using uint_type = std::make_unsigned_t<T>;
			result = static_cast<T>( static_cast<uint_type>( x ) + static_cast<uint_type>( y ) );
			return ( x > 0 && y > 0 && result <= 0 ) || ( x < 0 && y < 0 && result >= 0 );
		}
	}

	template <standard_integral T>
	[[nodiscard]] constexpr bool overflowing_sub_manual( const T x, const T y, T& result ) noexcept
	{
		if constexpr ( standard_unsigned_integral<T> )
		{
			result = static_cast<T>( x - y );
			return x < y;
		}
		else
		{
			using uint_type = std::make_unsigned_t<T>;
			result = static_cast<T>( static_cast<uint_type>( x ) - static_cast<uint_type>( y ) );
			return ( y > 0 && x < std::numeric_limits<T>::min() + y )
				|| ( y < 0 && x > std::numeric_limits<T>::max() + y );
		}
	}

	template <standard_integral T>
	[[nodiscard]] constexpr bool overflowing_mul_manual( const T x, const T y, T& result ) noexcept
	{
		if ( x == 0 || y == 0 )
		{
			result = 0;
			return false;
		}
		if constexpr ( standard_unsigned_integral<T> )
		{
			// Multiply in at least unsigned int so narrow unsigned types (uint8_t/uint16_t) do not promote to signed
			// int and trigger signed overflow UB in constant evaluation.
			using mul_t = std::conditional_t<( sizeof( T ) < sizeof( unsigned int ) ), unsigned int, T>;
			result = static_cast<T>( static_cast<mul_t>( x ) * static_cast<mul_t>( y ) );
			return y > std::numeric_limits<T>::max() / x;
		}
		else
		{
			using uint_type = std::make_unsigned_t<T>;
			using mul_t = std::conditional_t<( sizeof( uint_type ) < sizeof( unsigned int ) ), unsigned int, uint_type>;
			const uint_type left_uint = static_cast<uint_type>(
				x < 0 ? ( uint_type{ 0 } - static_cast<uint_type>( x ) ) : static_cast<uint_type>( x )
			);
			const uint_type right_uint = static_cast<uint_type>(
				y < 0 ? ( uint_type{ 0 } - static_cast<uint_type>( y ) ) : static_cast<uint_type>( y )
			);
			const uint_type result_uint =
				static_cast<uint_type>( static_cast<mul_t>( left_uint ) * static_cast<mul_t>( right_uint ) );

			const bool negative = ( x < 0 ) != ( y < 0 );
			result = static_cast<T>( negative ? ( uint_type{ 0 } - result_uint ) : result_uint );

			constexpr auto int_max = static_cast<uint_type>( std::numeric_limits<T>::max() );
			if ( negative )
			{
				return left_uint > ( int_max + uint_type{ 1 } ) / right_uint;
			}
			else
			{
				return left_uint > int_max / right_uint;
			}
		}
	}

	template <standard_integral T>
	[[nodiscard]] constexpr bool overflowing_div_manual( const T x, const T y, T& result ) noexcept
	{
		if constexpr ( standard_unsigned_integral<T> )
		{
			result = static_cast<T>( x / y );
			return false;
		}
		else
		{
			if ( x == std::numeric_limits<T>::min() && y == -1 )
			{
				result = std::numeric_limits<T>::min();
				return true;
			}
			result = static_cast<T>( x / y );
			return false;
		}
	}

	template <standard_integral T>
	[[nodiscard]] constexpr bool overflowing_add( const T x, const T y, T& result ) noexcept
	{
#ifdef MCLO_COMPILER_MSVC
		if ( std::is_constant_evaluated() )
		{
			return overflowing_add_manual( x, y, result );
		}
		else
		{
			if constexpr ( standard_signed_integral<T> )
			{
				if constexpr ( sizeof( T ) == 1 )
				{
					signed char out{};
					const bool overflowed =
						_add_overflow_i8( 0, static_cast<signed char>( x ), static_cast<signed char>( y ), &out );
					result = static_cast<T>( out );
					return overflowed;
				}
				else if constexpr ( sizeof( T ) == 2 )
				{
					signed short out{};
					const bool overflowed =
						_add_overflow_i16( 0, static_cast<signed short>( x ), static_cast<signed short>( y ), &out );
					result = static_cast<T>( out );
					return overflowed;
				}
				else if constexpr ( sizeof( T ) == 4 )
				{
					signed int out{};
					const bool overflowed =
						_add_overflow_i32( 0, static_cast<signed int>( x ), static_cast<signed int>( y ), &out );
					result = static_cast<T>( out );
					return overflowed;
				}
				else if constexpr ( sizeof( T ) == 8 )
				{
					signed __int64 out{};
					const bool overflowed = _add_overflow_i64(
						0, static_cast<signed __int64>( x ), static_cast<signed __int64>( y ), &out
					);
					result = static_cast<T>( out );
					return overflowed;
				}
				else
				{
					return overflowing_add_manual( x, y, result );
				}
			}
			else
			{
				if constexpr ( sizeof( T ) == 1 )
				{
					unsigned char out{};
					const bool overflowed =
						_addcarry_u8( 0, static_cast<unsigned char>( x ), static_cast<unsigned char>( y ), &out );
					result = static_cast<T>( out );
					return overflowed;
				}
				else if constexpr ( sizeof( T ) == 2 )
				{
					unsigned short out{};
					const bool overflowed =
						_addcarry_u16( 0, static_cast<unsigned short>( x ), static_cast<unsigned short>( y ), &out );
					result = static_cast<T>( out );
					return overflowed;
				}
				else if constexpr ( sizeof( T ) == 4 )
				{
					unsigned int out{};
					const bool overflowed =
						_addcarry_u32( 0, static_cast<unsigned int>( x ), static_cast<unsigned int>( y ), &out );
					result = static_cast<T>( out );
					return overflowed;
				}
				else if constexpr ( sizeof( T ) == 8 )
				{
					unsigned __int64 out{};
					const bool overflowed = _addcarry_u64(
						0, static_cast<unsigned __int64>( x ), static_cast<unsigned __int64>( y ), &out
					);
					result = static_cast<T>( out );
					return overflowed;
				}
				else
				{
					return overflowing_add_manual( x, y, result );
				}
			}
		}
#else
		return __builtin_add_overflow( x, y, &result );
#endif
	}

	template <standard_integral T>
	[[nodiscard]] constexpr bool overflowing_sub( const T x, const T y, T& result ) noexcept
	{
#ifdef MCLO_COMPILER_MSVC
		if ( std::is_constant_evaluated() )
		{
			return overflowing_sub_manual( x, y, result );
		}
		else
		{
			if constexpr ( standard_signed_integral<T> )
			{
				if constexpr ( sizeof( T ) == 1 )
				{
					signed char out{};
					const bool overflowed =
						_sub_overflow_i8( 0, static_cast<signed char>( x ), static_cast<signed char>( y ), &out );
					result = static_cast<T>( out );
					return overflowed;
				}
				else if constexpr ( sizeof( T ) == 2 )
				{
					signed short out{};
					const bool overflowed =
						_sub_overflow_i16( 0, static_cast<signed short>( x ), static_cast<signed short>( y ), &out );
					result = static_cast<T>( out );
					return overflowed;
				}
				else if constexpr ( sizeof( T ) == 4 )
				{
					signed int out{};
					const bool overflowed =
						_sub_overflow_i32( 0, static_cast<signed int>( x ), static_cast<signed int>( y ), &out );
					result = static_cast<T>( out );
					return overflowed;
				}
				else if constexpr ( sizeof( T ) == 8 )
				{
					signed __int64 out{};
					const bool overflowed = _sub_overflow_i64(
						0, static_cast<signed __int64>( x ), static_cast<signed __int64>( y ), &out
					);
					result = static_cast<T>( out );
					return overflowed;
				}
				else
				{
					return overflowing_sub_manual( x, y, result );
				}
			}
			else
			{
				if constexpr ( sizeof( T ) == 1 )
				{
					unsigned char out{};
					const bool overflowed =
						_subborrow_u8( 0, static_cast<unsigned char>( x ), static_cast<unsigned char>( y ), &out );
					result = static_cast<T>( out );
					return overflowed;
				}
				else if constexpr ( sizeof( T ) == 2 )
				{
					unsigned short out{};
					const bool overflowed =
						_subborrow_u16( 0, static_cast<unsigned short>( x ), static_cast<unsigned short>( y ), &out );
					result = static_cast<T>( out );
					return overflowed;
				}
				else if constexpr ( sizeof( T ) == 4 )
				{
					unsigned int out{};
					const bool overflowed =
						_subborrow_u32( 0, static_cast<unsigned int>( x ), static_cast<unsigned int>( y ), &out );
					result = static_cast<T>( out );
					return overflowed;
				}
				else if constexpr ( sizeof( T ) == 8 )
				{
					unsigned __int64 out{};
					const bool overflowed = _subborrow_u64(
						0, static_cast<unsigned __int64>( x ), static_cast<unsigned __int64>( y ), &out
					);
					result = static_cast<T>( out );
					return overflowed;
				}
				else
				{
					return overflowing_sub_manual( x, y, result );
				}
			}
		}
#else
		return __builtin_sub_overflow( x, y, &result );
#endif
	}

	template <standard_integral T>
	[[nodiscard]] constexpr bool overflowing_mul( const T x, const T y, T& result ) noexcept
	{
#ifdef MCLO_COMPILER_MSVC
		if ( std::is_constant_evaluated() )
		{
			return overflowing_mul_manual( x, y, result );
		}
		else
		{
			if constexpr ( standard_signed_integral<T> )
			{
				if constexpr ( sizeof( T ) == 1 )
				{
					signed short value{};
					const bool overflowed =
						_mul_full_overflow_i8( static_cast<signed char>( x ), static_cast<signed char>( y ), &value );
					result = static_cast<T>( value );
					return overflowed;
				}
				else if constexpr ( sizeof( T ) == 2 )
				{
					signed short out{};
					const bool overflowed =
						_mul_overflow_i16( static_cast<signed short>( x ), static_cast<signed short>( y ), &out );
					result = static_cast<T>( out );
					return overflowed;
				}
				else if constexpr ( sizeof( T ) == 4 )
				{
					signed int out{};
					const bool overflowed =
						_mul_overflow_i32( static_cast<signed int>( x ), static_cast<signed int>( y ), &out );
					result = static_cast<T>( out );
					return overflowed;
				}
				else if constexpr ( sizeof( T ) == 8 )
				{
					signed __int64 out{};
					const bool overflowed =
						_mul_overflow_i64( static_cast<signed __int64>( x ), static_cast<signed __int64>( y ), &out );
					result = static_cast<T>( out );
					return overflowed;
				}
				else
				{
					return overflowing_mul_manual( x, y, result );
				}
			}
			else
			{
				if constexpr ( sizeof( T ) == 1 )
				{
					unsigned short value{};
					const bool overflowed = _mul_full_overflow_u8(
						static_cast<unsigned char>( x ), static_cast<unsigned char>( y ), &value
					);
					result = static_cast<T>( value );
					return overflowed;
				}
				else if constexpr ( sizeof( T ) == 2 )
				{
					unsigned short out{};
					unsigned short high{};
					const bool overflowed = _mul_full_overflow_u16(
						static_cast<unsigned short>( x ), static_cast<unsigned short>( y ), &out, &high
					);
					result = static_cast<T>( out );
					return overflowed;
				}
				else if constexpr ( sizeof( T ) == 4 )
				{
					unsigned int out{};
					unsigned int high{};
					const bool overflowed = _mul_full_overflow_u32(
						static_cast<unsigned int>( x ), static_cast<unsigned int>( y ), &out, &high
					);
					result = static_cast<T>( out );
					return overflowed;
				}
				else if constexpr ( sizeof( T ) == 8 )
				{
					unsigned __int64 out{};
					unsigned __int64 high{};
					const bool overflowed = _mul_full_overflow_u64(
						static_cast<unsigned __int64>( x ), static_cast<unsigned __int64>( y ), &out, &high
					);
					result = static_cast<T>( out );
					return overflowed;
				}
				else
				{
					return overflowing_mul_manual( x, y, result );
				}
			}
		}
#else
		return __builtin_mul_overflow( x, y, &result );
#endif
	}

	template <standard_integral T>
	[[nodiscard]] constexpr bool overflowing_div( const T x, const T y, T& result ) noexcept
	{
		MCLO_DEBUG_ASSERT( y != 0, "Division by 0 is undefined behaviour" );
		// No intrinsics since division doesn't really overflow
		return overflowing_div_manual( x, y, result );
	}
}
