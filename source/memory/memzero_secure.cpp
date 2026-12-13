// Opt in to the C11 Annex K bounds-checked functions (memset_s) where the C library provides them. This must be
// defined before any standard library header is included.
#ifndef __STDC_WANT_LIB_EXT1__
#define __STDC_WANT_LIB_EXT1__ 1
#endif

#include "mclo/memory/memzero_secure.hpp"

#include "mclo/platform/compiler_detection.hpp"
#include "mclo/platform/os_detection.hpp"

#ifdef MCLO_OS_WINDOWS
#include "mclo/platform/windows_wrapper.hpp"
#endif

#include <cstdint>
#include <cstring>

#if defined( MCLO_OS_LINUX ) && defined( __GLIBC__ ) && ( __GLIBC__ > 2 || ( __GLIBC__ == 2 && __GLIBC_MINOR__ >= 25 ) )
#include <string.h> // explicit_bzero
#define MCLO_DETAIL_HAS_EXPLICIT_BZERO 1
#elif defined( MCLO_OS_ANDROID ) && defined( __ANDROID_API__ ) && __ANDROID_API__ >= 34
#include <string.h> // explicit_bzero
#define MCLO_DETAIL_HAS_EXPLICIT_BZERO 1
#endif

void mclo::memzero_secure( void* const ptr, const std::size_t size ) noexcept
{
	if ( !ptr || size == 0 )
	{
		return;
	}

#if defined( MCLO_OS_WINDOWS )
	SecureZeroMemory( ptr, size );
#elif defined( MCLO_DETAIL_HAS_EXPLICIT_BZERO )
	::explicit_bzero( ptr, size );
#elif defined( MCLO_COMPILER_GCC_COMPATIBLE )
	// An empty asm block with a memory clobber forces the preceding store to be observable, preventing the optimiser
	// from removing it as a dead store.
	std::memset( ptr, 0, size );
	__asm__ __volatile__( "" : : "r"( ptr ) : "memory" );
#elif defined( __STDC_LIB_EXT1__ )
	auto* current = static_cast<std::uint8_t*>( ptr );
	std::size_t remaining = size;
	while ( remaining > 0 )
	{
		const rsize_t chunk = remaining > RSIZE_MAX ? RSIZE_MAX : static_cast<rsize_t>( remaining );
		::memset_s( current, chunk, 0, chunk );
		current += chunk;
		remaining -= chunk;
	}
#else
	auto* const bytes = static_cast<volatile std::uint8_t*>( ptr );
	for ( std::size_t index = 0; index < size; ++index )
	{
		bytes[ index ] = 0;
	}
#endif
}

#ifdef MCLO_DETAIL_HAS_EXPLICIT_BZERO
#undef MCLO_DETAIL_HAS_EXPLICIT_BZERO
#endif
