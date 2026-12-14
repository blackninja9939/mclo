#pragma once

namespace mclo::meta
{
	/// @brief A unique, comparable compile-time identifier for a type, usable as a non-type template parameter.
	using type_id_t = const int*;

	namespace detail
	{
		template <typename T>
		struct type_id_holder
		{
			static constexpr int id = 0;
		};
	}

	/// @brief A unique @ref type_id_t identifying the type @p T.
	/// @details Each distinct type yields a distinct value that is stable within a program. Because it is an address
	/// constant it can be used as a non-type template parameter and compared for equality at compile time or runtime.
	/// @tparam T The type to identify.
	template <typename T>
	constexpr type_id_t type_id = &detail::type_id_holder<T>::id;
}
