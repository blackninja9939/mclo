#pragma once

namespace mclo
{
	/// @brief Capability token that restricts access to a member function exclusively to @p T.
	/// @details Only @p T can construct a @c pass_key<T>. Taking a @c pass_key<T> parameter grants @p T selective
	/// access to a specific function without exposing all private members via @c friend. Copying and moving are
	/// deleted so recipients cannot forward the capability elsewhere; @p T passes @c pass_key<T>{} directly via
	/// guaranteed copy elision.
	/// @tparam T The sole class permitted to construct this pass key.
	template <typename T>
	class pass_key
	{
		friend T;

		constexpr pass_key() noexcept = default;

	public:
		pass_key( const pass_key& ) = delete;
		pass_key& operator=( const pass_key& ) = delete;
		pass_key( pass_key&& ) = delete;
		pass_key& operator=( pass_key&& ) = delete;
	};
}
