#pragma once

#include "mclo/concepts/always_false.hpp"
#include "mclo/debug/assert.hpp"
#include "mclo/numeric/standard_integer_type.hpp"
#include "mclo/platform/arch_detection.hpp"
#include "mclo/platform/attributes.hpp"
#include "mclo/platform/builtins.hpp"
#include "mclo/platform/compiler_detection.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <type_traits>

#ifdef MCLO_ARCH_X86
#include <immintrin.h>
#endif

namespace mclo
{
#ifdef __cpp_lib_byteswap
	/// @brief Reverses the order of the bytes in an integer, swapping between big and little endian.
	/// @tparam T The integer type of the value.
	/// @param value The value whose bytes to reverse.
	/// @return @p value with its byte order reversed.
	using std::byteswap;
#else
	namespace detail
	{
		template <typename T>
		[[nodiscard]] constexpr T byteswap( const T value ) noexcept
		{
			auto bytes = std::bit_cast<std::array<std::byte, sizeof( T )>>( value );
			std::reverse( bytes.begin(), bytes.end() );
			return std::bit_cast<T>( bytes );
		}
	}

	/// @brief Reverses the order of the bytes in an integer, swapping between big and little endian.
	/// @tparam T The integer type of the value.
	/// @param value The value whose bytes to reverse.
	/// @return @p value with its byte order reversed.
	template <std::integral T>
	[[nodiscard]] constexpr T byteswap( const T value ) noexcept
	{
		static_assert( std::has_unique_object_representations_v<T>, "T may not have padding bits" );
		if constexpr ( sizeof( T ) == 1 )
		{
			return value;
		}
		else
		{
#if defined( MCLO_COMPILER_MSVC )
			if ( std::is_constant_evaluated() )
			{
				return detail::byteswap( value );
			}
			else
			{
				if constexpr ( sizeof( T ) == 2 )
				{
					return static_cast<T>( _byteswap_ushort( static_cast<unsigned short>( value ) ) );
				}
				else if constexpr ( sizeof( T ) == 4 )
				{
					return static_cast<T>( _byteswap_ulong( static_cast<unsigned long>( value ) ) );
				}
				else if constexpr ( sizeof( T ) == 8 )
				{
					return static_cast<T>( _byteswap_uint64( static_cast<unsigned long long>( value ) ) );
				}
				else
				{
					static_assert( mclo::always_false<T>, "Invalid integer size" );
				}
			}
#elif MCLO_HAS_BUILTIN( __builtin_bswap16 ) && MCLO_HAS_BUILTIN( __builtin_bswap32 )                                   \
	&& MCLO_HAS_BUILTIN( __builtin_bswap64 )
			if constexpr ( sizeof( T ) == 2 )
			{
				return static_cast<T>( __builtin_bswap16( static_cast<std::uint16_t>( value ) ) );
			}
			else if constexpr ( sizeof( T ) == 4 )
			{
				return static_cast<T>( __builtin_bswap32( static_cast<std::uint32_t>( value ) ) );
			}
			else if constexpr ( sizeof( T ) == 8 )
			{
				return static_cast<T>( __builtin_bswap64( static_cast<std::uint64_t>( value ) ) );
			}
			else
			{
				return detail::byteswap( value );
			}
#else
			return detail::byteswap( value );
#endif
		}
	}
#endif

	/// @brief Reverses the order of the bits in an integer.
	/// @tparam T The unsigned integer type of the value.
	/// @param value The value whose bits to reverse.
	/// @return @p value with the order of all its bits reversed.
	template <standard_unsigned_integral T>
	[[nodiscard]] constexpr T bit_reverse( T value ) noexcept
	{
#if MCLO_HAS_BUILTIN( __builtin_bitreverse8 ) && MCLO_HAS_BUILTIN( __builtin_bitreverse16 )                            \
	&& MCLO_HAS_BUILTIN( __builtin_bitreverse32 ) && MCLO_HAS_BUILTIN( __builtin_bitreverse64 )
		if constexpr ( sizeof( T ) == 1 )
		{
			return __builtin_bitreverse8( value );
		}
		else if constexpr ( sizeof( T ) == 2 )
		{
			return __builtin_bitreverse16( value );
		}
		else if constexpr ( sizeof( T ) == 4 )
		{
			return __builtin_bitreverse32( value );
		}
		else if constexpr ( sizeof( T ) == 8 )
		{
			return __builtin_bitreverse64( value );
		}
		else
		{
			static_assert( mclo::always_false<T>, "Invalid integer size" );
		}
#else
		using promoted_t = std::conditional_t<sizeof( T ) <= 4, std::uint32_t, std::uint64_t>;
		constexpr promoted_t mask4 = static_cast<promoted_t>( 0x0F0F0F0F0F0F0F0FULL );
		constexpr promoted_t mask2 = static_cast<promoted_t>( 0x3333333333333333ULL );
		constexpr promoted_t mask1 = static_cast<promoted_t>( 0x5555555555555555ULL );

		promoted_t x = byteswap( value );

		// Reverse within each byte
		x = ( ( x >> 4 ) & mask4 ) | ( ( x & mask4 ) << 4 );
		x = ( ( x >> 2 ) & mask2 ) | ( ( x & mask2 ) << 2 );
		x = ( ( x >> 1 ) & mask1 ) | ( ( x & mask1 ) << 1 );

		return static_cast<T>( x );
#endif
	}

	/// @brief Tiles the lowest @p length bits of a value to fill the whole integer width.
	/// @details Each bit @c i of the result is taken from bit @c i % length of @p value, repeating the
	/// low @p length bit pattern across the full width of @p T.
	/// @tparam T The unsigned integer type of the value.
	/// @param value The value whose lowest @p length bits form the pattern to repeat.
	/// @param length The number of low bits that make up the repeating pattern. Must be in [1, bit width of @p T].
	/// @return The repeating bit pattern expanded to fill @p T.
	/// @pre @p length must be greater than zero and not greater than @c std::numeric_limits<T>::digits.
	template <standard_unsigned_integral T>
	[[nodiscard]] constexpr T bit_repeat( const T value, const int length ) noexcept
	{
		constexpr int width = std::numeric_limits<T>::digits;
		MCLO_DEBUG_ASSERT( length > 0 && length <= width, "Pattern length must be in [1, width]" );

		const T mask = length == width ? static_cast<T>( ~T{ 0 } ) : static_cast<T>( ( T{ 1 } << length ) - T{ 1 } );
		T result = static_cast<T>( value & mask );
		for ( int shift = length; shift < width; shift *= 2 )
		{
			result = static_cast<T>( result | static_cast<T>( result << shift ) );
		}
		return result;
	}

	namespace detail
	{
#ifdef MCLO_ARCH_X86
		[[nodiscard]] bool has_bmi2() noexcept;

		MCLO_TARGET_FEATURE( "bmi2" )
		inline std::uint32_t bmi2_pext_u32( const std::uint32_t x, const std::uint32_t m ) noexcept
		{
			return _pext_u32( x, m );
		}

		MCLO_TARGET_FEATURE( "bmi2" )
		inline std::uint32_t bmi2_pdep_u32( const std::uint32_t x, const std::uint32_t m ) noexcept
		{
			return _pdep_u32( x, m );
		}

#ifdef MCLO_ARCH_64BIT
		MCLO_TARGET_FEATURE( "bmi2" )
		inline std::uint64_t bmi2_pext_u64( const std::uint64_t x, const std::uint64_t m ) noexcept
		{
			return _pext_u64( x, m );
		}

		MCLO_TARGET_FEATURE( "bmi2" )
		inline std::uint64_t bmi2_pdep_u64( const std::uint64_t x, const std::uint64_t m ) noexcept
		{
			return _pdep_u64( x, m );
		}
#endif
#endif

		template <standard_unsigned_integral T>
		[[nodiscard]] constexpr T bit_compress( const T x, const T m ) noexcept
		{
			T result = 0;
			for ( int i = 0, j = 0; i < std::numeric_limits<T>::digits; ++i )
			{
				if ( ( ( m >> i ) & T{ 1 } ) != 0 )
				{
					result = static_cast<T>( result | static_cast<T>( ( ( x >> i ) & T{ 1 } ) << j ) );
					++j;
				}
			}
			return result;
		}

		template <standard_unsigned_integral T>
		[[nodiscard]] constexpr T bit_expand( const T x, const T m ) noexcept
		{
			T result = 0;
			for ( int i = 0, j = 0; i < std::numeric_limits<T>::digits; ++i )
			{
				if ( ( ( m >> i ) & T{ 1 } ) != 0 )
				{
					result = static_cast<T>( result | static_cast<T>( ( ( x >> j ) & T{ 1 } ) << i ) );
					++j;
				}
			}
			return result;
		}
	}

	/// @brief Gathers the bits of a value selected by a mask into the contiguous low-order bits of the result.
	/// @details Equivalent to the x86 @c PEXT (parallel bit extract) operation, using the hardware instruction
	/// when BMI2 is available and falling back to a portable implementation otherwise.
	/// @tparam T The unsigned integer type of the operands.
	/// @param x The value to extract bits from.
	/// @param m The mask selecting which bits of @p x to gather.
	/// @return The bits of @p x where @p m is set, packed into the low-order bits in order.
	template <standard_unsigned_integral T>
	[[nodiscard]] constexpr T bit_compress( const T x, const T m ) noexcept
	{
#ifdef MCLO_ARCH_X86
		if ( !std::is_constant_evaluated() && detail::has_bmi2() )
		{
			if constexpr ( sizeof( T ) <= 4 )
			{
				return static_cast<T>( detail::bmi2_pext_u32( x, m ) );
			}
#ifdef MCLO_ARCH_64BIT
			else if constexpr ( sizeof( T ) == 8 )
			{
				return static_cast<T>( detail::bmi2_pext_u64( x, m ) );
			}
#endif
		}
#endif
		return detail::bit_compress( x, m );
	}

	/// @brief Scatters the contiguous low-order bits of a value into the positions selected by a mask.
	/// @details Equivalent to the x86 @c PDEP (parallel bit deposit) operation, using the hardware instruction
	/// when BMI2 is available and falling back to a portable implementation otherwise. It is the inverse of
	/// @ref bit_compress for the same mask.
	/// @tparam T The unsigned integer type of the operands.
	/// @param x The value whose low-order bits to deposit.
	/// @param m The mask selecting which result bits to fill.
	/// @return A value with the low-order bits of @p x placed at the positions where @p m is set.
	template <standard_unsigned_integral T>
	[[nodiscard]] constexpr T bit_expand( const T x, const T m ) noexcept
	{
#ifdef MCLO_ARCH_X86
		if ( !std::is_constant_evaluated() && detail::has_bmi2() )
		{
			if constexpr ( sizeof( T ) <= 4 )
			{
				return static_cast<T>( detail::bmi2_pdep_u32( x, m ) );
			}
#ifdef MCLO_ARCH_64BIT
			else if constexpr ( sizeof( T ) == 8 )
			{
				return static_cast<T>( detail::bmi2_pdep_u64( x, m ) );
			}
#endif
		}
#endif
		return detail::bit_expand( x, m );
	}
}
