#include "mclo/debug/debugger_present.hpp"

#if !defined( __cpp_lib_debugging ) || __cpp_lib_debugging < 202311L

#include "mclo/platform/os_detection.hpp"

#if defined( MCLO_OS_WINDOWS )

#include "mclo/platform/windows_wrapper.hpp"

bool mclo::is_debugger_present() noexcept
{
	return IsDebuggerPresent() != 0;
}

#elif defined( MCLO_OS_LINUX ) || defined( MCLO_OS_ANDROID )

#include <cstdio>
#include <cstdlib>
#include <cstring>

bool mclo::is_debugger_present() noexcept
{
	std::FILE* const status = std::fopen( "/proc/thread-self/status", "r" );
	if ( !status )
	{
		return false;
	}

	constexpr char prefix[] = "TracerPid:";
	constexpr std::size_t prefix_length = sizeof( prefix ) - 1;
	char line[ 256 ];
	bool attached = false;

	while ( std::fgets( line, sizeof( line ), status ) )
	{
		if ( std::strncmp( line, prefix, prefix_length ) == 0 )
		{
			const long tracer_pid = std::strtol( line + prefix_length, nullptr, 10 );
			attached = tracer_pid != 0;
			break;
		}
	}

	std::fclose( status );
	return attached;
}

#elif defined( MCLO_OS_APPLE )

#include <sys/sysctl.h>
#include <sys/types.h>
#include <unistd.h>

bool mclo::is_debugger_present() noexcept
{
	int mib[ 4 ] = { CTL_KERN, KERN_PROC, KERN_PROC_PID, getpid() };
	struct kinfo_proc info{};
	std::size_t size = sizeof( info );

	if ( sysctl( mib, sizeof( mib ) / sizeof( *mib ), &info, &size, nullptr, 0 ) != 0 )
	{
		return false;
	}

	return ( info.kp_proc.p_flag & P_TRACED ) != 0;
}

#else

bool mclo::is_debugger_present() noexcept
{
	return false;
}

#endif

#endif
