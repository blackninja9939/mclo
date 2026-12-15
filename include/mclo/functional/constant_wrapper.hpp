#pragma once

#include <version>

#ifdef __cpp_lib_constant_wrapper

#include <utility>

namespace mclo
{
	/// @brief Carries a compile-time value in its type.
	using std::constant_wrapper;

	/// @brief A constant wrapper for a compile-time value.
	using std::cw;
}

#else

#include <type_traits>

namespace mclo
{
	/// @brief Carries a compile-time value in its type.
	/// @details Provides the subset of C++26 @c std::constant_wrapper used by @ref function_ref.
	/// @tparam Value The constant to wrap.
	/// @tparam T The type of @p Value.
	template <auto Value, typename T = decltype( Value )>
	struct constant_wrapper
	{
		static_assert( std::is_same_v<T, decltype( Value )> );

		using type = constant_wrapper;
		using value_type = decltype( Value );
		static constexpr decltype( auto ) value = ( Value );

		constexpr operator decltype( value )() const noexcept
		{
			return value;
		}
	};

	/// @brief A constant wrapper for a compile-time value.
	template <auto Value>
	constexpr auto cw = constant_wrapper<Value>{};
}

#endif
