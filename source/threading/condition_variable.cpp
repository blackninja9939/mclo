#include "mclo/threading/condition_variable.hpp"

#ifdef MCLO_OS_WINDOWS
#include "mclo/platform/windows_wrapper.hpp"

#include <cstdlib>
#include <type_traits>

namespace
{
	[[nodiscard]] PCONDITION_VARIABLE to_native_cond_var( std::byte* const buffer ) noexcept
	{
		return reinterpret_cast<PCONDITION_VARIABLE>( buffer );
	}

	[[nodiscard]] PSRWLOCK to_native_lock( std::byte* const buffer ) noexcept
	{
		return reinterpret_cast<PSRWLOCK>( buffer );
	}
}

namespace mclo
{
	static_assert(
		sizeof( CONDITION_VARIABLE ) == sizeof( mclo::condition_variable ), "CONDITION_VARIABLE size mismatch"
	);
	static_assert(
		alignof( CONDITION_VARIABLE ) == alignof( mclo::condition_variable ), "CONDITION_VARIABLE alignment mismatch"
	);

	void condition_variable::notify_one() noexcept
	{
		WakeConditionVariable( to_native_cond_var( m_buffer ) );
	}

	void condition_variable::notify_all() noexcept
	{
		WakeAllConditionVariable( to_native_cond_var( m_buffer ) );
	}

	void condition_variable::wait( std::unique_lock<mclo::mutex>& lock )
	{
		MCLO_DEBUG_ASSERT( lock.owns_lock(), "lock must be held" );
		if ( !wait_for_ms( lock, INFINITE ) )
		{
			std::abort();
		}
	}

	bool condition_variable::wait_for_ms( std::unique_lock<mclo::mutex>& lock, unsigned long ms )
	{
		static_assert( std::is_same_v<unsigned long, DWORD>, "DWORD must be the same as unsigned long" );
		if ( SleepConditionVariableSRW(
				 to_native_cond_var( m_buffer ), to_native_lock( lock.mutex()->m_buffer ), ms, 0
			 )
			 != 0 )
		{
			return true;
		}
		MCLO_DEBUG_ASSERT(
			ms == INFINITE || GetLastError() == ERROR_TIMEOUT,
			"SleepConditionVariableSRW failed with unexpected error",
			last_error_code()
		);
		return false;
	}
}
#endif
