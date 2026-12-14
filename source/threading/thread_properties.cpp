#include "mclo/threading/thread_properties.hpp"

#include "mclo/enum/enum_size.hpp"
#include "mclo/platform/os_detection.hpp"
#include "mclo/utility/to_underlying.hpp"

template <>
constexpr mclo::thread_priority mclo::enum_size<mclo::thread_priority> =
	static_cast<mclo::thread_priority>( mclo::to_underlying( mclo::thread_priority::high ) + 1 );

#ifdef MCLO_OS_WINDOWS

#include <limits>
#include <string>

#include "mclo/platform/windows_wrapper.hpp"

#include "mclo/debug/assert.hpp"
#include "mclo/enum/enum_map.hpp"
#include "mclo/string/wide_convert.hpp"

namespace
{
	std::thread::native_handle_type get_current_thread_handle_platform()
	{
		return GetCurrentThread();
	}

	void set_thread_name_platform( std::thread::native_handle_type thread, const std::string_view name )
	{
		const std::wstring wide = mclo::to_wstring( name );
		[[maybe_unused]] const HRESULT name_result =
			SetThreadDescription( static_cast<HANDLE>( thread ), wide.c_str() );
		MCLO_DEBUG_ASSERT( SUCCEEDED( name_result ), "Failed to set thread name" );
	}

	void set_thread_priority_platform( std::thread::native_handle_type thread, const mclo::thread_priority priority )
	{
		static constexpr mclo::enum_map<mclo::thread_priority, int> prio_map{
			THREAD_PRIORITY_LOWEST,
			THREAD_PRIORITY_BELOW_NORMAL,
			THREAD_PRIORITY_NORMAL,
			THREAD_PRIORITY_ABOVE_NORMAL,
			THREAD_PRIORITY_HIGHEST,
		};
		[[maybe_unused]] const BOOL result = SetThreadPriority( static_cast<HANDLE>( thread ), prio_map[ priority ] );
		MCLO_DEBUG_ASSERT( result != 0, "Failed to set thread priority" );
	}

	void set_thread_affinity_platform( std::thread::native_handle_type thread, const std::uint64_t affinity )
	{
		// SetThreadAffinityMask returns the thread's previous affinity mask on success, or zero on failure.
		[[maybe_unused]] const DWORD_PTR result =
			SetThreadAffinityMask( static_cast<HANDLE>( thread ), static_cast<DWORD_PTR>( affinity ) );
		MCLO_DEBUG_ASSERT( result != 0, "Failed to set thread affinity", mclo::last_error_code() );
	}
}

#elif defined( MCLO_OS_LINUX )

#include <algorithm>
#include <cstring>
#include <pthread.h>
#include <sched.h>

#include "mclo/debug/assert.hpp"
#include "mclo/enum/enum_map.hpp"

namespace
{
	std::thread::native_handle_type get_current_thread_handle_platform()
	{
		return pthread_self();
	}

	void set_thread_name_platform( std::thread::native_handle_type thread, const std::string_view name )
	{
		char truncated[ 16 ]{};
		if ( !name.empty() )
		{
			std::memcpy( truncated, name.data(), std::min<std::size_t>( name.size(), sizeof( truncated ) - 1 ) );
		}
		[[maybe_unused]] const int result = pthread_setname_np( thread, truncated );
		MCLO_DEBUG_ASSERT( result == 0, "Failed to set thread name" );
	}

	void set_thread_priority_platform( std::thread::native_handle_type thread, const mclo::thread_priority priority )
	{
		sched_param sch{};
		int policy = 0;
		if ( pthread_getschedparam( thread, &policy, &sch ) != 0 )
		{
			return;
		}

		const int min_prio = sched_get_priority_min( policy );
		const int max_prio = sched_get_priority_max( policy );
		if ( min_prio < 0 || max_prio < 0 || min_prio >= max_prio )
		{
			// Standard SCHED_OTHER threads only permit sched_priority == 0; calling pthread_setschedparam with a
			// non-zero priority would fail with EINVAL.
			return;
		}

		const int span = max_prio - min_prio;
		const int step = static_cast<int>( mclo::to_underlying( priority ) );
		static constexpr int max_step = static_cast<int>( mclo::to_underlying( mclo::thread_priority::high ) );
		sch.sched_priority = min_prio + ( span * step ) / max_step;
		[[maybe_unused]] const int result = pthread_setschedparam( thread, policy, &sch );
		MCLO_DEBUG_ASSERT( result == 0, "Failed to set thread priority" );
	}

	void set_thread_affinity_platform( std::thread::native_handle_type thread, const std::uint64_t affinity )
	{
		cpu_set_t cpu_set;
		CPU_ZERO( &cpu_set );
		for ( std::uint64_t cpu = 0; cpu < 64; ++cpu )
		{
			if ( affinity & ( std::uint64_t{ 1 } << cpu ) )
			{
				CPU_SET( cpu, &cpu_set );
			}
		}
		[[maybe_unused]] const int result = pthread_setaffinity_np( thread, sizeof( cpu_set ), &cpu_set );
		MCLO_DEBUG_ASSERT( result == 0, "Failed to set thread affinity" );
	}
}

#else

namespace
{
	std::thread::native_handle_type get_current_thread_handle_platform()
	{
		return {};
	}

	void set_thread_name_platform( std::thread::native_handle_type, const std::string_view )
	{
	}

	void set_thread_priority_platform( std::thread::native_handle_type, const mclo::thread_priority )
	{
	}

	void set_thread_affinity_platform( std::thread::native_handle_type, const std::uint64_t )
	{
	}
}

#endif

void mclo::set_thread_name( std::thread::native_handle_type handle, const std::string_view name )
{
	set_thread_name_platform( handle, name );
}

void mclo::set_current_thread_name( const std::string_view name )
{
	set_thread_name( get_current_thread_handle_platform(), name );
}

void mclo::set_thread_priority( std::thread::native_handle_type handle, const thread_priority priority )
{
	set_thread_priority_platform( handle, priority );
}

void mclo::set_current_thread_priority( const thread_priority priority )
{
	set_thread_priority( get_current_thread_handle_platform(), priority );
}

void mclo::set_thread_affinity( std::thread::native_handle_type handle, const std::uint64_t affinity )
{
	set_thread_affinity_platform( handle, affinity );
}

void mclo::set_current_thread_affinity( const std::uint64_t affinity )
{
	set_thread_affinity( get_current_thread_handle_platform(), affinity );
}
