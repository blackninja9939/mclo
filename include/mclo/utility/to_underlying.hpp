#pragma once

#include <version>

#ifdef __cpp_lib_to_underlying

#include <utility>

namespace mclo
{
	/// @brief Converts an enumeration to its underlying integer type.
	using std::to_underlying;
}

#else

#include <type_traits>

namespace mclo
{
	/// @brief Converts an enumeration to its underlying integer type.
	/// @details Polyfill for C++23 @c std::to_underlying, allowing the value of an enumerator to be obtained as its
	/// underlying type without an explicit and error prone @c static_cast.
	/// @tparam Enum The enumeration type.
	/// @param value The enumeration value to convert.
	/// @return @p value cast to @c std::underlying_type_t<Enum>.
	template <typename Enum>
		requires std::is_enum_v<Enum>
	[[nodiscard]] constexpr std::underlying_type_t<Enum> to_underlying( const Enum value ) noexcept
	{
		return static_cast<std::underlying_type_t<Enum>>( value );
	}
}

#endif
