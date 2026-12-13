#pragma once

#include <concepts>

namespace mclo
{
	/// @brief Requires that @p T is the exact same type as at least one type in @p Ts.
	/// @tparam T The type to test.
	/// @tparam Ts Candidate types to compare @p T against.
	template <typename T, typename... Ts>
	concept any_of_type = ( std::same_as<T, Ts> || ... );
}
