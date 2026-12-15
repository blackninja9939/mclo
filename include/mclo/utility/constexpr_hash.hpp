#pragma once

#include "mclo/platform/arch_detection.hpp"
#include "mclo/platform/compiler_detection.hpp"
#include "mclo/platform/cpp_feature_compat.hpp"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

namespace mclo
{
	namespace detail
	{
		template <typename Transform, typename T>
		concept constexpr_hash_transform = requires( const T& data, const Transform& transform ) {
			{ transform( data ) } -> std::convertible_to<std::size_t>;
		};

		// To avoid include <functional>
		struct identity
		{
			template <typename T>
			[[nodiscard]]
#ifdef MCLO_COMPILER_MSVC
			[[msvc::intrinsic]]
#endif
			MCLO_STATIC_CALL_OPERATOR constexpr T&& operator()( T&& value ) MCLO_CONST_CALL_OPERATOR noexcept
			{
				return std::forward<T>( value );
			}

			using is_transparent = int;
		};

		inline constexpr std::uint32_t fnva1_offset_basis_32 = 2166136261u;
		inline constexpr std::uint32_t fnva1_prime_32 = 16777619u;
		inline constexpr std::uint64_t fnva1_offset_basis_64 = 14695981039346656037ull;
		inline constexpr std::uint64_t fnva1_prime_64 = 1099511628211ull;

#if defined( MCLO_ARCH_64BIT )
		inline constexpr std::size_t fnva1_offset_basis = fnva1_offset_basis_64;
		inline constexpr std::size_t fnva1_prime = fnva1_prime_64;
#else
		inline constexpr std::size_t fnva1_offset_basis = fnva1_offset_basis_32;
		inline constexpr std::size_t fnva1_prime = fnva1_prime_32;
#endif
	}

	/// @brief Computes a hash over an array at compile time.
	/// @details A constexpr-friendly FNV-1a hash, suitable for hashing data during constant evaluation (e.g. building
	/// compile-time lookup tables). Each element is passed through @p transform before being mixed in.
	/// @tparam T The element type.
	/// @tparam Transform A callable mapping an element to a value convertible to @c std::size_t, defaulting to
	/// identity.
	/// @param data Pointer to the first element.
	/// @param size The number of elements.
	/// @param salt An additional value mixed into the final hash to vary the result.
	/// @param transform The per-element transform to apply before hashing.
	/// @return The computed hash.
	template <typename T, detail::constexpr_hash_transform<T> Transform = detail::identity>
	[[nodiscard]] constexpr std::size_t constexpr_hash(
		const T* data, const std::size_t size, const std::size_t salt = 0, Transform transform = {}
	) noexcept( std::is_nothrow_invocable_v<const Transform&, const T&> )
	{
		// Implemented as constexpr safe simple fnv-1a hash
		std::size_t hash = detail::fnva1_offset_basis;
		for ( std::size_t index = 0; index < size; ++index )
		{
			hash ^= static_cast<std::size_t>( transform( data[ index ] ) );
			hash *= detail::fnva1_prime;
		}
		hash ^= salt;
		hash *= detail::fnva1_prime;
		return hash;
	}
}
