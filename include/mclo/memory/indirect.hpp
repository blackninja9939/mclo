#pragma once

#include <memory>
#include <memory_resource>

#ifdef __cpp_lib_indirect

namespace mclo
{
	/// @brief An owning wrapper holding a heap-allocated value of @p T with value (deep-copy) semantics.
	using std::indirect;
}

#else

#include "mclo/concepts/specialization_of.hpp"
#include "mclo/debug/assert.hpp"
#include "mclo/platform/attributes.hpp"
#include "mclo/utility/synth_three_way.hpp"

#include <compare>
#include <concepts>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <type_traits>
#include <utility>

namespace mclo
{
	/// @brief An owning wrapper holding a heap-allocated value of @p T with value (deep-copy) semantics.
	/// @details A polyfill for C++26 @c std::indirect, used when the standard library does not provide it. It behaves
	/// like a value of @p T but stores it indirectly on the heap, giving a stable address and supporting incomplete
	/// types. See @c std::indirect for the full interface.
	/// @tparam T The owned value type.
	/// @tparam Allocator The allocator used for the owned value's storage.
	template <typename T, typename Allocator = std::allocator<T>>
	class indirect
	{
		using alloc_traits = std::allocator_traits<Allocator>;
		static_assert( std::is_same_v<T, typename alloc_traits::value_type>, "Allocator::value_type must be T" );
		static_assert( std::is_object_v<T>, "T must be an object type" );
		static_assert( !std::is_array_v<T>, "T must not be an array type" );
		static_assert( !std::is_same_v<T, std::in_place_t>, "T cannot be std::in_place_t" );
		static_assert(
			!mclo::specialization_of<T, std::in_place_type_t>, "T cannot be a specialization of std::in_place_type_t"
		);
		static_assert( std::is_same_v<T, std::remove_cv_t<T>>, "T cannot be cv qualified" );

		template <typename U>
		static constexpr bool is_convertible_from =
			!std::is_same_v<std::remove_cvref_t<U>, std::in_place_t> && std::is_constructible_v<T, U>;

	public:
		using value_type = T;
		using allocator_type = Allocator;
		using pointer = typename alloc_traits::pointer;
		using const_pointer = typename alloc_traits::const_pointer;

		explicit constexpr indirect()
			requires( std::is_default_constructible_v<allocator_type> )
			: m_alloc()
		{
			static_assert( std::is_default_constructible_v<T>, "T must be default constructible" );
			m_ptr = create( m_alloc );
		}

		explicit constexpr indirect( std::allocator_arg_t, const allocator_type& alloc )
			: m_alloc( alloc )
		{
			static_assert( std::is_default_constructible_v<T>, "T must be default constructible" );
			m_ptr = create( m_alloc );
		}

		constexpr indirect( const indirect& other )
			: m_alloc( alloc_traits::select_on_container_copy_construction( other.m_alloc ) )
		{
			static_assert( std::is_copy_constructible_v<T>, "T must be copy constructible" );
			if ( !other.valueless_after_move() )
			{
				m_ptr = create( m_alloc, *other );
			}
		}

		constexpr indirect( std::allocator_arg_t, const Allocator& alloc, const indirect& other )
			: m_alloc( alloc )
		{
			static_assert( std::is_copy_constructible_v<T>, "T must be copy constructible" );
			if ( !other.valueless_after_move() )
			{
				m_ptr = create( m_alloc, *other );
			}
		}

		constexpr indirect( indirect&& other ) noexcept
			: m_ptr( std::exchange( other.m_ptr, nullptr ) )
			, m_alloc( std::move( other.m_alloc ) )
		{
		}

		constexpr indirect( std::allocator_arg_t, const Allocator& alloc, indirect&& other ) noexcept(
			alloc_traits::is_always_equal::value
		)
			: m_alloc( alloc )
		{
			if constexpr ( alloc_traits::is_always_equal::value )
			{
				m_ptr = std::exchange( other.m_ptr, nullptr );
			}
			else
			{
				static_assert( sizeof( T ) != 0, "T must be complete" );
				static_assert( std::is_move_constructible_v<T>, "T must be move constructible" );
				if ( m_alloc == other.m_alloc )
				{
					m_ptr = std::exchange( other.m_ptr, nullptr );
				}
				else if ( !other.valueless_after_move() )
				{
					m_ptr = create( m_alloc, *std::move( other ) );
					other.destroy();
				}
			}
		}

		template <typename U = T>
		explicit constexpr indirect( U&& value )
			requires(
				!std::is_same_v<std::remove_cvref_t<U>, indirect> && is_convertible_from<U>
				&& std::is_default_constructible_v<allocator_type>
			)
			: m_alloc()
		{
			m_ptr = create( m_alloc, std::forward<U>( value ) );
		}

		template <typename U = T>
		explicit constexpr indirect( std::allocator_arg_t, const Allocator& alloc, U&& value )
			requires( !std::is_same_v<std::remove_cvref_t<U>, indirect> && is_convertible_from<U> )
			: m_alloc( alloc )
		{
			m_ptr = create( m_alloc, std::forward<U>( value ) );
		}

		template <typename... Us>
			requires( std::is_constructible_v<T, Us...> && std::is_default_constructible_v<allocator_type> )
		explicit constexpr indirect( std::in_place_t, Us&&... us )
			: m_alloc()
		{
			m_ptr = create( m_alloc, std::forward<Us>( us )... );
		}

		template <typename... Us>
			requires( std::is_constructible_v<T, Us...> )
		explicit constexpr indirect( std::allocator_arg_t, const Allocator& alloc, std::in_place_t, Us&&... us )
			: m_alloc( alloc )
		{
			m_ptr = create( m_alloc, std::forward<Us>( us )... );
		}

		template <typename I, typename... Us>
			requires(
				std::is_constructible_v<T, std::initializer_list<I>&, Us...>
				&& std::is_default_constructible_v<allocator_type>
			)
		explicit constexpr indirect( std::in_place_t, std::initializer_list<I> init_list, Us&&... us )
			: m_alloc()
		{
			m_ptr = create( m_alloc, init_list, std::forward<Us>( us )... );
		}

		template <typename I, typename... Us>
			requires( std::is_constructible_v<T, std::initializer_list<I>&, Us...> )
		explicit constexpr indirect(
			std::allocator_arg_t,
			const Allocator& alloc,
			std::in_place_t,
			std::initializer_list<I> init_list,
			Us&&... us
		)
			: m_alloc( alloc )
		{
			m_ptr = create( m_alloc, init_list, std::forward<Us>( us )... );
		}

		constexpr ~indirect()
		{
			static_assert( sizeof( T ) != 0, "T must be complete" );
			destroy();
		}

		constexpr indirect& operator=( const indirect& other )
		{
			static_assert( std::is_copy_assignable_v<T>, "T must be copy assignable" );
			static_assert( std::is_copy_constructible_v<T>, "T must be copy constructible" );

			if ( this == std::addressof( other ) )
			{
				return *this;
			}

			constexpr bool update_alloc = alloc_traits::propagate_on_container_copy_assignment::value;
			if ( other.valueless_after_move() )
			{
				if constexpr ( update_alloc )
				{
					allocator_type new_alloc( other.m_alloc );
					destroy();
					m_alloc = std::move( new_alloc );
				}
				else
				{
					destroy();
				}
				return *this;
			}

			if ( !valueless_after_move()
				 && ( !update_alloc || alloc_traits::is_always_equal::value || m_alloc == other.m_alloc ) )
			{
				*m_ptr = *other;
				if constexpr ( update_alloc )
				{
					m_alloc = other.m_alloc;
				}
			}
			else
			{
				if constexpr ( update_alloc )
				{
					allocator_type new_alloc( other.m_alloc );
					pointer tmp = create( new_alloc, *other );
					const pointer old_ptr = std::exchange( m_ptr, tmp );
					destroy( old_ptr );
					m_alloc = std::move( new_alloc );
				}
				else
				{
					pointer tmp = create( m_alloc, *other );
					const pointer old_ptr = std::exchange( m_ptr, tmp );
					destroy( old_ptr );
				}
			}

			return *this;
		}

		constexpr indirect& operator=( indirect&& other ) noexcept(
			alloc_traits::propagate_on_container_move_assignment::value || alloc_traits::is_always_equal::value
		)
		{
			constexpr bool update_alloc = alloc_traits::propagate_on_container_move_assignment::value;
			if constexpr ( !update_alloc && !alloc_traits::is_always_equal::value )
			{
				static_assert( std::is_move_constructible_v<T>, "T must be move constructible" );
			}

			if ( this == std::addressof( other ) )
			{
				return *this;
			}

			if ( other.valueless_after_move() )
			{
				destroy();
				if constexpr ( update_alloc )
				{
					m_alloc = std::move( other.m_alloc );
				}
				return *this;
			}

			if constexpr ( update_alloc || alloc_traits::is_always_equal::value )
			{
				const pointer old_ptr = std::exchange( m_ptr, std::exchange( other.m_ptr, nullptr ) );
				destroy( old_ptr );
				if constexpr ( update_alloc )
				{
					m_alloc = std::move( other.m_alloc );
				}
			}
			else
			{
				if ( m_alloc == other.m_alloc )
				{
					const pointer old_ptr = std::exchange( m_ptr, std::exchange( other.m_ptr, nullptr ) );
					destroy( old_ptr );
				}
				else
				{
					pointer tmp = create( m_alloc, *std::move( other ) );
					other.destroy();
					const pointer old_ptr = std::exchange( m_ptr, tmp );
					destroy( old_ptr );
				}
			}

			return *this;
		}

		template <typename U = T>
			requires(
				!std::is_same_v<std::remove_cvref_t<U>, indirect> && std::is_constructible_v<T, U>
				&& std::is_assignable_v<T&, U>
			)
		constexpr indirect& operator=( U&& other )
		{
			if ( valueless_after_move() )
			{
				m_ptr = create( m_alloc, std::forward<U>( other ) );
			}
			else
			{
				*m_ptr = std::forward<U>( other );
			}
			return *this;
		}

		[[nodiscard]] constexpr const T& operator*() const& noexcept
		{
			MCLO_DEBUG_ASSERT( !valueless_after_move(), "Dereferencing indirect that is valueless_after_move" );
			return *m_ptr;
		}

		[[nodiscard]] constexpr T& operator*() & noexcept
		{
			MCLO_DEBUG_ASSERT( !valueless_after_move(), "Dereferencing indirect that is valueless_after_move" );
			return *m_ptr;
		}

		[[nodiscard]] constexpr const T&& operator*() const&& noexcept
		{
			MCLO_DEBUG_ASSERT( !valueless_after_move(), "Dereferencing indirect that is valueless_after_move" );
			return std::move( *m_ptr );
		}

		[[nodiscard]] constexpr T&& operator*() && noexcept
		{
			MCLO_DEBUG_ASSERT( !valueless_after_move(), "Dereferencing indirect that is valueless_after_move" );
			return std::move( *m_ptr );
		}

		[[nodiscard]] constexpr const_pointer operator->() const noexcept
		{
			MCLO_DEBUG_ASSERT( !valueless_after_move(), "Getting pointer for indirect that is valueless_after_move" );
			return m_ptr;
		}

		[[nodiscard]] constexpr pointer operator->() noexcept
		{
			MCLO_DEBUG_ASSERT( !valueless_after_move(), "Getting pointer for indirect that is valueless_after_move" );
			return m_ptr;
		}

		[[nodiscard]] constexpr bool valueless_after_move() const noexcept
		{
			return m_ptr == nullptr;
		}

		[[nodiscard]] constexpr allocator_type get_allocator() const noexcept
		{
			return m_alloc;
		}

		constexpr void swap( indirect& other ) noexcept(
			alloc_traits::propagate_on_container_swap::value || alloc_traits::is_always_equal::value
		)
		{
			using std::swap;

			if constexpr ( alloc_traits::propagate_on_container_swap::value )
			{
				swap( m_alloc, other.m_alloc );
			}
			else if constexpr ( !alloc_traits::is_always_equal::value )
			{
				MCLO_DEBUG_ASSERT( m_alloc == other.m_alloc, "Cannot swap indirects with different allocators" );
			}

			swap( m_ptr, other.m_ptr );
		}

		friend constexpr void swap( indirect& lhs, indirect& rhs ) noexcept( noexcept( lhs.swap( rhs ) ) )
		{
			lhs.swap( rhs );
		}

	private:
		constexpr void destroy( pointer ptr ) noexcept
		{
			if ( ptr )
			{
				alloc_traits::destroy( m_alloc, std::to_address( ptr ) );
				alloc_traits::deallocate( m_alloc, ptr, 1 );
			}
		}

		constexpr void destroy() noexcept
		{
			destroy( std::exchange( m_ptr, nullptr ) );
		}

		template <typename... Ts>
		[[nodiscard]] constexpr static pointer create( allocator_type& allocator, Ts&&... ts )
		{
			pointer ptr = alloc_traits::allocate( allocator, 1 );
			try
			{
				alloc_traits::construct( allocator, std::to_address( ptr ), std::forward<Ts>( ts )... );
				return ptr;
			}
			catch ( ... )
			{
				alloc_traits::deallocate( allocator, ptr, 1 );
				throw;
			}
		}

		pointer m_ptr = nullptr;
		MCLO_NO_UNIQUE_ADDRESS allocator_type m_alloc;
	};

	template <typename T, typename A, typename U, typename AA>
		requires requires( const T& lhs, const U& rhs ) {
			{ lhs == rhs } -> std::convertible_to<bool>;
		}
	[[nodiscard]] constexpr bool operator==( const indirect<T, A>& lhs, const indirect<U, AA>& rhs ) noexcept(
		noexcept( static_cast<bool>( *lhs == *rhs ) )
	)
	{
		if ( lhs.valueless_after_move() || rhs.valueless_after_move() )
		{
			return lhs.valueless_after_move() == rhs.valueless_after_move();
		}
		return *lhs == *rhs;
	}

	template <typename T, typename A, typename U, typename AA>
		requires requires( const T& a, const U& b ) { mclo::synth_three_way{}( a, b ); }
	[[nodiscard]] constexpr auto operator<=>( const indirect<T, A>& lhs, const indirect<U, AA>& rhs ) noexcept(
		noexcept( mclo::synth_three_way{}( *lhs, *rhs ) )
	)
	{
		using result_type = mclo::synth_three_way_result<T, U>;
		if ( lhs.valueless_after_move() || rhs.valueless_after_move() )
		{
			return static_cast<result_type>( !lhs.valueless_after_move() <=> !rhs.valueless_after_move() );
		}
		return mclo::synth_three_way{}( *lhs, *rhs );
	}

	template <typename T, typename A, typename U>
		requires( !mclo::specialization_of<U, mclo::indirect> ) && requires( const T& lhs, const U& rhs ) {
			{ lhs == rhs } -> std::convertible_to<bool>;
		}
	[[nodiscard]] constexpr bool operator==( const indirect<T, A>& lhs, const U& rhs ) noexcept(
		noexcept( static_cast<bool>( *lhs == rhs ) )
	)
	{
		if ( lhs.valueless_after_move() )
		{
			return false;
		}
		return *lhs == rhs;
	}

	template <typename T, typename A, typename U>
		requires( !mclo::specialization_of<U, mclo::indirect> )
		&& requires( const T& a, const U& b ) { mclo::synth_three_way{}( a, b ); }
	[[nodiscard]] constexpr auto operator<=>( const indirect<T, A>& lhs, const U& rhs ) noexcept(
		noexcept( mclo::synth_three_way{}( *lhs, rhs ) )
	)
	{
		using result_type = mclo::synth_three_way_result<T, U>;
		if ( lhs.valueless_after_move() )
		{
			return static_cast<result_type>( std::strong_ordering::less );
		}
		return mclo::synth_three_way{}( *lhs, rhs );
	}

	template <typename T>
	indirect( T ) -> indirect<T>;

	template <typename Allocator, typename T>
	indirect( std::allocator_arg_t, Allocator, T )
		-> indirect<T, typename std::allocator_traits<Allocator>::template rebind_alloc<T>>;
}

template <typename T, typename Allocator>
	requires std::is_default_constructible_v<std::hash<T>> && std::is_copy_constructible_v<std::hash<T>>
	&& std::is_move_constructible_v<std::hash<T>> && std::is_copy_assignable_v<std::hash<T>>
	&& std::is_move_assignable_v<std::hash<T>> && requires( const std::hash<T>& hasher, const T& value ) {
		   { hasher( value ) } -> std::same_as<std::size_t>;
	   }
struct std::hash<mclo::indirect<T, Allocator>>
{
	[[nodiscard]] std::size_t operator()( const mclo::indirect<T, Allocator>& value ) const noexcept(
		noexcept( std::hash<T>{}( *value ) )
	)
	{
		if ( value.valueless_after_move() )
		{
			return 42;
		}
		return std::hash<T>{}( *value );
	}
};

#endif

namespace mclo::pmr
{
	template <typename T>
	using indirect = mclo::indirect<T, std::pmr::polymorphic_allocator<T>>;
}
