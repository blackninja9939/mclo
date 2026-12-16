#pragma once

#include <version>

#if defined( __cpp_lib_debugging ) && __cpp_lib_debugging >= 202311L

#include <debugging>

namespace mclo
{
	/// @brief Checks whether a debugger is currently attached to the process.
	using std::is_debugger_present;
}

#else

namespace mclo
{
	/// @brief Checks whether a debugger is currently attached.
	/// @details A polyfill for C++26 @c std::is_debugger_present, used when the standard library does not provide it.
	/// On Linux and Android, this checks the calling thread because tracing is per-thread.
	/// @return @c true if a debugger is attached, @c false otherwise.
	[[nodiscard]] bool is_debugger_present() noexcept;
}

#endif
