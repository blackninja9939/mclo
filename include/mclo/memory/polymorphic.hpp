#pragma once

#include <memory>
#include <memory_resource>

#ifdef __cpp_lib_polymorphic

namespace mclo
{
	/// @brief An owning wrapper holding a value of @p T or any type derived from it, with deep-copy value semantics.
	using std::polymorphic;
}

#else

#include "mclo/concepts/specialization_of.hpp"
#include "mclo/debug/assert.hpp"
#include "mclo/platform/attributes.hpp"
#include "mclo/utility/detail/nontrivial_dummy_type.hpp"

#include <concepts>
#include <cstddef>
#include <initializer_list>
#include <scoped_allocator>
#include <type_traits>
#include <utility>

namespace mclo
{
	/// @brief An owning wrapper holding a value of @p T or any type derived from it, with deep-copy value semantics.
	/// @details A polyfill for C++26 @c std::polymorphic, used when the standard library does not provide it. Unlike
	/// @c std::unique_ptr it copies the owned object (preserving its dynamic type) on copy, yielding a regular value
	/// type that still supports runtime polymorphism. See @c std::polymorphic for the full interface.
	/// @tparam T The base type of the owned object.
	/// @tparam Allocator The allocator used for the owned object's storage.
	template <typename T, typename Allocator = std::allocator<T>>
	class polymorphic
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

		// todo(mc) the specification allows for using an inline buffer of memory like std::any, maybe I should do that?
		// can we implement the abstract functions as a manual function pointer vtable instead? Is that dispatch faster
		// than the virtual calls? rolling it manually would involve an allocation and virtual calls anyway for a
		// unique_ptr like type wrapping to do clone etc

		struct control_block;
		using control_block_pointer =
			typename std::pointer_traits<typename alloc_traits::pointer>::template rebind<control_block>;

		struct MCLO_NO_VTABLE control_block
		{
			typename alloc_traits::pointer m_ptr = nullptr;

			virtual constexpr ~control_block() = default;
			virtual constexpr void destroy( Allocator& allocator ) noexcept = 0;
			virtual constexpr control_block_pointer clone( Allocator& allocator ) const = 0;
			virtual constexpr control_block_pointer move( Allocator& allocator ) = 0;
		};

		template <typename U>
		struct object_control_block final : control_block
		{
			using control_block_alloc = typename alloc_traits::template rebind_alloc<object_control_block>;
			using control_block_traits = std::allocator_traits<control_block_alloc>;

			union storage
			{
				constexpr storage() noexcept
					: m_dummy{}
				{
				}
				constexpr ~storage() noexcept
				{
				}
				detail::nontrivial_dummy_type m_dummy;
				U m_object;
			};
			storage m_storage;

			template <typename... Ts>
			constexpr object_control_block( Allocator& allocator, Ts&&... ts )
			{
				alloc_traits::construct( allocator, std::addressof( m_storage.m_object ), std::forward<Ts>( ts )... );
				control_block::m_ptr = std::pointer_traits<typename alloc_traits::pointer>::pointer_to(
					static_cast<T&>( m_storage.m_object )
				);
			}

			constexpr void destroy( Allocator& allocator ) noexcept override
			{
				alloc_traits::destroy( allocator, std::addressof( m_storage.m_object ) );

				control_block_alloc cb_alloc( allocator );
				using cb_ptr = typename control_block_traits::pointer;
				cb_ptr self = std::pointer_traits<cb_ptr>::pointer_to( *this );
				control_block_traits::destroy( cb_alloc, std::to_address( self ) );
				control_block_traits::deallocate( cb_alloc, self, 1 );
			}

			constexpr control_block_pointer clone( Allocator& allocator ) const override
			{
				return polymorphic::create<U>( allocator, m_storage.m_object );
			}

			template <typename A>
			static constexpr bool uses_allocator_move =
				std::uses_allocator_v<U, A> ? std::is_constructible_v<U, std::allocator_arg_t, const A&, U&&>
					|| std::is_constructible_v<U, U&&, const A&>
											: std::is_move_constructible_v<U>;

			static constexpr bool can_move = [] {
				// The standard allocator adapters have unconstrained construct functions.
				if constexpr ( mclo::specialization_of<Allocator, std::pmr::polymorphic_allocator> )
				{
					return uses_allocator_move<Allocator>;
				}
				else if constexpr ( mclo::specialization_of<Allocator, std::scoped_allocator_adaptor> )
				{
					return uses_allocator_move<typename Allocator::inner_allocator_type>;
				}
				else
				{
					return std::is_move_constructible_v<U> || requires( Allocator& alloc, U* ptr, U&& value ) {
						alloc.construct( ptr, std::move( value ) );
					};
				}
			}();

			constexpr control_block_pointer move( Allocator& allocator ) override
			{
				if constexpr ( !alloc_traits::is_always_equal::value && can_move )
				{
					return polymorphic::create<U>( allocator, std::move( m_storage.m_object ) );
				}
				else
				{
					return clone( allocator );
				}
			}
		};

		template <typename U>
		static constexpr bool is_convertible_from =
			std::derived_from<std::remove_cvref_t<U>, T> && std::is_constructible_v<std::remove_cvref_t<U>, U>
			&& std::is_copy_constructible_v<std::remove_cvref_t<U>>
			&& !mclo::specialization_of<std::remove_cvref_t<U>, std::in_place_type_t>;

		template <typename U, typename... Ts>
		static constexpr bool is_constructible_from = std::is_same_v<std::remove_cvref_t<U>, U>
			&& std::derived_from<U, T> && std::is_constructible_v<U, Ts...> && std::is_copy_constructible_v<U>;

	public:
		using value_type = T;
		using allocator_type = Allocator;
		using pointer = typename alloc_traits::pointer;
		using const_pointer = typename alloc_traits::const_pointer;

		explicit constexpr polymorphic()
			requires( std::is_default_constructible_v<allocator_type> )
			: polymorphic( std::allocator_arg, allocator_type{} )
		{
			static_assert( std::is_default_constructible_v<T>, "T must be default constructible" );
			static_assert( std::is_copy_constructible_v<T>, "T must be copy constructible" );
		}

		explicit constexpr polymorphic( std::allocator_arg_t, const allocator_type& alloc )
			: m_alloc( alloc )
		{
			static_assert( std::is_default_constructible_v<T>, "T must be default constructible" );
			static_assert( std::is_copy_constructible_v<T>, "T must be copy constructible" );
			m_control_block = create<T>( m_alloc );
		}

		constexpr polymorphic( const polymorphic& other )
			: polymorphic(
				  std::allocator_arg, alloc_traits::select_on_container_copy_construction( other.m_alloc ), other
			  )
		{
		}

		constexpr polymorphic( std::allocator_arg_t, const Allocator& alloc, const polymorphic& other )
			: m_alloc( alloc )
		{
			if ( !other.valueless_after_move() )
			{
				m_control_block = other.m_control_block->clone( m_alloc );
			}
		}

		constexpr polymorphic( polymorphic&& other ) noexcept
			: m_control_block( std::exchange( other.m_control_block, nullptr ) )
			, m_alloc( std::move( other.m_alloc ) )
		{
		}

		constexpr polymorphic( std::allocator_arg_t, const Allocator& alloc, polymorphic&& other ) noexcept(
			alloc_traits::is_always_equal::value
		)
			: m_alloc( alloc )
		{
			if constexpr ( alloc_traits::is_always_equal::value )
			{
				m_control_block = std::exchange( other.m_control_block, nullptr );
			}
			else
			{
				if ( m_alloc == other.m_alloc )
				{
					m_control_block = std::exchange( other.m_control_block, nullptr );
				}
				else if ( !other.valueless_after_move() )
				{
					m_control_block = other.m_control_block->move( m_alloc );
					other.destroy();
				}
			}
		}

		template <typename U = T>
		explicit constexpr polymorphic( U&& value )
			requires(
				!std::is_same_v<std::remove_cvref_t<U>, polymorphic> && is_convertible_from<U>
				&& std::is_default_constructible_v<allocator_type>
			)
			: polymorphic( std::allocator_arg, allocator_type{}, std::forward<U>( value ) )
		{
		}

		template <typename U = T>
		explicit constexpr polymorphic( std::allocator_arg_t, const Allocator& alloc, U&& value )
			requires( !std::is_same_v<std::remove_cvref_t<U>, polymorphic> && is_convertible_from<U> )
			: m_alloc( alloc )
		{
			m_control_block = create<std::remove_cvref_t<U>>( m_alloc, std::forward<U>( value ) );
		}

		template <typename U, typename... Us>
			requires( is_constructible_from<U, Us...> && std::is_default_constructible_v<allocator_type> )
		explicit constexpr polymorphic( std::in_place_type_t<U>, Us&&... us )
			: polymorphic( std::allocator_arg, allocator_type{}, std::in_place_type<U>, std::forward<Us>( us )... )
		{
		}

		template <typename U, typename... Us>
			requires( is_constructible_from<U, Us...> )
		explicit constexpr polymorphic(
			std::allocator_arg_t, const Allocator& alloc, std::in_place_type_t<U>, Us&&... us
		)
			: m_alloc( alloc )
		{
			m_control_block = create<U>( m_alloc, std::forward<Us>( us )... );
		}

		template <typename U, typename I, typename... Us>
			requires(
				is_constructible_from<U, std::initializer_list<I>&, Us...>
				&& std::is_default_constructible_v<allocator_type>
			)
		explicit constexpr polymorphic( std::in_place_type_t<U>, std::initializer_list<I> init_list, Us&&... us )
			: polymorphic(
				  std::allocator_arg, allocator_type{}, std::in_place_type<U>, init_list, std::forward<Us>( us )...
			  )
		{
		}

		template <typename U, typename I, typename... Us>
			requires( is_constructible_from<U, std::initializer_list<I>&, Us...> )
		explicit constexpr polymorphic(
			std::allocator_arg_t,
			const Allocator& alloc,
			std::in_place_type_t<U>,
			std::initializer_list<I> init_list,
			Us&&... us
		)
			: m_alloc( alloc )
		{
			m_control_block = create<U>( m_alloc, init_list, std::forward<Us>( us )... );
		}

		constexpr ~polymorphic()
		{
			static_assert( sizeof( T ) != 0, "T must be complete" );
			destroy();
		}

		constexpr polymorphic& operator=( const polymorphic& other )
		{
			static_assert( sizeof( T ) != 0, "T must be complete" );
			if ( this == std::addressof( other ) )
			{
				return *this;
			}

			if constexpr ( alloc_traits::propagate_on_container_copy_assignment::value )
			{
				allocator_type new_alloc( other.m_alloc );
				copy_assign( other, new_alloc );
				m_alloc = new_alloc;
			}
			else
			{
				copy_assign( other, m_alloc );
			}

			return *this;
		}

		constexpr polymorphic& operator=( polymorphic&& other ) noexcept(
			alloc_traits::propagate_on_container_move_assignment::value || alloc_traits::is_always_equal::value
		)
		{
			if ( this == std::addressof( other ) )
			{
				return *this;
			}

			constexpr bool update_alloc = alloc_traits::propagate_on_container_move_assignment::value;
			if constexpr ( !update_alloc && !alloc_traits::is_always_equal::value )
			{
				static_assert( sizeof( T ) != 0, "T must be complete" );
				if ( !other.valueless_after_move() && m_alloc != other.m_alloc )
				{
					control_block_pointer tmp = other.m_control_block->move( m_alloc );
					other.destroy();
					destroy();
					m_control_block = tmp;
					return *this;
				}
			}

			// The source wrapper may be a subobject of the value being released.
			const control_block_pointer ptr = std::exchange( other.m_control_block, nullptr );
			if constexpr ( update_alloc )
			{
				allocator_type new_alloc( std::move( other.m_alloc ) );
				destroy();
				m_alloc = std::move( new_alloc );
			}
			else
			{
				destroy();
			}
			m_control_block = ptr;

			return *this;
		}

		[[nodiscard]] constexpr const T& operator*() const noexcept
		{
			MCLO_DEBUG_ASSERT( !valueless_after_move(), "Dereferencing polymorphic that is valueless_after_move" );
			return *m_control_block->m_ptr;
		}

		[[nodiscard]] constexpr T& operator*() noexcept
		{
			MCLO_DEBUG_ASSERT( !valueless_after_move(), "Dereferencing polymorphic that is valueless_after_move" );
			return *m_control_block->m_ptr;
		}

		[[nodiscard]] constexpr const_pointer operator->() const noexcept
		{
			MCLO_DEBUG_ASSERT(
				!valueless_after_move(), "Getting pointer for polymorphic that is valueless_after_move"
			);
			return m_control_block->m_ptr;
		}

		[[nodiscard]] constexpr pointer operator->() noexcept
		{
			MCLO_DEBUG_ASSERT(
				!valueless_after_move(), "Getting pointer for polymorphic that is valueless_after_move"
			);
			return m_control_block->m_ptr;
		}

		[[nodiscard]] constexpr bool valueless_after_move() const noexcept
		{
			return m_control_block == nullptr;
		}

		[[nodiscard]] constexpr allocator_type get_allocator() const noexcept
		{
			return m_alloc;
		}

		constexpr void swap( polymorphic& other ) noexcept(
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
				MCLO_DEBUG_ASSERT( m_alloc == other.m_alloc, "Cannot swap polymorphics with different allocators" );
			}

			swap( m_control_block, other.m_control_block );
		}

		friend constexpr void swap( polymorphic& lhs, polymorphic& rhs ) noexcept( noexcept( lhs.swap( rhs ) ) )
		{
			lhs.swap( rhs );
		}

	private:
		constexpr void copy_assign( const polymorphic& other, allocator_type& alloc )
		{
			control_block_pointer tmp = other.valueless_after_move() ? nullptr : other.m_control_block->clone( alloc );
			destroy();
			m_control_block = tmp;
		}

		constexpr void destroy() noexcept
		{
			if ( const control_block_pointer cb = std::exchange( m_control_block, nullptr ) )
			{
				cb->destroy( m_alloc );
			}
		}

		template <typename U, typename... Ts>
		[[nodiscard]] constexpr static control_block_pointer create( allocator_type& allocator, Ts&&... ts )
		{
			using control_block_alloc = typename alloc_traits::template rebind_alloc<object_control_block<U>>;
			using control_block_traits = std::allocator_traits<control_block_alloc>;

			control_block_alloc alloc( allocator );
			typename control_block_traits::pointer ptr = control_block_traits::allocate( alloc, 1 );

			try
			{
				control_block_traits::construct( alloc, std::to_address( ptr ), allocator, std::forward<Ts>( ts )... );
				return std::pointer_traits<control_block_pointer>::pointer_to( static_cast<control_block&>( *ptr ) );
			}
			catch ( ... )
			{
				control_block_traits::deallocate( alloc, ptr, 1 );
				throw;
			}
		}

		control_block_pointer m_control_block = nullptr;
		MCLO_NO_UNIQUE_ADDRESS allocator_type m_alloc;
	};
}

#endif

namespace mclo::pmr
{
	template <typename T>
	using polymorphic = mclo::polymorphic<T, std::pmr::polymorphic_allocator<T>>;
}
