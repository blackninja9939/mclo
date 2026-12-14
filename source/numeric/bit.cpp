#include "mclo/numeric/bit.hpp"

#include "mclo/platform/arch_detection.hpp"
#include "mclo/platform/compiler_detection.hpp"

#ifdef MCLO_ARCH_X86

#ifdef MCLO_COMPILER_MSVC
#include <intrin.h>
#else
#include <cpuid.h>
#endif

namespace
{
	[[nodiscard]] bool query_bmi2() noexcept
	{
#ifdef MCLO_COMPILER_MSVC
		int regs[ 4 ]{};
		__cpuid( regs, 0 );
		if ( regs[ 0 ] < 7 )
		{
			return false;
		}
		__cpuidex( regs, 7, 0 );
		return ( regs[ 1 ] & ( 1 << 8 ) ) != 0; // EBX bit 8
#else
		unsigned eax = 0, ebx = 0, ecx = 0, edx = 0;
		if ( __get_cpuid_count( 7, 0, &eax, &ebx, &ecx, &edx ) )
		{
			return ( ebx & ( 1u << 8 ) ) != 0;
		}
		return false;
#endif
	}
}

bool mclo::detail::has_bmi2() noexcept
{
	static const bool supported = query_bmi2();
	return supported;
}

#endif
