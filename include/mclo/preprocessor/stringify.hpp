#pragma once

#define MCLO_DETAIL_STRINGIFY( ... ) #__VA_ARGS__

/// @brief Expands the given tokens and converts the result into a string literal.
/// @details The indirection through @c MCLO_DETAIL_STRINGIFY ensures arguments are fully macro expanded before the
/// @c # stringization operator is applied, unlike using @c # directly which would stringize unexpanded tokens.
/// Variadic so expressions containing commas (such as template argument lists) are accepted directly.
/// @param ... The tokens to expand and stringify.
#define MCLO_STRINGIFY( ... ) MCLO_DETAIL_STRINGIFY( __VA_ARGS__ )
