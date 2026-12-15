#pragma once

#include "mclo/container/detail/intrusive_forward_list_iterator.hpp"
#include "mclo/container/intrusive_forward_list_hook.hpp"

#include <atomic>
#include <concepts>
#include <cstddef>
#include <functional>
#include <memory>
#include <type_traits>
#include <utility>

namespace mclo
{
	/// @brief A lock-free, intrusive, singly linked list with atomic insertion and removal at the front.
	/// @details Nodes are linked intrusively: each element must derive from @c intrusive_forward_list_hook, so the list
	/// performs no allocation of its own and never owns its elements. Multiple producers may call @c push_front
	/// concurrently with each other and with a single remover. Iteration takes an atomic snapshot of the head.
	/// @tparam T A cv-unqualified type publicly and non-virtually derived from @c intrusive_forward_list_hook<Tag>.
	/// @tparam Tag A tag type allowing a single element to participate in multiple independent lists simultaneously.
	/// @warning Use a single remover thread or externally serialize all removal operations: @c pop_front, @c consume,
	/// @c clear and moving from this list. Destruction requires exclusive access.
	/// @warning For a given @p Tag an element may be linked only once, even within the same list.
	/// @warning Iteration is unsynchronised against concurrent mutation: elements pushed by another thread after the
	/// snapshot is taken may not be observed, and you must not iterate while any of the elements you do observe are
	/// being modified by their owning threads.
	template <typename T, typename Tag = void>
	class atomic_intrusive_forward_list
	{
		using hook_type = intrusive_forward_list_hook<Tag>;
		static_assert( std::is_same_v<T, std::remove_cv_t<T>>, "T cannot be cv qualified" );
		static_assert( std::derived_from<T, hook_type>, "T must be derived from the intrusive list hook" );
		static_assert(
			requires( hook_type* hook ) { static_cast<T*>( hook ); }, "The intrusive list hook cannot be a virtual base"
		);

	public:
		/// @brief The type of elements stored in the list.
		using value_type = T;
		/// @brief The unsigned integer type used for sizes.
		using size_type = std::size_t;
		/// @brief The signed integer type used for differences between iterators.
		using difference_type = std::ptrdiff_t;
		/// @brief A reference to an element.
		using reference = value_type&;
		/// @brief A reference to a constant element.
		using const_reference = const value_type&;
		/// @brief A pointer to an element.
		using pointer = value_type*;
		/// @brief A pointer to a constant element.
		using const_pointer = const value_type*;
		/// @brief A mutable forward iterator over the elements of the list.
		using iterator = intrusive_forward_list_iterator<T, Tag>;
		/// @brief A constant forward iterator over the elements of the list.
		using const_iterator = intrusive_forward_list_iterator<const T, Tag>;

		/// @brief Constructs an empty list.
		atomic_intrusive_forward_list() noexcept = default;

		atomic_intrusive_forward_list( const atomic_intrusive_forward_list& other ) = delete;
		atomic_intrusive_forward_list& operator=( const atomic_intrusive_forward_list& other ) = delete;

		/// @brief Move constructs by atomically taking ownership of the other list's elements.
		/// @param other The list to take the elements from, left empty afterwards.
		atomic_intrusive_forward_list( atomic_intrusive_forward_list&& other ) noexcept
			: m_head( other.m_head.exchange( nullptr, std::memory_order_acq_rel ) )
		{
		}

		// Hard to implement and of limited use in practice
		atomic_intrusive_forward_list& operator=( atomic_intrusive_forward_list&& other ) noexcept = delete;

		~atomic_intrusive_forward_list()
		{
			clear();
		}

		/// @brief Returns an iterator to the first element, taking an atomic snapshot of the head.
		/// @return An iterator to the beginning of the list.
		[[nodiscard]] iterator begin() noexcept
		{
			return iterator( head() );
		}
		/// @brief Returns a constant iterator to the first element, taking an atomic snapshot of the head.
		/// @return A constant iterator to the beginning of the list.
		[[nodiscard]] const_iterator begin() const noexcept
		{
			return const_iterator( head() );
		}
		/// @brief Returns a constant iterator to the first element, taking an atomic snapshot of the head.
		/// @return A constant iterator to the beginning of the list.
		[[nodiscard]] const_iterator cbegin() const noexcept
		{
			return const_iterator( head() );
		}

		/// @brief Returns an iterator past the last element.
		/// @return An iterator to the end of the list.
		[[nodiscard]] iterator end() noexcept
		{
			return iterator( nullptr );
		}
		/// @brief Returns a constant iterator past the last element.
		/// @return A constant iterator to the end of the list.
		[[nodiscard]] const_iterator end() const noexcept
		{
			return const_iterator( nullptr );
		}
		/// @brief Returns a constant iterator past the last element.
		/// @return A constant iterator to the end of the list.
		[[nodiscard]] const_iterator cend() const noexcept
		{
			return const_iterator( nullptr );
		}

		/// @brief Checks whether the list currently has no elements.
		/// @return @c true if the list is empty, otherwise @c false.
		[[nodiscard]] bool empty() const noexcept
		{
			return m_head.load( std::memory_order_relaxed ) == nullptr;
		}

		/// @brief Atomically inserts an element at the front of the list.
		/// @param value The element to insert. Its lifetime must outlast its membership in the list.
		/// @pre The hook for @p Tag must be unlinked from all lists, including this one, and exclusively available
		/// to the inserting thread.
		void push_front( reference value ) noexcept
		{
			hook_type& hook = value;
			hook.m_next = m_head.load( std::memory_order_relaxed );
			while ( !m_head.compare_exchange_weak(
				hook.m_next, std::addressof( hook ), std::memory_order_release, std::memory_order_relaxed
			) )
			{
			}
		}

		/// @brief Atomically removes and returns the element at the front of the list.
		/// @details The next link is read before removal succeeds. A competing remover could clear that non-atomic
		/// link while it is being read, even if the node is never destroyed or reused.
		/// @return A pointer to the removed element, or @c nullptr if the list was empty.
		/// @pre No other thread may remove elements from this list during the call.
		[[nodiscard]] pointer pop_front() noexcept
		{
			hook_type* head = m_head.load( std::memory_order_acquire );

			while ( head )
			{
				hook_type* const next = head->m_next;

				if ( m_head.compare_exchange_weak( head, next, std::memory_order_acquire, std::memory_order_acquire ) )
				{
					// Detach the node from the list
					head->m_next = nullptr;
					return cast( head );
				}
			}

			return nullptr;
		}

		/// @brief Atomically detaches all elements and invokes a callable on each of them.
		/// @details Exchanges the head for null in a single atomic operation, then walks the detached chain invoking
		/// @p func with a pointer to each element. Useful for draining the list, for example to destroy or recycle
		/// every node.
		/// @tparam Func A callable that is nothrow invocable as an lvalue with a @c pointer.
		/// @param func The callable invoked once with each detached element.
		/// @pre No other thread may remove elements from this list during the call.
		template <typename Func>
			requires( std::is_nothrow_invocable_v<Func&, pointer> )
		void consume( Func func ) noexcept
		{
			hook_type* head = m_head.exchange( nullptr, std::memory_order_acq_rel );
			while ( head )
			{
				hook_type* const next = std::exchange( head->m_next, nullptr );
				std::invoke( func, cast( head ) );
				head = next;
			}
		}

		/// @brief Atomically detaches and discards all elements.
		/// @pre No other thread may remove elements from this list during the call.
		/// @note As the list is non-owning the elements themselves are left untouched.
		void clear() noexcept
		{
			consume( []( pointer ) noexcept {} );
		}

	private:
		static pointer cast( hook_type* ptr ) noexcept
		{
			return static_cast<pointer>( ptr );
		}

		pointer head() const noexcept
		{
			return cast( m_head.load( std::memory_order_acquire ) );
		}

		std::atomic<hook_type*> m_head{ nullptr };
	};
}
