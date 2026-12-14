#pragma once

#include "mclo/strong_type/type.hpp"

#include "mclo/platform/cpp_feature_compat.hpp"

#include <concepts>
#include <cstddef>
#include <functional>

namespace mclo::strong_type
{
	/// @brief Mixin that opts a strong type into hashing.
	/// @details Enables the std::hash specialization, delegating to the underlying value's hash.
	struct hashable
	{
		template <typename Derived>
		struct mixin
		{
		};
	};
}

namespace std
{
	template <typename Wrapped, typename Tag, typename... Mixins>
		requires( mclo::strong_type::
					  has_mixin<mclo::strong_type::type<Wrapped, Tag, Mixins...>, mclo::strong_type::hashable>
				  && requires( const Wrapped& value ) {
						 { std::hash<Wrapped>{}( value ) } -> std::convertible_to<std::size_t>;
					 } )
	struct hash<mclo::strong_type::type<Wrapped, Tag, Mixins...>>
	{
		[[nodiscard]] MCLO_STATIC_CALL_OPERATOR std::size_t operator()(
			const mclo::strong_type::type<Wrapped, Tag, Mixins...>& object
		) MCLO_CONST_CALL_OPERATOR noexcept( noexcept( std::hash<Wrapped>{}( object.value ) ) )
		{
			return std::hash<Wrapped>{}( object.value );
		}
	};
}
