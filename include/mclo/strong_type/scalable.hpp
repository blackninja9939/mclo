#pragma once

namespace mclo::strong_type
{
	/// @brief Parameterised mixin adding multiplication and division by a separate scalar type Scalar.
	/// @details Models scaling a strong value by a plain scalar, e.g. mclo::strong_type::type<double, struct tag,
	/// mclo::strong_type::scalable_with<double>> so that meters * 2.0 yields meters, without permitting the
	/// dimensionally meaningless strong * strong product that multipliable would allow. Multiplication is provided with
	/// the scalar on either side; division is only provided as Derived / Scalar. Compound assignment forms (operator*=
	/// and operator/=) are also generated.
	/// @tparam Scalar The scalar type the strong value can be scaled by.
	template <typename Scalar>
	struct scalable_with
	{
		template <typename Derived>
		struct mixin
		{
			[[nodiscard]] friend constexpr Derived operator*( const Derived& lhs, const Scalar& rhs ) noexcept(
				noexcept( Derived( static_cast<typename Derived::value_type>( lhs.value * rhs ) ) )
			)
				requires requires( const typename Derived::value_type& a, const Scalar& b ) {
					static_cast<typename Derived::value_type>( a * b );
				}
			{
				return Derived( static_cast<typename Derived::value_type>( lhs.value * rhs ) );
			}
			[[nodiscard]] friend constexpr Derived operator*( const Scalar& lhs, const Derived& rhs ) noexcept(
				noexcept( Derived( static_cast<typename Derived::value_type>( lhs * rhs.value ) ) )
			)
				requires requires( const Scalar& a, const typename Derived::value_type& b ) {
					static_cast<typename Derived::value_type>( a * b );
				}
			{
				return Derived( static_cast<typename Derived::value_type>( lhs * rhs.value ) );
			}
			[[nodiscard]] friend constexpr Derived operator/( const Derived& lhs, const Scalar& rhs ) noexcept(
				noexcept( Derived( static_cast<typename Derived::value_type>( lhs.value / rhs ) ) )
			)
				requires requires( const typename Derived::value_type& a, const Scalar& b ) {
					static_cast<typename Derived::value_type>( a / b );
				}
			{
				return Derived( static_cast<typename Derived::value_type>( lhs.value / rhs ) );
			}
			friend constexpr Derived& operator*=( Derived& lhs, const Scalar& rhs ) noexcept(
				noexcept( lhs.value *= rhs )
			)
				requires requires( typename Derived::value_type& a, const Scalar& b ) { a *= b; }
			{
				lhs.value *= rhs;
				return lhs;
			}
			friend constexpr Derived& operator/=( Derived& lhs, const Scalar& rhs ) noexcept(
				noexcept( lhs.value /= rhs )
			)
				requires requires( typename Derived::value_type& a, const Scalar& b ) { a /= b; }
			{
				lhs.value /= rhs;
				return lhs;
			}
		};
	};
}
