#include "mclo/memory/virtual_memory.hpp"

#include "mclo/debug/assert.hpp"
#include "mclo/memory/page_size.hpp"
#include "mclo/numeric/align.hpp"
#include "mclo/platform/os_detection.hpp"
#include "mclo/utility/try.hpp"

#include <limits>

#ifdef MCLO_OS_WINDOWS
#include "mclo/platform/windows_wrapper.hpp"
#else
#include <cerrno>
#include <sys/mman.h>
#endif

namespace
{
#ifdef MCLO_OS_WINDOWS
	[[nodiscard]] DWORD to_native_protection( const mclo::virtual_memory_protection protection ) noexcept
	{
		switch ( protection )
		{
			case mclo::virtual_memory_protection::none:
				return PAGE_NOACCESS;
			case mclo::virtual_memory_protection::read:
				return PAGE_READONLY;
			case mclo::virtual_memory_protection::read_write:
				return PAGE_READWRITE;
			case mclo::virtual_memory_protection::execute:
				return PAGE_EXECUTE;
			case mclo::virtual_memory_protection::read_execute:
				return PAGE_EXECUTE_READ;
			case mclo::virtual_memory_protection::read_write_execute:
				return PAGE_EXECUTE_READWRITE;
		}
		MCLO_UNREACHABLE( "Invalid virtual_memory_protection enumerator" );
	}
#else
	[[nodiscard]] int to_native_protection( const mclo::virtual_memory_protection protection ) noexcept
	{
		switch ( protection )
		{
			case mclo::virtual_memory_protection::none:
				return PROT_NONE;
			case mclo::virtual_memory_protection::read:
				return PROT_READ;
			case mclo::virtual_memory_protection::read_write:
				return PROT_READ | PROT_WRITE;
			case mclo::virtual_memory_protection::execute:
				return PROT_EXEC;
			case mclo::virtual_memory_protection::read_execute:
				return PROT_READ | PROT_EXEC;
			case mclo::virtual_memory_protection::read_write_execute:
				return PROT_READ | PROT_WRITE | PROT_EXEC;
		}
		MCLO_UNREACHABLE( "Invalid virtual_memory_protection enumerator" );
	}

	constexpr int posix_anon_flag =
#ifdef MAP_ANONYMOUS
		MAP_ANONYMOUS;
#else
		MAP_ANON;
#endif

	constexpr int posix_noreserve_flag =
#ifdef MAP_NORESERVE
		MAP_NORESERVE;
#else
		0;
#endif

	[[nodiscard]] std::error_code last_posix_error() noexcept
	{
		return std::error_code( errno, std::generic_category() );
	}
#endif

	[[nodiscard]] mclo::expected<std::size_t, std::error_code> round_up_to_page_size( const std::size_t size ) noexcept
	{
		if ( size == 0 )
		{
			return mclo::unexpected( std::make_error_code( std::errc::invalid_argument ) );
		}

		const std::size_t ps = mclo::page_size();
		if ( ps == 0 )
		{
			return mclo::unexpected( std::make_error_code( std::errc::operation_not_supported ) );
		}

		if ( size > std::numeric_limits<std::size_t>::max() - ( ps - 1 ) )
		{
			return mclo::unexpected( std::make_error_code( std::errc::not_enough_memory ) );
		}

		return mclo::align_up( size, ps );
	}

	[[nodiscard]] mclo::expected<std::byte*, std::error_code> validate_subrange(
		std::byte* const data, const std::size_t region_size, const std::size_t offset, const std::size_t size
	) noexcept
	{
		if ( !data || size == 0 || offset > region_size || size > region_size - offset )
		{
			return mclo::unexpected( std::make_error_code( std::errc::invalid_argument ) );
		}

		const std::size_t ps = mclo::page_size();
		if ( ps == 0 || !mclo::is_aligned( offset, ps ) || !mclo::is_aligned( size, ps ) )
		{
			return mclo::unexpected( std::make_error_code( std::errc::invalid_argument ) );
		}

		return data + offset;
	}
}

namespace mclo
{
	expected<virtual_memory_region, std::error_code> virtual_memory_reserve( const std::size_t size ) noexcept
	{
		MCLO_TRY( const std::size_t rounded_size, round_up_to_page_size( size ) );

#ifdef MCLO_OS_WINDOWS
		void* const ptr = ::VirtualAlloc( nullptr, rounded_size, MEM_RESERVE, PAGE_NOACCESS );
		if ( !ptr )
		{
			return unexpected( last_error_code() );
		}
#else
		void* const ptr =
			::mmap( nullptr, rounded_size, PROT_NONE, MAP_PRIVATE | posix_anon_flag | posix_noreserve_flag, -1, 0 );
		if ( ptr == MAP_FAILED )
		{
			return unexpected( last_posix_error() );
		}
#endif

		return virtual_memory_region( static_cast<std::byte*>( ptr ), rounded_size );
	}

	expected<virtual_memory_region, std::error_code> virtual_memory_allocate(
		const std::size_t size, const virtual_memory_protection protection
	) noexcept
	{
		MCLO_TRY( const std::size_t rounded_size, round_up_to_page_size( size ) );

#ifdef MCLO_OS_WINDOWS
		void* const ptr =
			::VirtualAlloc( nullptr, rounded_size, MEM_RESERVE | MEM_COMMIT, to_native_protection( protection ) );
		if ( !ptr )
		{
			return unexpected( last_error_code() );
		}
#else
		void* const ptr =
			::mmap( nullptr, rounded_size, to_native_protection( protection ), MAP_PRIVATE | posix_anon_flag, -1, 0 );
		if ( ptr == MAP_FAILED )
		{
			return unexpected( last_posix_error() );
		}
#endif

		return virtual_memory_region( static_cast<std::byte*>( ptr ), rounded_size );
	}

	expected<span<std::byte>, std::error_code> virtual_memory_region::commit(
		const std::size_t offset, const std::size_t size, const virtual_memory_protection protection
	) noexcept
	{
		MCLO_TRY( std::byte* const target, validate_subrange( m_data, m_size, offset, size ) );

#ifdef MCLO_OS_WINDOWS
		if ( !::VirtualAlloc( target, size, MEM_COMMIT, to_native_protection( protection ) ) )
		{
			return unexpected( last_error_code() );
		}
#else
		if ( ::mprotect( target, size, to_native_protection( protection ) ) != 0 )
		{
			return unexpected( last_posix_error() );
		}
#endif

		return span<std::byte>( target, size );
	}

	expected<void, std::error_code> virtual_memory_region::decommit(
		const std::size_t offset, const std::size_t size
	) noexcept
	{
		MCLO_TRY( std::byte* const target, validate_subrange( m_data, m_size, offset, size ) );

#ifdef MCLO_OS_WINDOWS
		if ( ::VirtualFree( target, size, MEM_DECOMMIT ) == 0 )
		{
			return unexpected( last_error_code() );
		}
#elif defined( MCLO_OS_LINUX ) || defined( MCLO_OS_ANDROID )
		// Discard first so a rejected MADV_DONTNEED (e.g. locked pages) leaves access intact.
		if ( ::madvise( target, size, MADV_DONTNEED ) != 0 )
		{
			return unexpected( last_posix_error() );
		}
		if ( ::mprotect( target, size, PROT_NONE ) != 0 )
		{
			return unexpected( last_posix_error() );
		}
#else
		// Replace the sub-range with a fresh PROT_NONE anonymous mapping so macOS/BSD immediately releases
		// physical pages and guarantees zero-fill on recommit, matching Windows MEM_DECOMMIT and Linux MADV_DONTNEED.
		void* const result =
			::mmap( target, size, PROT_NONE, MAP_PRIVATE | posix_anon_flag | posix_noreserve_flag | MAP_FIXED, -1, 0 );
		if ( result == MAP_FAILED )
		{
			return unexpected( last_posix_error() );
		}
#endif

		return {};
	}

	expected<span<std::byte>, std::error_code> virtual_memory_region::protect(
		const std::size_t offset, const std::size_t size, const virtual_memory_protection protection
	) noexcept
	{
		MCLO_TRY( std::byte* const target, validate_subrange( m_data, m_size, offset, size ) );
#ifdef MCLO_OS_WINDOWS
		DWORD old_protect = 0;
		if ( ::VirtualProtect( target, size, to_native_protection( protection ), &old_protect ) == 0 )
		{
			return unexpected( last_error_code() );
		}
#else
		if ( ::mprotect( target, size, to_native_protection( protection ) ) != 0 )
		{
			return unexpected( last_posix_error() );
		}
#endif

		return span<std::byte>( target, size );
	}

	void virtual_memory_region::release() noexcept
	{
		if ( !m_data )
		{
			return;
		}

#ifdef MCLO_OS_WINDOWS
		[[maybe_unused]] const BOOL ok = ::VirtualFree( m_data, 0, MEM_RELEASE );
		MCLO_ASSERT( ok != 0, "VirtualFree(MEM_RELEASE) failed" );
#else
		[[maybe_unused]] const int rc = ::munmap( m_data, m_size );
		MCLO_ASSERT( rc == 0, "munmap failed" );
#endif

		m_data = nullptr;
		m_size = 0;
	}
}
