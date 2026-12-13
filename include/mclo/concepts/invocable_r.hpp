#pragma once

#include <concepts>
#include <type_traits>

namespace mclo
{
	/// @brief Requires that @p F is invocable with @p Args... and its result is convertible to @p R.
	/// @details Matches @c std::is_invocable_r semantics (discarding any return value when @p R is cv @c void and
	/// supporting guaranteed copy elision) while subsuming @c std::invocable<F, Args...>.
	/// @tparam R The required return type (or cv @c void to ignore the return value).
	/// @tparam F The invocable type.
	/// @tparam Args Argument types passed to @p F.
	template <typename R, typename F, typename... Args>
	concept invocable_r = std::invocable<F, Args...> && std::is_invocable_r_v<R, F, Args...>;
}
