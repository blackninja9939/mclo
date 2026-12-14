#pragma once

#include "mclo/strong_type/equality_comparable.hpp"
#include "mclo/strong_type/type.hpp"

#include "mclo/utility/synth_three_way.hpp"

namespace mclo::strong_type
{
	/// @brief Mixin that adds homogeneous ordering via operator<=> along with equality.
	/// @details Provides the full set of relational operators and equality. The spaceship operator is synthesised via
	/// mclo::synth_three_way, so it also works for value types that only provide operator< (yielding
	/// std::weak_ordering) as well as those with a native operator<=>. Composes cleanly with @c equality_comparable and
	/// @c regular by disabling its own @c operator== when @c equality_comparable is already present.
	struct ordered
	{
		template <typename Derived>
		struct mixin
		{
			[[nodiscard]] friend constexpr auto operator<=>( const Derived& lhs, const Derived& rhs ) noexcept(
				noexcept( synth_three_way{}( lhs.value, rhs.value ) )
			)
				requires requires( const typename Derived::value_type& a, const typename Derived::value_type& b ) {
					synth_three_way{}( a, b );
				}
			{
				return synth_three_way{}( lhs.value, rhs.value );
			}
			[[nodiscard]] friend constexpr bool operator==( const Derived& lhs, const Derived& rhs ) noexcept(
				noexcept( lhs.value == rhs.value )
			)
				requires(
					!has_mixin<Derived, equality_comparable>
					&& requires( const typename Derived::value_type& a, const typename Derived::value_type& b ) {
						   { a == b } -> std::convertible_to<bool>;
					   }
				)
			{
				return lhs.value == rhs.value;
			}
		};
	};

	/// @brief Parameterised mixin that adds heterogeneous ordering and equality against another type.
	/// @details Adds operator<=> and operator== comparing the wrapped value directly against a T, with the reversed and
	/// relational operators synthesised by the compiler. The spaceship operator uses mclo::synth_three_way so it also
	/// supports value types offering only operator<. T is compared against the underlying value, not against a
	/// T::value, so to compare against another strong type target its underlying type or make that type implicitly
	/// convertible. Composes cleanly with @c equality_comparable_with<T>. Avoid pairing with @c implicitly_convertible
	/// against the same T to prevent ambiguity.
	/// @tparam T The type to compare the wrapped value against.
	template <typename T>
	struct ordered_with
	{
		template <typename Derived>
		struct mixin
		{
			[[nodiscard]] friend constexpr auto operator<=>( const Derived& lhs, const T& rhs ) noexcept(
				noexcept( synth_three_way{}( lhs.value, rhs ) )
			)
				requires requires( const typename Derived::value_type& a, const T& b ) { synth_three_way{}( a, b ); }
			{
				return synth_three_way{}( lhs.value, rhs );
			}
			[[nodiscard]] friend constexpr bool operator==( const Derived& lhs, const T& rhs ) noexcept(
				noexcept( lhs.value == rhs )
			)
				requires(
					!has_mixin<Derived, equality_comparable_with<T>>
					&& requires( const typename Derived::value_type& a, const T& b ) {
						   { a == b } -> std::convertible_to<bool>;
					   }
				)
			{
				return lhs.value == rhs;
			}
		};
	};
}
