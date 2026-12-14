#pragma once

namespace mclo
{
	/// @brief Base hook class that enables a derived type to participate in an @ref intrusive_forward_list or
	/// @ref atomic_intrusive_forward_list.
	/// @details Copying a hooked object leaves its list linkage untouched (the copy is unlinked, and copy-assigning
	/// does not disturb the target's existing membership).
	/// @tparam Tag Optional tag type allowing a single class to derive from multiple independent hooks.
	template <typename Tag = void>
	class intrusive_forward_list_hook
	{
	public:
		template <typename, typename>
		friend class intrusive_forward_list;

		template <typename, typename>
		friend class atomic_intrusive_forward_list;

		template <typename, typename>
		friend class intrusive_forward_list_iterator;

		constexpr intrusive_forward_list_hook() noexcept = default;

		constexpr intrusive_forward_list_hook( const intrusive_forward_list_hook& ) noexcept
		{
		}

		constexpr intrusive_forward_list_hook& operator=( const intrusive_forward_list_hook& ) noexcept
		{
			return *this;
		}

		constexpr intrusive_forward_list_hook( intrusive_forward_list_hook&& ) noexcept
		{
		}

		constexpr intrusive_forward_list_hook& operator=( intrusive_forward_list_hook&& ) noexcept
		{
			return *this;
		}

	private:
		intrusive_forward_list_hook* m_next = nullptr;
	};
}
