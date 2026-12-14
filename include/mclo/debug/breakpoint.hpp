#pragma once

#include <version>

#if defined( __cpp_lib_debugging ) && __cpp_lib_debugging >= 202311L

#include <debugging>

namespace mclo
{
	/// @brief Triggers a debugger breakpoint at the call site.
	using std::breakpoint;

	/// @brief Triggers a debugger breakpoint at the call site only when a debugger is attached.
	using std::breakpoint_if_debugging;
}

#else

#include "mclo/debug/debugger_present.hpp"
#include "mclo/platform/arch_detection.hpp"
#include "mclo/platform/attributes.hpp"
#include "mclo/platform/builtins.hpp"
#include "mclo/platform/compiler_detection.hpp"

#if defined( MCLO_COMPILER_MSVC )
#include <intrin.h>
#elif !MCLO_HAS_BUILTIN( __builtin_debugtrap ) && !defined( MCLO_COMPILER_GCC_COMPATIBLE )
#include <csignal>
#endif

namespace mclo
{
	/// @brief Triggers a debugger breakpoint at the call site.
	MCLO_FORCE_INLINE void breakpoint() noexcept
	{
#if MCLO_HAS_BUILTIN( __builtin_debugtrap )
		__builtin_debugtrap();
#elif defined( MCLO_COMPILER_MSVC )
		__debugbreak();
#elif defined( MCLO_COMPILER_GCC_COMPATIBLE )
#if defined( MCLO_ARCH_X86 )
		__asm__ __volatile__( "int3" );
#elif defined( MCLO_ARCH_ARM )
#if defined( __aarch64__ )
		__asm__ __volatile__( "brk #0x1" );
#else
		__asm__ __volatile__( "bkpt #0" );
#endif
#elif defined( MCLO_ARCH_RISCV )
		__asm__ __volatile__( "ebreak" );
#else
		__builtin_trap();
#endif
#else
		std::raise( SIGTRAP );
#endif
	}

	/// @brief Triggers a debugger breakpoint at the call site only when a debugger is attached.
	MCLO_FORCE_INLINE void breakpoint_if_debugging() noexcept
	{
		if ( is_debugger_present() )
		{
			breakpoint();
		}
	}
}

#endif
