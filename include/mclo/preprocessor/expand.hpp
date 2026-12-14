#pragma once

/// @brief Expands to its arguments, triggering an extra rescan.
/// @details Primarily used to work around MSVC's non-conforming handling of @c __VA_ARGS__, where wrapping a macro
/// invocation in @ref MCLO_EXPAND forces the variadic arguments to be expanded before being passed on. Variadic so
/// comma-separated token sequences are preserved.
/// @param ... The tokens to expand.
#define MCLO_EXPAND( ... ) __VA_ARGS__
