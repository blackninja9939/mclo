#pragma once

#include "mclo/memory/allocate_unique.hpp"
#include "mclo/memory/detail/clear_padding.hpp"
#include "mclo/platform/attributes.hpp"
#include "mclo/platform/warnings.hpp"
#include "mclo/threading/atomic_intrusive_forward_list.hpp"
#include "mclo/threading/thread_local_key.hpp"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstring>
#include <iterator>
#include <memory>
#include <memory_resource>
#include <new>
#include <type_traits>
#include <utility>

namespace mclo
{
	/// @brief A thread-local object that is instanced per owning container, allowing iteration over every thread's
	/// copy.
	/// @details Unlike the @c thread_local keyword, which creates a single object shared by all instances at a given
	/// scope, each @c instanced_thread_local creates a distinct per-thread object for that specific instance. This
	/// allows many independent thread-local containers to exist simultaneously. Each thread lazily allocates its own
	/// object on first access via @c get(), and all live per-thread objects are linked together so they can be
	/// iterated, for example to aggregate per-thread results. Per-thread objects are cache-line aligned to avoid false
	/// sharing.
	/// @tparam T The type of the per-thread object. Must be default constructible.
	/// @tparam Allocator The allocator used to allocate per-thread objects.
	/// @warning Iteration is not synchronised against concurrent access by other threads. You must only iterate once
	/// you are certain that no other thread is still writing to its own object, since iteration reads each thread's
	/// value without locking. Additionally, threads that have not yet accessed the object will not be visible, so newly
	/// joining threads may be missed entirely.
	/// @warning Construction and destruction of per-thread objects must not re-enter the same container.
	template <typename T, typename Allocator = std::allocator<T>>
	class instanced_thread_local
	{
		// Aligned to cache line to avoid false sharing of the actual object in case two threads allocated on same
		// cache line
		static constexpr std::size_t required_alignment =
			std::max( std::hardware_destructive_interference_size, alignof( T ) );
		MCLO_DISABLE_WARNINGS( MCLO_WARNING_ALIGNMENT_PADDING )
		struct alignas( required_alignment ) thread_data : intrusive_forward_list_hook<>
		{
			using allocator_type = Allocator;

			template <typename... Ts>
			thread_data( std::in_place_t, Ts&&... args ) noexcept( std::is_nothrow_constructible_v<T, Ts...> )
				: m_object( std::forward<Ts>( args )... )
			{
			}

			template <typename... Ts>
			thread_data( std::allocator_arg_t, const allocator_type& allocator, std::in_place_t, Ts&&... args )
				: m_object( std::make_obj_using_allocator<T>( allocator, std::forward<Ts>( args )... ) )
			{
			}

			T m_object;
		};
		MCLO_RESTORE_WARNINGS

		using thread_data_list = atomic_intrusive_forward_list<thread_data>;

		template <bool IsConst>
		class iterator_impl
		{
			using base_iterator = std::
				conditional_t<IsConst, typename thread_data_list::const_iterator, typename thread_data_list::iterator>;

			friend class instanced_thread_local;
			friend class iterator_impl<!IsConst>;

		public:
			using iterator_category = std::forward_iterator_tag;
			using iterator_concept = std::forward_iterator_tag;
			using value_type = T;
			using difference_type = std::ptrdiff_t;
			using pointer = std::conditional_t<IsConst, const T*, T*>;
			using reference = std::conditional_t<IsConst, const T&, T&>;

			constexpr iterator_impl() noexcept = default;

			explicit constexpr iterator_impl( const base_iterator wrapped ) noexcept
				: m_wrapped( wrapped )
			{
			}

			template <bool OtherConst>
				requires( IsConst && !OtherConst )
			constexpr iterator_impl( const iterator_impl<OtherConst>& other ) noexcept
				: m_wrapped( other.m_wrapped )
			{
			}

			[[nodiscard]] constexpr reference operator*() const noexcept
			{
				return m_wrapped->m_object;
			}

			[[nodiscard]] constexpr pointer operator->() const noexcept
			{
				return std::addressof( m_wrapped->m_object );
			}

			constexpr iterator_impl& operator++() noexcept
			{
				++m_wrapped;
				return *this;
			}

			constexpr iterator_impl operator++( int ) noexcept
			{
				iterator_impl copy( *this );
				++m_wrapped;
				return copy;
			}

			[[nodiscard]] friend constexpr bool operator==(
				const iterator_impl& lhs, const iterator_impl& rhs
			) noexcept = default;

		private:
			base_iterator m_wrapped{};
		};

	public:
		using value_type = T;
		using allocator_type = Allocator;

		/// @brief A forward iterator over every thread's instance of the object.
		using iterator = iterator_impl<false>;

		/// @brief A constant forward iterator over every thread's instance of the object.
		using const_iterator = iterator_impl<true>;

		static_assert( std::is_default_constructible_v<value_type>, "T must be default constructible" );

		/// @brief Constructs the container with a default-constructed allocator.
		/// @throws std::bad_alloc If no thread-local storage slots are available.
		instanced_thread_local() = default;

		/// @brief Constructs the container using the given allocator.
		/// @param allocator The allocator used to allocate per-thread objects.
		/// @throws std::bad_alloc If no thread-local storage slots are available.
		explicit instanced_thread_local( const allocator_type& allocator )
			: m_allocator( allocator )
		{
		}

		instanced_thread_local( const instanced_thread_local& ) = delete;
		instanced_thread_local& operator=( const instanced_thread_local& ) = delete;
		instanced_thread_local( instanced_thread_local&& ) = delete;
		instanced_thread_local& operator=( instanced_thread_local&& ) = delete;

		~instanced_thread_local()
		{
			m_list.consume( [ this ]( thread_data* ptr ) noexcept { mclo::allocator_delete( m_allocator, ptr ); } );
		}

		/// @brief Retrieves the calling thread's object, lazily creating it on first access.
		/// @details The construction arguments are only used the first time this thread accesses the object; subsequent
		/// calls from the same thread ignore them and return the existing object.
		/// @param construct_args Arguments forwarded to the constructor of @c T when this thread's object is first
		/// created.
		/// @return A reference to the calling thread's object.
		template <typename... Ts>
		[[nodiscard]] T& get( Ts&&... construct_args )
		{
			thread_data* data = static_cast<thread_data*>( m_key.get() );
			if ( !data )
			{
				auto node = mclo::allocate_unique<thread_data>(
					m_allocator, std::in_place, std::forward<Ts>( construct_args )...
				);
				data = std::to_address( node.get() );
				m_key.set( data );
				m_list.push_front( *data );
				( void )node.release();
			}
			return data->m_object;
		}

		/// @brief Retrieves the calling thread's object, lazily default-creating it on first access.
		/// @return A reference to the calling thread's object.
		[[nodiscard]] T& operator*()
		{
			return get();
		}

		/// @brief Accesses the calling thread's object, lazily default-creating it on first access.
		/// @return A pointer to the calling thread's object.
		[[nodiscard]] T* operator->()
		{
			return std::addressof( get() );
		}

		/// @brief Returns an iterator to the first thread's object.
		/// @return An iterator to the beginning of the range of per-thread objects.
		[[nodiscard]] iterator begin() noexcept
		{
			return iterator( m_list.begin() );
		}
		/// @brief Returns a constant iterator to the first thread's object.
		/// @return A constant iterator to the beginning of the range of per-thread objects.
		[[nodiscard]] const_iterator begin() const noexcept
		{
			return const_iterator( m_list.begin() );
		}
		/// @brief Returns a constant iterator to the first thread's object.
		/// @return A constant iterator to the beginning of the range of per-thread objects.
		[[nodiscard]] const_iterator cbegin() const noexcept
		{
			return const_iterator( m_list.cbegin() );
		}

		/// @brief Returns an iterator past the last thread's object.
		/// @return An iterator to the end of the range of per-thread objects.
		[[nodiscard]] iterator end() noexcept
		{
			return iterator( m_list.end() );
		}
		/// @brief Returns a constant iterator past the last thread's object.
		/// @return A constant iterator to the end of the range of per-thread objects.
		[[nodiscard]] const_iterator end() const noexcept
		{
			return const_iterator( m_list.end() );
		}
		/// @brief Returns a constant iterator past the last thread's object.
		/// @return A constant iterator to the end of the range of per-thread objects.
		[[nodiscard]] const_iterator cend() const noexcept
		{
			return const_iterator( m_list.cend() );
		}

		/// @brief Returns the allocator used to allocate per-thread objects.
		/// @return A copy of the allocator.
		[[nodiscard]] allocator_type get_allocator() const noexcept
		{
			return m_allocator;
		}

	private:
		thread_data_list m_list;
		thread_local_key m_key;
		MCLO_NO_UNIQUE_ADDRESS allocator_type m_allocator;
	};

	/// @brief A lightweight per-instance thread-local holder for a small, trivially copyable value.
	/// @details Stores the value directly inside a single thread-local storage slot rather than allocating a separate
	/// per-thread object, making it cheaper than @c instanced_thread_local but limited to values that fit within a
	/// pointer. Unlike @c instanced_thread_local it does not track or allow iteration over the values stored by other
	/// threads. Each thread starts with all bits zero, which need not represent a zero-initialised @p T.
	/// @tparam T The stored value type. Must be trivially copyable, trivially destructible, and no larger than a
	/// pointer.
	/// @see instanced_thread_local
	template <typename T>
	class instanced_thread_local_value
	{
	public:
		static_assert( sizeof( T ) <= sizeof( void* ), "T must be <= the size of a pointer" );
		static_assert( std::is_trivially_copyable_v<T>, "T must be trivially copyable" );
		static_assert( std::is_trivially_destructible_v<T>, "T must be trivially destructible" );

		using value_type = T;

		/// @brief Retrieves the calling thread's value.
		/// @return The value previously stored by this thread, or the value represented by all-zero bits if unset.
		/// @pre If all-zero bits do not represent a valid @c T, this thread must call @c set() first.
		[[nodiscard]] T get() const noexcept
		{
			void* const raw = m_key.get();
			std::byte bytes[ sizeof( T ) ];
			std::memcpy( bytes, std::addressof( raw ), sizeof( T ) );
			return std::bit_cast<T>( bytes );
		}

		/// @brief Sets the value stored for the calling thread.
		/// @param value The value to store for the current thread.
		/// @pre All value bits must be initialised. On compilers without padding-clearing support, padding bytes
		/// must also be determinate.
		void set( std::remove_cv_t<T> value )
		{
			detail::clear_padding( value );
			void* raw = nullptr;
			std::memcpy( std::addressof( raw ), std::addressof( value ), sizeof( T ) );
			m_key.set( raw );
		}

	private:
		thread_local_key m_key;
	};

	namespace pmr
	{
		/// @brief Alias for @c instanced_thread_local using a polymorphic allocator.
		template <typename T>
		using instanced_thread_local = mclo::instanced_thread_local<T, std::pmr::polymorphic_allocator<T>>;
	}
}
