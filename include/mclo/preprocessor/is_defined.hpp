#pragma once

#include "mclo/preprocessor/expand.hpp"

#define MCLO_DETAIL_ARG_PLACEHOLDER_ 0,
#define MCLO_DETAIL_ARG_PLACEHOLDER_1 0,
#define MCLO_DETAIL_TAKE_SECOND_ARG( IGNORE, VALUE, ... ) VALUE
#define MCLO_DETAIL_IS_DEFINED_IMPL( ARG1_OR_JUNK ) MCLO_EXPAND( MCLO_DETAIL_TAKE_SECOND_ARG( ARG1_OR_JUNK 1, 0, 0 ) )
#define MCLO_DETAIL_IS_DEFINED( X ) MCLO_DETAIL_IS_DEFINED_IMPL( MCLO_DETAIL_ARG_PLACEHOLDER_##X )

/// @brief Expands to @c 1 if the macro @p X is defined to nothing or to @c 1, otherwise @c 0.
/// @details Implements the classic "config macro" detection trick: a macro @c X defined as empty or @c 1 causes the
/// internal @c MCLO_DETAIL_ARG_PLACEHOLDER_##X token to expand and inject an extra argument, shifting the selected
/// argument from @c 0 to @c 1. Pair with @ref MCLO_IF to conditionally enable code based on a feature flag macro.
/// @param X The macro name to test for definition.
#define MCLO_IS_DEFINED( X ) MCLO_DETAIL_IS_DEFINED( X )
