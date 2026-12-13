#pragma once

#include <concepts>
#include <ranges>

namespace mclo
{
	/// @brief Requires that @p Rng is an input range whose reference type is convertible to @p T.
	/// @details Mirrors the C++23 exposition-only @c container-compatible-range concept.
	/// @tparam Rng The range type to test.
	/// @tparam T The target element type.
	template <typename Rng, typename T>
	concept container_compatible_range =
		std::ranges::input_range<Rng> && std::convertible_to<std::ranges::range_reference_t<Rng>, T>;
}
