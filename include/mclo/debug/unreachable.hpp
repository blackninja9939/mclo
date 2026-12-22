#pragma once

#include <version>

#if defined( __cpp_lib_unreachable ) && __cpp_lib_unreachable >= 202202L

#include <utility>

namespace mclo
{
	/// @brief Marks the current execution point as unreachable, acting as an optimisation hint.
	using std::unreachable;
}

#else

#include "mclo/platform/attributes.hpp"
#include "mclo/platform/compiler_detection.hpp"

#if !defined( MCLO_COMPILER_GCC_COMPATIBLE ) && !defined( MCLO_COMPILER_MSVC )
#include <cstdlib>
#endif

namespace mclo
{
	/// @brief Marks the current execution point as unreachable, acting as an optimisation hint.
	/// @details A polyfill for C++23 @c std::unreachable, used when the standard library does not provide it.
	/// @warning Reaching this call at run time invokes undefined behaviour.
	[[noreturn]] MCLO_FORCE_INLINE void unreachable() noexcept
	{
#ifdef MCLO_COMPILER_GCC_COMPATIBLE
		__builtin_unreachable();
#elif defined( MCLO_COMPILER_MSVC )
		__assume( false );
#else
		std::abort();
#endif
	}
}

#endif
