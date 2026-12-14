#include "mclo/platform/shared_library.hpp"

#include "mclo/platform/os_detection.hpp"

#include <utility>

#ifdef MCLO_OS_WINDOWS
#include "mclo/platform/windows_wrapper.hpp"
#else
#include <cerrno>
#include <dlfcn.h>
#endif

namespace
{
	[[nodiscard]] mclo::expected<mclo::shared_library::native_handle_type, std::error_code> platform_load(
		const std::filesystem::path& module_path, [[maybe_unused]] const mclo::shared_library_load_flags flags
	) noexcept
	{
#ifdef MCLO_OS_WINDOWS
		const HMODULE module = ::LoadLibraryW( module_path.c_str() );
		if ( module == nullptr )
		{
			return mclo::unexpected( mclo::last_error_code() );
		}
		return static_cast<mclo::shared_library::native_handle_type>( module );
#else
		int mode = flags.contains( mclo::shared_library_load_flag::lazy ) ? RTLD_LAZY : RTLD_NOW;
		mode |= flags.contains( mclo::shared_library_load_flag::global ) ? RTLD_GLOBAL : RTLD_LOCAL;

		errno = 0;
		void* const module = ::dlopen( module_path.c_str(), mode );
		if ( module == nullptr )
		{
			const int err = errno;
			return mclo::unexpected(
				err != 0 ? std::error_code( err, std::generic_category() )
						 : std::make_error_code( std::errc::no_such_file_or_directory )
			);
		}
		return module;
#endif
	}

	void platform_unload( const mclo::shared_library::native_handle_type handle ) noexcept
	{
		if ( handle == nullptr )
		{
			return;
		}
#ifdef MCLO_OS_WINDOWS
		::FreeLibrary( static_cast<HMODULE>( handle ) );
#else
		::dlclose( handle );
#endif
	}

	[[nodiscard]] mclo::expected<void*, std::error_code> platform_get_symbol(
		const mclo::shared_library::native_handle_type handle, const char* const name
	) noexcept
	{
#ifdef MCLO_OS_WINDOWS
		void* const symbol = reinterpret_cast<void*>( ::GetProcAddress( static_cast<HMODULE>( handle ), name ) );
		if ( symbol == nullptr )
		{
			return mclo::unexpected( mclo::last_error_code() );
		}
		return symbol;
#else
		( void )::dlerror();
		void* const symbol = ::dlsym( handle, name );
		if ( symbol == nullptr && ::dlerror() != nullptr )
		{
			return mclo::unexpected( std::make_error_code( std::errc::invalid_argument ) );
		}
		return symbol;
#endif
	}
}

namespace mclo
{
	struct shared_library::impl
	{
		impl( const native_handle_type handle, std::filesystem::path module_path ) noexcept
			: m_handle( handle )
			, m_path( std::move( module_path ) )
		{
		}

		~impl()
		{
			platform_unload( m_handle );
		}

		impl( const impl& ) = delete;
		impl& operator=( const impl& ) = delete;

		native_handle_type m_handle = nullptr;
		std::filesystem::path m_path;
	};

	shared_library::shared_library( const std::filesystem::path& path, const shared_library_load_flags flags )
	{
		const expected<void, std::error_code> result = load( path, flags );
		if ( !result )
		{
			throw std::system_error( result.error(), path.string() );
		}
	}

	expected<void, std::error_code> shared_library::load(
		const std::filesystem::path& path, const shared_library_load_flags flags
	)
	{
		const expected<native_handle_type, std::error_code> loaded = platform_load( path, flags );
		if ( !loaded )
		{
			return mclo::unexpected( loaded.error() );
		}

		try
		{
			m_impl = std::make_shared<impl>( *loaded, path );
		}
		catch ( ... )
		{
			platform_unload( *loaded );
			throw;
		}
		return {};
	}

	void shared_library::unload() noexcept
	{
		m_impl.reset();
	}

	expected<void*, std::error_code> shared_library::get_symbol( const char* const name ) const noexcept
	{
		if ( !m_impl || !name )
		{
			return mclo::unexpected( std::make_error_code( std::errc::invalid_argument ) );
		}

		return platform_get_symbol( m_impl->m_handle, name );
	}

	bool shared_library::has( const char* const name ) const noexcept
	{
		return get_symbol( name ).has_value();
	}

	bool shared_library::is_loaded() const noexcept
	{
		return static_cast<bool>( m_impl );
	}

	shared_library::native_handle_type shared_library::native_handle() const noexcept
	{
		return m_impl ? m_impl->m_handle : nullptr;
	}

	const std::filesystem::path& shared_library::path() const noexcept
	{
		if ( !m_impl )
		{
			static const std::filesystem::path empty_path;
			return empty_path;
		}
		return m_impl->m_path;
	}
}
