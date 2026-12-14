#pragma once

#include <type_traits>

namespace mclo::strong_type
{
	/// @brief Mixin that adds pre and post increment (operator++).
	struct incrementable
	{
		template <typename Derived>
		struct mixin
		{
			friend constexpr Derived& operator++( Derived& self ) noexcept( noexcept( ++self.value ) )
				requires requires( typename Derived::value_type& v ) { ++v; }
			{
				++self.value;
				return self;
			}
			friend constexpr Derived operator++( Derived& self, int ) noexcept(
				noexcept( Derived( self ) ) && noexcept( ++self.value )
			)
				requires(
					std::is_copy_constructible_v<typename Derived::value_type>
					&& requires( typename Derived::value_type& v ) { ++v; }
				)
			{
				Derived old( self );
				++self.value;
				return old;
			}
		};
	};
}
