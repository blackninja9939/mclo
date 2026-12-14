#include "mclo/threading/thread_local_key.hpp"

#include "mclo/debug/assert.hpp"
#include "mclo/platform/os_detection.hpp"

#include <new>

#ifdef MCLO_OS_WINDOWS
#include "mclo/platform/windows_wrapper.hpp"

namespace mclo
{
	static_assert(
		sizeof( thread_local_key::native_handle_type ) == sizeof( DWORD ),
		"DWORD is not std::uint32_t size is not the correct size"
	);

	thread_local_key::thread_local_key()
		: m_key( TlsAlloc() )
	{
		if ( m_key == TLS_OUT_OF_INDEXES )
		{
			throw std::bad_alloc();
		}
	}

	thread_local_key::~thread_local_key()
	{
		[[maybe_unused]] const BOOL result = TlsFree( m_key );
		MCLO_DEBUG_ASSERT( result != 0, "Failed to free thread local key" );
	}

	void thread_local_key::set( void* value )
	{
		if ( TlsSetValue( m_key, value ) == 0 )
		{
			MCLO_DEBUG_ASSERT( GetLastError() != ERROR_INVALID_PARAMETER, "Invalid thread local key" );
			throw std::bad_alloc();
		}
	}

	void* thread_local_key::get() const noexcept
	{
		return TlsGetValue( m_key );
	}
}
#else
#include <cerrno>

namespace mclo
{
	thread_local_key::thread_local_key()
	{
		if ( pthread_key_create( &m_key, nullptr ) != 0 )
		{
			throw std::bad_alloc();
		}
	}

	thread_local_key::~thread_local_key()
	{
		[[maybe_unused]] const int result = pthread_key_delete( m_key );
		MCLO_DEBUG_ASSERT( result == 0, "Failed to delete thread local key" );
	}

	void thread_local_key::set( void* value )
	{
		const int result = pthread_setspecific( m_key, value );
		if ( result != 0 )
		{
			MCLO_DEBUG_ASSERT( result != EINVAL, "Invalid thread local key" );
			throw std::bad_alloc();
		}
	}

	void* thread_local_key::get() const noexcept
	{
		return pthread_getspecific( m_key );
	}
}
#endif
