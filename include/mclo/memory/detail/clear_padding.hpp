#pragma once

#include "mclo/platform/builtins.hpp"

#include <memory>

#if MCLO_HAS_BUILTIN( __builtin_clear_padding ) || MCLO_MSVC_OR_HAS_BUILTIN( __builtin_zero_non_value_bits )
#define MCLO_DETAIL_HAS_CLEAR_PADDING 1
#else
#define MCLO_DETAIL_HAS_CLEAR_PADDING 0
#endif

namespace mclo::detail
{
	template <typename T>
	void clear_padding( [[maybe_unused]] T& value ) noexcept
	{
#if MCLO_HAS_BUILTIN( __builtin_clear_padding )
		__builtin_clear_padding( std::addressof( value ) );
#elif MCLO_MSVC_OR_HAS_BUILTIN( __builtin_zero_non_value_bits )
		__builtin_zero_non_value_bits( std::addressof( value ) );
#endif
	}
}
