#include "mclo/threading/mutex.hpp"

#ifdef MCLO_OS_WINDOWS
#include "mclo/platform/windows_wrapper.hpp"

#ifdef _MSC_VER
#define MCLO_DETAIL_ACQUIRES_LOCK( X ) _Acquires_lock_( X )
#define MCLO_DETAIL_TRY_ACQUIRES_LOCK( X ) _When_( return != 0, _Acquires_lock_( X ) )
#define MCLO_DETAIL_RELEASES_LOCK( X ) _Releases_lock_( X )
#else
#define MCLO_DETAIL_ACQUIRES_LOCK( X )
#define MCLO_DETAIL_TRY_ACQUIRES_LOCK( X )
#define MCLO_DETAIL_RELEASES_LOCK( X )
#endif

namespace
{
	[[nodiscard]] PSRWLOCK to_native_lock( std::byte* const buffer ) noexcept
	{
		return reinterpret_cast<PSRWLOCK>( buffer );
	}
}

namespace mclo
{
	static_assert( sizeof( SRWLOCK ) == sizeof( mclo::mutex ), "SRWLOCK size mismatch" );
	static_assert( alignof( SRWLOCK ) == alignof( mclo::mutex ), "SRWLOCK alignment mismatch" );

	MCLO_DETAIL_ACQUIRES_LOCK( m_buffer ) void mutex::lock()
	{
		AcquireSRWLockExclusive( to_native_lock( m_buffer ) );
	}

	MCLO_DETAIL_TRY_ACQUIRES_LOCK( m_buffer ) bool mutex::try_lock() noexcept
	{
		return TryAcquireSRWLockExclusive( to_native_lock( m_buffer ) ) != 0;
	}

	MCLO_DETAIL_RELEASES_LOCK( m_buffer ) void mutex::unlock() noexcept
	{
		ReleaseSRWLockExclusive( to_native_lock( m_buffer ) );
	}
}

#undef MCLO_DETAIL_ACQUIRES_LOCK
#undef MCLO_DETAIL_TRY_ACQUIRES_LOCK
#undef MCLO_DETAIL_RELEASES_LOCK
#endif
