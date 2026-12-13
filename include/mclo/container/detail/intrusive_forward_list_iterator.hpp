#pragma once

#include "mclo/container/intrusive_forward_list_hook.hpp"

#include <concepts>
#include <iterator>
#include <type_traits>

namespace mclo
{
	template <typename T, typename Tag>
	class intrusive_forward_list;

	/// @brief Forward iterator over an @ref intrusive_forward_list or @ref atomic_intrusive_forward_list.
	/// @tparam T Element type (possibly @c const-qualified), derived from @ref intrusive_forward_list_hook.
	/// @tparam Tag Tag type distinguishing multiple hooks on @p T.
	template <typename T, typename Tag>
	class intrusive_forward_list_iterator
	{
		using hook_type = intrusive_forward_list_hook<Tag>;
		using hook_pointer = std::conditional_t<std::is_const_v<T>, const hook_type*, hook_type*>;
		static_assert( std::derived_from<T, hook_type>, "T must be derived from the intrusive list hook" );
		static_assert( std::is_object_v<T> );

		template <typename, typename>
		friend class intrusive_forward_list_iterator;

		friend class intrusive_forward_list<std::remove_const_t<T>, Tag>;

		template <typename U>
		static constexpr bool same_type = std::same_as<std::remove_const_t<T>, std::remove_const_t<U>>;

	public:
		using value_type = std::remove_const_t<T>;
		using difference_type = std::ptrdiff_t;
		using reference = T&;
		using pointer = T*;
		using iterator_category = std::forward_iterator_tag;
		using iterator_concept = std::forward_iterator_tag;

		constexpr intrusive_forward_list_iterator() noexcept = default;

		explicit constexpr intrusive_forward_list_iterator( const hook_pointer data ) noexcept
			: m_data( data )
		{
		}

		template <typename U>
			requires( same_type<U> && ( std::is_const_v<T> || !std::is_const_v<U> ))
		constexpr intrusive_forward_list_iterator( const intrusive_forward_list_iterator<U, Tag>& other ) noexcept
			: m_data( other.m_data )
		{
		}

		[[nodiscard]] constexpr reference operator*() const noexcept
		{
			return *static_cast<pointer>( m_data );
		}

		[[nodiscard]] constexpr pointer operator->() const noexcept
		{
			return static_cast<pointer>( m_data );
		}

		constexpr intrusive_forward_list_iterator& operator++() noexcept
		{
			m_data = m_data->m_next;
			return *this;
		}

		constexpr intrusive_forward_list_iterator operator++( int ) noexcept
		{
			intrusive_forward_list_iterator temp( *this );
			++( *this );
			return temp;
		}

		template <typename U>
			requires( same_type<U> )
		[[nodiscard]] constexpr bool operator==( const intrusive_forward_list_iterator<U, Tag>& other ) const noexcept
		{
			return m_data == other.m_data;
		}

	private:
		hook_pointer m_data = nullptr;
	};
}
