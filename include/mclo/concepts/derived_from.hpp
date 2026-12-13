#pragma once

#include <type_traits>

namespace mclo
{
	namespace detail
	{
		template <template <typename...> typename Template, typename... Args>
		void derived_from_specialization( const volatile Template<Args...>* );
	}

	/// @brief Requires that @p T is publicly and unambiguously derived from (or is itself) a specialization of @p
	/// Template.
	/// @details Matches @c std::derived_from semantics: rejects reference and non-class types, handles cv-qualified
	/// class types, and rejects private or ambiguous base specializations.
	/// @tparam T The type to test.
	/// @tparam Template The class template to test derivation from.
	/// @note Only matches templates whose parameters are all type parameters.
	template <typename T, template <typename...> typename Template>
	concept derived_from_specialization = std::is_class_v<T>
		&& requires( const volatile T* object ) { detail::derived_from_specialization<Template>( object ); };
}
