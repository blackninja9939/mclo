#pragma once

#include "mclo/platform/attributes.hpp"

#include <concepts>
#include <memory>
#include <type_traits>
#include <utility>

namespace mclo
{
	/// @brief Allocates and constructs a single @p T using an allocator.
	/// @details Rebinds @p allocator to @p T, allocates storage for one object and constructs it from @p args. If
	/// construction throws the storage is deallocated and the exception rethrown.
	/// @tparam T The type to allocate and construct. Array types are not supported.
	/// @tparam Allocator The allocator type, rebound to @p T internally.
	/// @tparam Args The constructor argument types.
	/// @param allocator The allocator to allocate and construct with.
	/// @param args The arguments forwarded to the constructor of @p T.
	/// @return The allocator's pointer to the constructed object.
	template <typename T, typename Allocator, typename... Args>
	[[nodiscard]] constexpr auto allocator_new( const Allocator& allocator, Args&&... args )
	{
		static_assert( !std::is_array_v<T>, "allocator_new does not support array types" );
		using alloc = typename std::allocator_traits<Allocator>::template rebind_alloc<T>;
		using traits = std::allocator_traits<alloc>;

		alloc alloc_instance{ allocator };
		auto ptr = traits::allocate( alloc_instance, 1 );

		try
		{
			traits::construct( alloc_instance, std::to_address( ptr ), std::forward<Args>( args )... );
			return ptr;
		}
		catch ( ... )
		{
			traits::deallocate( alloc_instance, ptr, 1 );
			throw;
		}
	}

	/// @brief Destroys and deallocates an object previously created with @ref allocator_new.
	/// @details Passing a null pointer is a safe no-op.
	/// @tparam Allocator The allocator type, rebound to the pointee type internally.
	/// @tparam P The pointer type to the object to destroy.
	/// @param allocator The allocator that owns the storage.
	/// @param ptr Pointer to the object to destroy and deallocate.
	template <typename Allocator, typename P>
	constexpr void allocator_delete( const Allocator& allocator, P ptr ) noexcept
	{
		if ( !ptr )
		{
			return;
		}

		using raw_elem = typename std::pointer_traits<P>::element_type;
		using elem = std::remove_cv_t<raw_elem>;
		using alloc = typename std::allocator_traits<Allocator>::template rebind_alloc<elem>;
		using traits = std::allocator_traits<alloc>;
		using alloc_ptr = typename traits::pointer;

		alloc alloc_instance{ allocator };
		elem* const raw_ptr = const_cast<elem*>( std::to_address( ptr ) );
		alloc_ptr dealloc_ptr = [ & ]() noexcept {
			if constexpr ( std::same_as<P, alloc_ptr> )
			{
				return ptr;
			}
			else
			{
				return std::pointer_traits<alloc_ptr>::pointer_to( *raw_ptr );
			}
		}();
		traits::destroy( alloc_instance, raw_ptr );
		traits::deallocate( alloc_instance, dealloc_ptr, 1 );
	}

	namespace detail
	{
		// MSVC's std::unique_ptr uses EBO inheritance gated on std::is_empty_v<Deleter> rather than
		// [[no_unique_address]]. A class containing a [[msvc::no_unique_address]] member is not std::is_empty_v,
		// which would double sizeof(std::unique_ptr). Inheriting when empty and non-final preserves zero overhead
		// while still supporting final allocators via the member specialization.
		template <typename Allocator, bool UseEBO = std::is_empty_v<Allocator> && !std::is_final_v<Allocator>>
		struct allocation_deleter_storage : private Allocator
		{
			constexpr allocation_deleter_storage() noexcept( std::is_nothrow_default_constructible_v<Allocator> ) =
				default;

			template <typename U>
				requires std::constructible_from<Allocator, const U&>
			constexpr explicit allocation_deleter_storage(
				const U& alloc
			) noexcept( std::is_nothrow_constructible_v<Allocator, const U&> )
				: Allocator( alloc )
			{
			}

			[[nodiscard]] constexpr const Allocator& get_allocator() const noexcept
			{
				return static_cast<const Allocator&>( *this );
			}
		};

		template <typename Allocator>
		struct allocation_deleter_storage<Allocator, false>
		{
			constexpr allocation_deleter_storage() noexcept( std::is_nothrow_default_constructible_v<Allocator> ) =
				default;

			template <typename U>
				requires std::constructible_from<Allocator, const U&>
			constexpr explicit allocation_deleter_storage(
				const U& alloc
			) noexcept( std::is_nothrow_constructible_v<Allocator, const U&> )
				: m_allocator( alloc )
			{
			}

			[[nodiscard]] constexpr const Allocator& get_allocator() const noexcept
			{
				return m_allocator;
			}

			MCLO_NO_UNIQUE_ADDRESS Allocator m_allocator;
		};
	}

	/// @brief Deleter that destroys an object via an allocator, for use with @c std::unique_ptr.
	/// @details Uses empty base optimization when @p Allocator is empty and non-final (supporting @c final allocators
	/// via a member) and calls @ref allocator_delete on invocation.
	/// @tparam Allocator The allocator type used to destroy and deallocate the object.
	template <typename Allocator>
	struct allocation_deleter : private detail::allocation_deleter_storage<Allocator>
	{
		using storage_base = detail::allocation_deleter_storage<Allocator>;
		using pointer = typename std::allocator_traits<Allocator>::pointer;
		using allocator_type = Allocator;

		constexpr allocation_deleter() noexcept( std::is_nothrow_default_constructible_v<Allocator> ) = default;

		constexpr allocation_deleter(
			const Allocator& alloc
		) noexcept( std::is_nothrow_copy_constructible_v<Allocator> )
			: storage_base( alloc )
		{
		}

		template <typename U>
			requires(
				!std::same_as<U, Allocator>
				&& std::same_as<
					std::remove_cv_t<typename std::allocator_traits<U>::value_type>,
					std::remove_cv_t<typename std::allocator_traits<Allocator>::value_type>>
				&& std::convertible_to<const U&, Allocator>
			)
		constexpr allocation_deleter(
			const allocation_deleter<U>& other
		) noexcept( std::is_nothrow_constructible_v<Allocator, const U&> )
			: storage_base( other.get_allocator() )
		{
		}

		using storage_base::get_allocator;

		constexpr void operator()( pointer ptr ) const noexcept
		{
			allocator_delete( get_allocator(), ptr );
		}
	};

	/// @brief Creates a @c std::unique_ptr owning a @p T allocated and constructed via an allocator.
	/// @details Like @c std::make_unique but uses @p allocator for allocation and construction, returning a unique
	/// pointer whose deleter is an @ref allocation_deleter. Array types are not supported.
	/// @tparam T The type to allocate and construct.
	/// @tparam Allocator The allocator type, rebound to @p T internally.
	/// @tparam Args The constructor argument types.
	/// @param allocator The allocator to allocate and construct with.
	/// @param args The arguments forwarded to the constructor of @p T.
	/// @return A @c std::unique_ptr owning the constructed object with an allocator-aware deleter.
	template <typename T, typename Allocator, typename... Args>
	[[nodiscard]] constexpr auto allocate_unique( const Allocator& allocator, Args&&... args )
	{
		static_assert( !std::is_array_v<T>, "allocate_unique does not support array types" );
		using alloc = typename std::allocator_traits<Allocator>::template rebind_alloc<T>;
		return std::unique_ptr<T, allocation_deleter<alloc>>(
			allocator_new<T>( allocator, std::forward<Args>( args )... ),
			allocation_deleter<alloc>{ alloc{ allocator } }
		);
	}
}
