#pragma once

#include "mclo/platform/cpp_feature_compat.hpp"
#include "mclo/random/seed_mixing.hpp"
#include "mclo/utility/constexpr_hash.hpp"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>
#include <type_traits>

namespace mclo
{
	/// @brief A salted, constant-evaluation capable hasher for composing minimal perfect hash keys.
	/// @details Write each field in the same order for equivalent keys. The salt seeds a 64-bit FNV-1a accumulator.
	/// @ref finish diffuses all 64 bits before reducing the result to @c std::size_t, even on 32-bit targets.
	class mph_hasher
	{
	public:
		/// @brief Starts a hash for the current placement attempt.
		/// @param salt The salt supplied to @ref mph_hash.
		explicit constexpr mph_hasher( const std::size_t salt ) noexcept
			: m_hash( detail::fnva1_offset_basis_64 ^ salt )
		{
		}

		/// @brief Appends an integer field.
		/// @param value The field to mix into the hash.
		constexpr void write( const std::uint64_t value ) noexcept
		{
			// Full-width FNV steps would let matching top bits in consecutive fields cancel for every salt.
			write_chunk( static_cast<std::uint32_t>( value ) );
			write_chunk( static_cast<std::uint32_t>( value >> 32 ) );
		}

		/// @brief Appends a length-prefixed string so adjacent string fields remain distinguishable.
		/// @param value The string to mix into the hash.
		constexpr void write( const std::string_view value ) noexcept
		{
			write( value.size() );
			for ( const char c : value )
			{
				write_chunk( static_cast<unsigned char>( c ) );
			}
		}

		/// @brief Finalises the hash without modifying the accumulated state.
		/// @return The mixed hash value.
		[[nodiscard]] constexpr std::size_t finish() const noexcept
		{
			return static_cast<std::size_t>( avalanche_bits( m_hash ) );
		}

	private:
		constexpr void write_chunk( const std::uint32_t value ) noexcept
		{
			m_hash = ( m_hash ^ value ) * detail::fnva1_prime_64;
		}

		std::uint64_t m_hash;
	};

	/// @brief Customisation point providing a salted hash for keys of a minimal perfect hash container.
	/// @details Specialise @c mph_hash for custom keys, using @ref mph_hasher to combine multiple fields.
	/// The call operator takes a key and a salt, and must be usable in constant evaluation for constexpr tables.
	/// Integral and enum types, pointers, types convertible to @c std::string_view and @c std::optional are supported.
	/// @tparam T The key type to hash.
	/// @note Pointers, including character pointers, use identity rather than contents. Non-null pointer hashing
	/// requires runtime evaluation. Use @c std::string_view for text keys.
	template <typename T>
	struct mph_hash;

	template <typename T>
		requires( std::is_integral_v<T> || std::is_enum_v<T> )
	struct mph_hash<T>
	{
		MCLO_STATIC_CALL_OPERATOR constexpr std::size_t operator()(
			const T& value, const std::size_t salt
		) MCLO_CONST_CALL_OPERATOR noexcept
		{
			mph_hasher hasher( salt );
			hasher.write( static_cast<std::uint64_t>( value ) );
			return hasher.finish();
		}
	};

	template <typename T>
		requires( std::is_pointer_v<T> || std::is_null_pointer_v<T> )
	struct mph_hash<T>
	{
		MCLO_STATIC_CALL_OPERATOR constexpr std::size_t operator()(
			const T value, const std::size_t salt
		) MCLO_CONST_CALL_OPERATOR noexcept( noexcept( std::hash<std::remove_cv_t<T>>{}( value ) ) )
		{
			return mph_hash<std::size_t>{}( value != nullptr ? std::hash<std::remove_cv_t<T>>{}( value ) : 0, salt );
		}
	};

	template <typename T>
		requires(
			!std::is_pointer_v<T> && !std::is_null_pointer_v<T> && std::convertible_to<const T&, std::string_view>
		)
	struct mph_hash<T>
	{
		MCLO_STATIC_CALL_OPERATOR constexpr std::size_t operator()(
			const T& value, const std::size_t salt
		) MCLO_CONST_CALL_OPERATOR noexcept( noexcept( std::string_view( value ) ) )
		{
			mph_hasher hasher( salt );
			hasher.write( std::string_view( value ) );
			return hasher.finish();
		}
	};

	template <typename T>
	struct mph_hash<std::optional<T>>
	{
		MCLO_STATIC_CALL_OPERATOR constexpr std::size_t operator()(
			const std::optional<T>& value, const std::size_t salt
		) MCLO_CONST_CALL_OPERATOR noexcept( noexcept( static_cast<std::size_t>( mph_hash<T>{}( *value, salt ) ) ) )
		{
			const std::size_t seed = mph_hash<bool>{}( value.has_value(), salt );
			return value ? static_cast<std::size_t>( mph_hash<T>{}( *value, seed ) ) : seed;
		}
	};
}
