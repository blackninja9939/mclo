#pragma once

#include "mclo/platform/compiler_detection.hpp"

// Clang targeting Windows (MSVC ABI) defines __SIZEOF_INT128__ but links against the MSVC CRT, which does not provide
// compiler-rt's __divti3/__modti3/__udivti3 runtime helpers. Use MSVC STL's header-only 128-bit integers under
// _MSC_VER.
#if defined( __SIZEOF_INT128__ ) && !defined( _MSC_VER )

namespace mclo
{
	__extension__ using int128_t = __int128;
	__extension__ using uint128_t = unsigned __int128;
}

#elif defined( _MSC_VER )

#include <__msvc_int128.hpp>

namespace mclo
{
	using int128_t = std::_Signed128;
	using uint128_t = std::_Unsigned128;
}

#else
#error "128-bit integer types are not supported on this platform/compiler"
#endif
