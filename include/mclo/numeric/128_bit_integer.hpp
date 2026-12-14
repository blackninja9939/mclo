#pragma once

#include "mclo/platform/compiler_detection.hpp"

#if defined( __SIZEOF_INT128__ )

namespace mclo
{
	using int128_t = __int128;
	using uint128_t = unsigned __int128;
}

#elif defined( MCLO_COMPILER_MSVC )

#include <__msvc_int128.hpp>

namespace mclo
{
	using int128_t = std::_Signed128;
	using uint128_t = std::_Unsigned128;
}

#else
#error "128-bit integer types are not supported on this platform/compiler"
#endif
