#pragma once

namespace mclo
{
	/// @brief @c true if @p T is an exact specialization of the class template @p Template.
	/// @tparam T The type to inspect.
	/// @tparam Template The class template to test against.
	/// @note Does not strip cv-qualifiers or references; use @c std::remove_cvref_t<T> if needed. Only matches
	/// templates whose parameters are all type parameters.
	template <typename T, template <typename...> typename Template>
	constexpr bool is_specialization_of_v = false;

	template <template <typename...> typename Template, typename... Args>
	constexpr bool is_specialization_of_v<Template<Args...>, Template> = true;

	/// @brief Requires that @p T is an exact specialization of @p Template.
	/// @tparam T The type to inspect.
	/// @tparam Template The class template to test against.
	/// @note Does not strip cv-qualifiers or references; use @c std::remove_cvref_t<T> if needed. Only matches
	/// templates whose parameters are all type parameters.
	template <typename T, template <typename...> typename Template>
	concept specialization_of = is_specialization_of_v<T, Template>;
}
