#pragma once

namespace mclo
{
	/// @brief Value that is always @c false, dependent on template parameters for delayed instantiation.
	/// @details Use in @c static_asserts inside uninstantiated branches instead of @c static_assert(false).
	/// @tparam Ts Dependent types used to delay evaluation until template instantiation.
	/// @note Not needed in C++23 onwards (P2593R1).
	template <typename... Ts>
	constexpr bool always_false = false;
}
