#pragma once

#include <concepts>

namespace mclo
{
	/// @brief Requires that @p T is an arithmetic (integral or floating-point) type.
	/// @details Defined as @c std::integral<T> || @c std::floating_point<T> so standard integral and floating-point
	/// concepts subsume @c arithmetic during overload resolution.
	/// @tparam T The type to test.
	template <typename T>
	concept arithmetic = std::integral<T> || std::floating_point<T>;
}
