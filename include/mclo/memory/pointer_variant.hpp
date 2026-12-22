#pragma once

#include "mclo/debug/assert.hpp"
#include "mclo/memory/tagged_ptr.hpp"
#include "mclo/meta/count.hpp"
#include "mclo/meta/index_of.hpp"
#include "mclo/meta/nth_type.hpp"
#include "mclo/meta/type_list.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <type_traits>
#include <utility>

namespace mclo
{
	/// @brief A non-owning variant over pointers to one of several alternative types, stored in a single word.
	/// @details Holds a pointer to exactly one of @p Ts at a time. The active alternative's index is packed into the
	/// pointer's spare bits via @ref tagged_ptr, so the whole variant is the size of a single pointer with
	/// no extra discriminant. The pointee is not owned; lifetime management is the caller's responsibility.
	/// @tparam Ts The alternative pointee types. There must be at least one and few enough that the index fits in the
	/// available tag bits. Non-standard-layout alternatives contribute no alignment bits because a base subobject
	/// can have weaker alignment than the complete object.
	/// @pre Stored pointers must have the upper bits reserved by @ref tagged_ptr clear.
	template <typename... Ts>
	class pointer_variant
	{
	public:
		/// @brief The number of alternative types.
		static constexpr std::size_t size = sizeof...( Ts );

	private:
		static constexpr std::size_t alignment =
			std::min( { ( std::is_standard_layout_v<Ts> ? alignof( Ts ) : std::size_t{ 1 } )... } );
		using erased_type = std::conditional_t<( std::is_volatile_v<Ts> || ... ), volatile void, void>;
		using raw_type = std::conditional_t<( std::is_const_v<Ts> || ... ), const erased_type, erased_type>;
		using ptr_type = tagged_ptr<raw_type, std::uint8_t, alignment>;

		static_assert( size > 0, "Must have at least one alternative" );
		static_assert(
			size <= 256 && ptr_type::can_store_tag( static_cast<std::uint8_t>( size - 1 ) ),
			"Too many alternatives in pointer_variant"
		);

		using ptr_alternatives = meta::type_list<Ts...>;

		template <typename T>
		static constexpr std::uint8_t tag_v = static_cast<std::uint8_t>( meta::index_of_v<T, ptr_alternatives> );

	public:
		/// @brief The alternative type at the given index.
		template <std::size_t Index>
		using alternative_t = meta::nth<Index, ptr_alternatives>;

		/// @brief Constructs an empty variant holding a null pointer of the first alternative.
		constexpr pointer_variant() noexcept = default;

		/// @brief Constructs holding @p ptr, deducing the active alternative from @p T.
		/// @param ptr The pointer to store. @p T must appear in @p Ts exactly once.
		template <typename T>
			requires( meta::count_v<T, ptr_alternatives> == 1 )
		explicit pointer_variant( T* const ptr ) noexcept
			: m_ptr( ptr, tag_v<T> )
		{
		}

		/// @brief Constructs holding @p ptr as the alternative at the explicit @p Index.
		/// @param ptr The pointer to store; its type must match the alternative at @p Index.
		template <typename T, std::size_t Index>
			requires( Index < size && std::same_as<T, alternative_t<Index>> )
		explicit pointer_variant( std::in_place_index_t<Index>, T* const ptr ) noexcept
			: m_ptr( ptr, static_cast<std::uint8_t>( Index ) )
		{
		}

		/// @brief Stores @p ptr, switching the active alternative to @p T.
		/// @param ptr The pointer to store. @p T must appear in @p Ts exactly once.
		template <typename T>
			requires( meta::count_v<T, ptr_alternatives> == 1 )
		pointer_variant& operator=( T* const ptr ) noexcept
		{
			emplace( ptr );
			return *this;
		}

		/// @brief Returns the index of the currently active alternative.
		[[nodiscard]] constexpr std::size_t index() const noexcept
		{
			const std::size_t idx = m_ptr.tag();
			MCLO_ASSUME( idx < size, "Active alternative index out of range" );
			return idx;
		}

		/// @brief Returns true if @p T is the currently active alternative.
		/// @details @p T must appear in @p Ts exactly once.
		template <typename T>
		[[nodiscard]] constexpr bool holds_alternative() const noexcept
		{
			static_assert(
				meta::count_v<T, ptr_alternatives> == 1,
				"holds_alternative is only valid to use if T appears in the alternative types exactly once"
			);
			return index() == tag_v<T>;
		}

		/// @brief Stores @p ptr, switching the active alternative to @p T.
		/// @param ptr The pointer to store. @p T must appear in @p Ts exactly once.
		template <typename T>
			requires( meta::count_v<T, ptr_alternatives> == 1 )
		void emplace( T* const ptr ) noexcept
		{
			m_ptr.reset( ptr, tag_v<T> );
		}

		/// @brief Stores @p ptr as the alternative at the explicit @p Index.
		/// @param ptr The pointer to store; its type must match the alternative at @p Index.
		template <std::size_t Index>
		void emplace( alternative_t<Index>* const ptr ) noexcept
		{
			static_assert( Index < size, "Index out of range of alternatives" );
			m_ptr.reset( ptr, static_cast<std::uint8_t>( Index ) );
		}

		/// @brief Returns true if the stored pointer is non-null.
		[[nodiscard]] constexpr explicit operator bool() const noexcept
		{
			return static_cast<bool>( m_ptr );
		}

		/// @brief Returns a void pointer retaining all cv-qualifiers present among the alternatives.
		[[nodiscard]] raw_type* get_raw() noexcept
		{
			return m_ptr.get();
		}
		/// @brief Returns a const void pointer, also volatile if any alternative is volatile.
		[[nodiscard]] const raw_type* get_raw() const noexcept
		{
			return m_ptr.get();
		}

		/// @brief Returns the stored pointer as a @c T*.
		/// @details @p T must appear in @p Ts exactly once.
		/// @pre @p T must be the active alternative.
		template <typename T>
		[[nodiscard]] T* get() noexcept
		{
			static_assert(
				meta::count_v<T, ptr_alternatives> == 1,
				"Type based get is only valid to use if T appears in the alternative types exactly once"
			);
			MCLO_DEBUG_ASSERT( index() == tag_v<T>, "Variant does not currently hold alternative" );
			return cast_to<T>( get_raw() );
		}
		/// @brief Returns the stored pointer as a @c const T*.
		/// @details @p T must appear in @p Ts exactly once.
		/// @pre @p T must be the active alternative.
		template <typename T>
		[[nodiscard]] const T* get() const noexcept
		{
			static_assert(
				meta::count_v<T, ptr_alternatives> == 1,
				"Type based get is only valid to use if T appears in the alternative types exactly once"
			);
			MCLO_DEBUG_ASSERT( index() == tag_v<T>, "Variant does not currently hold alternative" );
			return cast_to<const T>( get_raw() );
		}

		/// @brief Returns the stored pointer as the alternative type at @p Index.
		/// @pre @p Index must be the active alternative.
		template <std::size_t Index>
		[[nodiscard]] alternative_t<Index>* get() noexcept
		{
			static_assert( Index < size, "Index out of range of alternatives" );
			MCLO_DEBUG_ASSERT( index() == Index, "Variant does not currently hold alternative" );
			return cast_to<alternative_t<Index>>( get_raw() );
		}
		/// @brief Returns the stored pointer as a const pointer to the alternative type at @p Index.
		/// @pre @p Index must be the active alternative.
		template <std::size_t Index>
		[[nodiscard]] const alternative_t<Index>* get() const noexcept
		{
			static_assert( Index < size, "Index out of range of alternatives" );
			MCLO_DEBUG_ASSERT( index() == Index, "Variant does not currently hold alternative" );
			return cast_to<const alternative_t<Index>>( get_raw() );
		}

		/// @brief Returns the stored pointer as a @c T* if @p T is active, otherwise @c nullptr.
		/// @details @p T must appear in @p Ts exactly once.
		template <typename T>
		[[nodiscard]] T* get_if() noexcept
		{
			static_assert(
				meta::count_v<T, ptr_alternatives> == 1,
				"Type based get_if is only valid to use if T appears in the alternative types exactly once"
			);
			return index() == tag_v<T> ? cast_to<T>( get_raw() ) : nullptr;
		}
		/// @brief Returns the stored pointer as a @c const T* if @p T is active, otherwise @c nullptr.
		/// @details @p T must appear in @p Ts exactly once.
		template <typename T>
		[[nodiscard]] const T* get_if() const noexcept
		{
			static_assert(
				meta::count_v<T, ptr_alternatives> == 1,
				"Type based get_if is only valid to use if T appears in the alternative types exactly once"
			);
			return index() == tag_v<T> ? cast_to<const T>( get_raw() ) : nullptr;
		}

		/// @brief Returns the stored pointer at @p Index if active, otherwise @c nullptr.
		template <std::size_t Index>
		[[nodiscard]] alternative_t<Index>* get_if() noexcept
		{
			static_assert( Index < size, "Index out of range of alternatives" );
			return index() == Index ? cast_to<alternative_t<Index>>( get_raw() ) : nullptr;
		}
		/// @brief Returns a const pointer to the alternative at @p Index if active, otherwise @c nullptr.
		template <std::size_t Index>
		[[nodiscard]] const alternative_t<Index>* get_if() const noexcept
		{
			static_assert( Index < size, "Index out of range of alternatives" );
			return index() == Index ? cast_to<const alternative_t<Index>>( get_raw() ) : nullptr;
		}

		/// @brief Invokes @p func with the stored pointer typed as the active alternative.
		/// @param func A callable accepting a pointer to any of the alternative types.
		/// @return The result of invoking @p func on the active alternative.
		template <typename Func>
			requires( std::invocable<Func, Ts*> && ... )
		decltype( auto ) visit( Func&& func ) noexcept( ( std::is_nothrow_invocable_v<Func, Ts*> && ... ) )
		{
			constexpr bool is_nothrow = ( std::is_nothrow_invocable_v<Func, Ts*> && ... );
			using return_type = std::invoke_result_t<Func, alternative_t<0>*>;
			static_assert(
				( std::same_as<return_type, std::invoke_result_t<Func, Ts*>> && ... ),
				"Visitor must return the same type for all alternatives"
			);
			using dispatch_fn = return_type ( * )( Func&&, const raw_type* ) noexcept( is_nothrow );
			static constexpr std::array<dispatch_fn, size> func_table{
				&dispatch<is_nothrow, return_type, Ts, Func>...
			};
			return std::invoke( func_table[ index() ], std::forward<Func>( func ), get_raw() );
		}
		/// @brief Invokes @p func with the stored pointer typed as a const pointer to the active alternative.
		/// @param func A callable accepting a const pointer to any of the alternative types.
		/// @return The result of invoking @p func on the active alternative.
		template <typename Func>
			requires( std::invocable<Func, const Ts*> && ... )
		decltype( auto ) visit( Func&& func ) const noexcept( ( std::is_nothrow_invocable_v<Func, const Ts*> && ... ) )
		{
			constexpr bool is_nothrow = ( std::is_nothrow_invocable_v<Func, const Ts*> && ... );
			using return_type = std::invoke_result_t<Func, const alternative_t<0>*>;
			static_assert(
				( std::same_as<return_type, std::invoke_result_t<Func, const Ts*>> && ... ),
				"Visitor must return the same type for all alternatives"
			);
			using dispatch_fn = return_type ( * )( Func&&, const raw_type* ) noexcept( is_nothrow );
			static constexpr std::array<dispatch_fn, size> func_table{
				&dispatch<is_nothrow, return_type, const Ts, Func>...
			};
			return std::invoke( func_table[ index() ], std::forward<Func>( func ), get_raw() );
		}

		/// @brief Compares two variants for equality of both active alternative index and stored pointer.
		[[nodiscard]] friend constexpr bool operator==(
			const pointer_variant& lhs, const pointer_variant& rhs
		) noexcept = default;

		/// @brief Swaps the contents with another variant.
		constexpr void swap( pointer_variant& other ) noexcept
		{
			m_ptr.swap( other.m_ptr );
		}

		/// @brief Swaps two variants.
		friend constexpr void swap( pointer_variant& lhs, pointer_variant& rhs ) noexcept
		{
			lhs.swap( rhs );
		}

	private:
		friend struct std::hash<pointer_variant>;

		template <typename T>
		[[nodiscard]] static constexpr T* cast_to( const raw_type* ptr ) noexcept
		{
			return const_cast<T*>( static_cast<std::add_cv_t<T>*>( ptr ) );
		}

		template <bool IsNothrow, typename Return, typename T, typename Func>
		static constexpr Return dispatch( Func&& func, const raw_type* const ptr ) noexcept( IsNothrow )
		{
			return std::invoke( std::forward<Func>( func ), cast_to<T>( ptr ) );
		}

		ptr_type m_ptr;
	};
}

template <typename... Ts>
struct std::hash<mclo::pointer_variant<Ts...>>
{
	[[nodiscard]] std::size_t operator()( const mclo::pointer_variant<Ts...>& variant ) const noexcept
	{
		return std::hash<typename mclo::pointer_variant<Ts...>::ptr_type>{}( variant.m_ptr );
	}
};
