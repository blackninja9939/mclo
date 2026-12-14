#pragma once

#include "mclo/concepts/derived_from.hpp"
#include "mclo/debug/assert.hpp"
#include "mclo/enum/enum_size.hpp"

#include <bit>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <type_traits>
#include <utility>

namespace mclo
{
	namespace detail
	{
		template <typename Trait, typename Storage, typename T>
		concept small_optional_trait = std::equality_comparable<Storage>
			&& std::is_nothrow_copy_constructible_v<Storage> && std::is_nothrow_copy_assignable_v<Storage>
			&& std::is_nothrow_swappable_v<Storage> && requires( const Storage storage, const T value ) {
				   { Trait::sentinel_value } noexcept -> std::same_as<const Storage&>;
				   { Trait::to_storage( value ) } noexcept -> std::same_as<Storage>;
				   { Trait::from_storage( storage ) } noexcept -> std::same_as<T>;
			   };
	}

	/// @brief Requirements for @c small_optional storage and conversions.
	/// @details Traits must define @c storage_type, a static constexpr @c sentinel_value of that type, and
	/// noexcept static functions @c to_storage(T) and @c from_storage(storage_type) returning the storage and value
	/// types respectively. Storage must support comparison with the sentinel, and supported values must
	/// round-trip through the conversions unchanged.
	/// @tparam Trait The traits type to check.
	/// @tparam T The value type stored by @c small_optional.
	template <typename Trait, typename T>
	concept small_optional_trait = requires {
		typename Trait::storage_type;
		requires detail::small_optional_trait<Trait, typename Trait::storage_type, T>;
	};

	/// @brief Uses static casts for conversions and reserves @p Sentinel for the empty state.
	/// @details The storage type is deduced from @p Sentinel and may differ from @p T.
	/// @tparam T The value type stored by @c small_optional.
	/// @tparam Sentinel The storage value representing an empty optional.
	template <typename T, auto Sentinel>
	struct sentinel_small_optional_traits
	{
		/// @brief The representation used to store values and the empty sentinel.
		using storage_type = decltype( Sentinel );

		/// @brief The storage value representing an empty optional.
		static constexpr storage_type sentinel_value = Sentinel;

		/// @brief Converts a value to its storage representation.
		/// @param value The value to convert.
		/// @return The storage representation of @p value.
		[[nodiscard]] static constexpr storage_type to_storage( const T value ) noexcept
		{
			return static_cast<storage_type>( value );
		}

		/// @brief Converts a storage representation to its value.
		/// @param value The storage representation to convert.
		/// @return The value represented by @p value.
		[[nodiscard]] static constexpr T from_storage( const storage_type value ) noexcept
		{
			return static_cast<T>( value );
		}
	};

	/// @brief Reserves a floating-point bit pattern for the empty state.
	/// @details The storage type is deduced from @p Sentinel and must match the size of IEEE 754 type @p T.
	/// Uses @c std::bit_cast so the sentinel is compared by representation rather than floating-point equality.
	/// @tparam T The floating-point value type stored by @c small_optional.
	/// @tparam Sentinel The storage bit pattern representing an empty optional.
	template <std::floating_point T, auto Sentinel>
	struct float_small_optional_traits
	{
		/// @brief The representation used to store floating-point bits and the empty sentinel.
		using storage_type = decltype( Sentinel );

		static_assert( sizeof( T ) == sizeof( storage_type ) );
		static_assert( std::numeric_limits<T>::is_iec559 );

		/// @brief The storage bit pattern representing an empty optional.
		static constexpr storage_type sentinel_value = Sentinel;

		/// @brief Converts a floating-point value to its bit representation.
		/// @param value The value to convert.
		/// @return The bit representation of @p value.
		[[nodiscard]] static constexpr storage_type to_storage( const T value ) noexcept
		{
			return std::bit_cast<storage_type>( value );
		}

		/// @brief Converts a bit representation to its floating-point value.
		/// @param value The bit representation to convert.
		/// @return The floating-point value represented by @p value.
		[[nodiscard]] static constexpr T from_storage( const storage_type value ) noexcept
		{
			return std::bit_cast<T>( value );
		}
	};

	/// @brief Specialize to define or override a type's default @c small_optional traits.
	/// @details Specializations must satisfy @c small_optional_trait. Prefer inheriting from
	/// @c sentinel_small_optional_traits or @c float_small_optional_traits when applicable.
	/// @tparam T The value type stored by @c small_optional.
	template <typename T>
	struct default_small_optional_traits;

	/// @brief Reserves the maximum value of a non-boolean integral type for the empty state.
	/// @tparam T The integral value type stored by @c small_optional.
	template <std::integral T>
	struct default_small_optional_traits<T> : sentinel_small_optional_traits<T, std::numeric_limits<T>::max()>
	{
	};

	/// @brief Reserves a specific NaN bit pattern for an empty @c float optional.
	template <>
	struct default_small_optional_traits<float> : float_small_optional_traits<float, std::uint32_t{ 0x7fedcba9u }>
	{
	};

	/// @brief Reserves a specific NaN bit pattern for an empty @c double optional.
	template <>
	struct default_small_optional_traits<double>
		: float_small_optional_traits<double, std::uint64_t{ 0x7ff8fedcba987654ull }>
	{
	};

	/// @brief Reserves @c enum_size<T> for the empty state of an enum with a recognized size.
	/// @tparam T The enum type stored by @c small_optional.
	template <typename T>
		requires( std::is_enum_v<T> && has_enum_size<T> )
	struct default_small_optional_traits<T> : sentinel_small_optional_traits<T, enum_size<T>>
	{
	};

	/// @brief Stores @c bool as byte values 0 and 1, reserving 2 for the empty state.
	template <>
	struct default_small_optional_traits<bool> : sentinel_small_optional_traits<bool, std::uint8_t{ 2 }>
	{
	};

	/// @brief Reserves the maximum @c uintptr_t value, leaving @c nullptr available as a value.
	/// @tparam T The pointer type stored by @c small_optional.
	template <typename T>
		requires( std::is_pointer_v<T> )
	struct default_small_optional_traits<T> : default_small_optional_traits<std::uintptr_t>
	{
		/// @brief The traits providing the integer storage and sentinel.
		using base = default_small_optional_traits<std::uintptr_t>;

		/// @brief The integer representation used to store pointers.
		using storage_type = typename base::storage_type;

		/// @brief Converts a pointer to its integer representation.
		/// @param value The pointer to convert.
		/// @return The integer representation of @p value.
		[[nodiscard]] static storage_type to_storage( const T value ) noexcept
		{
			return base::to_storage( reinterpret_cast<storage_type>( value ) );
		}

		/// @brief Converts an integer representation to its pointer value.
		/// @param value The integer representation to convert.
		/// @return The pointer represented by @p value.
		[[nodiscard]] static T from_storage( const storage_type value ) noexcept
		{
			return reinterpret_cast<T>( base::from_storage( value ) );
		}
	};

	/// @brief A compact optional that reserves one storage representation for the empty state.
	/// @details Stores @c Traits::storage_type and converts through @c Traits::to_storage and
	/// @c Traits::from_storage. Values converting to the sentinel cannot be stored; value access returns @p T
	/// by value. Specialize @c default_small_optional_traits for type-wide defaults, or pass @p Traits to
	/// customize a specific use.
	/// @tparam T The stored value type.
	/// @tparam Traits The traits type satisfying @c small_optional_trait<Traits,T>.
	template <typename T, small_optional_trait<T> Traits = default_small_optional_traits<T>>
	class small_optional
	{
	public:
		/// @brief The value type held by the optional.
		using value_type = T;

		/// @brief The traits type controlling storage and sentinel representation.
		using traits_type = Traits;

		/// @brief The representation used to store the value or empty sentinel.
		using storage_type = typename Traits::storage_type;

		/// @brief Constructs an empty optional.
		constexpr small_optional() noexcept = default;

		/// @brief Constructs an empty optional from @c std::nullopt.
		constexpr small_optional( const std::nullopt_t ) noexcept
		{
		}

		/// @brief Constructs an optional holding a value.
		/// @param value The value to store.
		/// @pre The value must not convert to the sentinel.
		constexpr small_optional( const value_type value ) noexcept
			: m_value{ Traits::to_storage( value ) }
		{
			MCLO_DEBUG_ASSERT( has_value(), "Constructed small_optional with its sentinel value" );
		}

		/// @brief Copies the value or empty state of another optional.
		/// @param other The optional to copy.
		constexpr small_optional( const small_optional& other ) noexcept = default;

		/// @brief Copies the value or empty state of another optional.
		/// @param other The optional to copy.
		/// @return A reference to this optional.
		constexpr small_optional& operator=( const small_optional& other ) noexcept = default;

		/// @brief Moves the value or empty state of another optional.
		/// @param other The optional to move from.
		constexpr small_optional( small_optional&& other ) noexcept = default;

		/// @brief Move assigns from another optional.
		/// @param other The optional to move from.
		/// @return A reference to this optional.
		constexpr small_optional& operator=( small_optional&& other ) noexcept = default;

		/// @brief Resets the optional to the empty state from @c std::nullopt.
		/// @return A reference to this optional.
		constexpr small_optional& operator=( const std::nullopt_t ) noexcept
		{
			reset();
			return *this;
		}

		/// @brief Assigns a value to the optional.
		/// @param value The value to store.
		/// @return A reference to this optional.
		/// @pre The value must not convert to the sentinel.
		constexpr small_optional& operator=( const value_type value ) noexcept
		{
			emplace( value );
			return *this;
		}

		/// @brief Checks whether the optional holds a value.
		/// @return @c true if a value is held, otherwise @c false.
		[[nodiscard]] constexpr explicit operator bool() const noexcept
		{
			return has_value();
		}

		/// @brief Returns the stored representation, including the sentinel when empty.
		/// @return A reference to the underlying storage.
		[[nodiscard]] constexpr const storage_type& raw_value() const noexcept
		{
			return m_value;
		}

		/// @brief Checks whether the optional holds a value.
		/// @return @c true if the storage does not equal the sentinel.
		[[nodiscard]] constexpr bool has_value() const noexcept
		{
			return m_value != Traits::sentinel_value;
		}

		/// @brief Returns the held value by value, throwing if empty.
		/// @return The held value.
		/// @throws std::bad_optional_access if the optional is empty.
		[[nodiscard]] constexpr value_type value() const
		{
			if ( !has_value() )
			{
				throw std::bad_optional_access();
			}
			return Traits::from_storage( m_value );
		}

		/// @brief Returns the held value, or a default if empty.
		/// @param default_value The value to return if the optional is empty.
		/// @return The held value if present, otherwise @p default_value.
		[[nodiscard]] constexpr value_type value_or( const value_type default_value ) const noexcept
		{
			return has_value() ? Traits::from_storage( m_value ) : default_value;
		}

		/// @brief Returns the held value by value without throwing.
		/// @return The held value.
		/// @pre The optional must hold a value.
		[[nodiscard]] constexpr value_type operator*() const noexcept
		{
			MCLO_DEBUG_ASSERT( has_value(), "small_optional should have a value to access" );
			return Traits::from_storage( m_value );
		}

		/// @brief Resets the optional to the empty state.
		constexpr void reset() noexcept
		{
			m_value = Traits::sentinel_value;
		}

		/// @brief Constructs and stores a value from the given arguments.
		/// @tparam Ts The types of the constructor arguments.
		/// @param args The arguments forwarded to construct the value.
		/// @pre The constructed value must not convert to the sentinel.
		template <typename... Ts>
			requires std::constructible_from<value_type, Ts...>
		constexpr void emplace( Ts&&... args ) noexcept( std::is_nothrow_constructible_v<value_type, Ts...> )
		{
			m_value = Traits::to_storage( value_type( std::forward<Ts>( args )... ) );
			MCLO_DEBUG_ASSERT( has_value(), "Assigned small_optional its sentinel value" );
		}

		/// @brief Swaps the contents of two optionals.
		/// @param other The optional to swap with.
		constexpr void swap( small_optional& other ) noexcept
		{
			using std::swap;
			swap( m_value, other.m_value );
		}

		/// @brief Swaps the contents of two optionals.
		/// @param lhs The first optional.
		/// @param rhs The second optional.
		friend constexpr void swap( small_optional& lhs, small_optional& rhs ) noexcept
		{
			lhs.swap( rhs );
		}

	private:
		storage_type m_value = Traits::sentinel_value;
	};

	/// @brief Compares two optionals for equality.
	/// @details Two empty optionals are equal, an empty and a non-empty optional are unequal, and two non-empty
	/// optionals are equal if their values are equal, regardless of their storage traits.
	/// @tparam T The first optional's value type.
	/// @tparam Traits The first optional's storage traits.
	/// @tparam U The second optional's value type.
	/// @tparam OtherTraits The second optional's storage traits.
	/// @param lhs The first optional.
	/// @param rhs The second optional.
	/// @return @c true if the optionals are equal.
	template <typename T, typename Traits, std::equality_comparable_with<T> U, typename OtherTraits>
	[[nodiscard]] constexpr bool operator==(
		const small_optional<T, Traits>& lhs, const small_optional<U, OtherTraits>& rhs
	) noexcept( noexcept( *lhs == *rhs ) )
	{
		const bool lhs_has_value = lhs.has_value();
		const bool rhs_has_value = rhs.has_value();
		if ( lhs_has_value && rhs_has_value )
		{
			return *lhs == *rhs;
		}

		return lhs_has_value == rhs_has_value;
	}

	/// @brief Three way compares two optionals.
	/// @details An empty optional orders before any non-empty optional; two non-empty optionals compare by value.
	/// @tparam T The first optional's value type.
	/// @tparam Traits The first optional's storage traits.
	/// @tparam U The second optional's value type.
	/// @tparam OtherTraits The second optional's storage traits.
	/// @param lhs The first optional.
	/// @param rhs The second optional.
	/// @return The ordering of @p lhs relative to @p rhs.
	template <typename T, typename Traits, std::three_way_comparable_with<T> U, typename OtherTraits>
	[[nodiscard]] constexpr std::compare_three_way_result_t<T, U> operator<=>(
		const small_optional<T, Traits>& lhs, const small_optional<U, OtherTraits>& rhs
	) noexcept( noexcept( *lhs <=> *rhs ) )
	{
		const bool lhs_has_value = lhs.has_value();
		const bool rhs_has_value = rhs.has_value();
		if ( lhs_has_value && rhs_has_value )
		{
			return *lhs <=> *rhs;
		}

		return lhs_has_value <=> rhs_has_value;
	}

	/// @brief Checks whether an optional is empty by comparing against @c std::nullopt.
	/// @tparam T The optional's value type.
	/// @tparam Traits The optional's storage traits.
	/// @param lhs The optional to check.
	/// @param rhs The empty-state tag.
	/// @return @c true if the optional is empty.
	template <typename T, typename Traits>
	[[nodiscard]] constexpr bool operator==(
		const small_optional<T, Traits>& lhs, [[maybe_unused]] const std::nullopt_t rhs
	) noexcept
	{
		return !lhs.has_value();
	}

	/// @brief Three way compares an optional against @c std::nullopt.
	/// @details An empty optional is equivalent to @c std::nullopt; a non-empty optional orders after it.
	/// @tparam T The optional's value type.
	/// @tparam Traits The optional's storage traits.
	/// @param lhs The optional to compare.
	/// @param rhs The empty-state tag.
	/// @return The ordering of @p lhs relative to @c std::nullopt.
	template <typename T, typename Traits>
	[[nodiscard]] constexpr std::strong_ordering operator<=>(
		const small_optional<T, Traits>& lhs, [[maybe_unused]] const std::nullopt_t rhs
	) noexcept
	{
		return lhs.has_value() <=> false;
	}

	/// @brief Compares an optional against a bare value for equality.
	/// @details An empty optional is never equal to a value; a non-empty optional is equal if its value compares
	/// equal to @p rhs.
	/// @tparam T The optional's value type.
	/// @tparam Traits The optional's storage traits.
	/// @tparam U The type of the bare value.
	/// @param lhs The optional to compare.
	/// @param rhs The bare value to compare.
	/// @return @c true if the optional holds a value equal to @p rhs.
	template <typename T, typename Traits, typename U>
		requires(
			!mclo::derived_from_specialization<U, mclo::small_optional>
			&& !std::same_as<std::remove_cvref_t<U>, std::nullopt_t> && std::equality_comparable_with<T, U>
		)
	[[nodiscard]] constexpr bool operator==( const small_optional<T, Traits>& lhs, const U& rhs ) noexcept(
		noexcept( *lhs == rhs )
	)
	{
		if ( lhs )
		{
			return *lhs == rhs;
		}
		return false;
	}

	/// @brief Three way compares an optional against a bare value.
	/// @details An empty optional orders before any value; a non-empty optional compares its value against @p rhs.
	/// @tparam T The optional's value type.
	/// @tparam Traits The optional's storage traits.
	/// @tparam U The type of the bare value.
	/// @param lhs The optional to compare.
	/// @param rhs The bare value to compare.
	/// @return The ordering of @p lhs relative to @p rhs.
	template <typename T, typename Traits, typename U>
		requires(
			!mclo::derived_from_specialization<U, mclo::small_optional>
			&& !std::same_as<std::remove_cvref_t<U>, std::nullopt_t> && std::three_way_comparable_with<T, U>
		)
	[[nodiscard]] constexpr std::compare_three_way_result_t<T, U> operator<=>(
		const small_optional<T, Traits>& lhs, const U& rhs
	) noexcept( noexcept( *lhs <=> rhs ) )
	{
		if ( lhs )
		{
			return *lhs <=> rhs;
		}
		return std::strong_ordering::less;
	}
}

/// @brief Hashes a compact optional using its value, or zero when empty.
/// @tparam T The optional's value type.
/// @tparam Traits The optional's storage traits.
template <typename T, typename Traits>
	requires requires( const T& v ) {
		{ std::hash<T>{}( v ) } -> std::convertible_to<std::size_t>;
	}
struct std::hash<mclo::small_optional<T, Traits>>
{
	/// @brief Computes the hash of an optional.
	/// @param value The optional to hash.
	/// @return The hash of the held value, or zero if empty.
	[[nodiscard]] std::size_t operator()( const mclo::small_optional<T, Traits>& value ) const noexcept(
		noexcept( std::hash<T>{}( *value ) )
	)
	{
		return value ? std::hash<T>{}( *value ) : std::size_t{ 0 };
	}
};
