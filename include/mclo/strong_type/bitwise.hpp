#pragma once

#include "mclo/numeric/standard_integer_type.hpp"

namespace mclo::strong_type
{
	/// @brief Mixin that adds homogeneous bitwise operators (&, |, ^, ~), shifts by a standard integral amount (<<, >>)
	/// and their compound assignments.
	struct bitwise
	{
		template <typename Derived>
		struct mixin
		{
			[[nodiscard]] friend constexpr Derived operator&( const Derived& lhs, const Derived& rhs ) noexcept(
				noexcept( Derived( static_cast<typename Derived::value_type>( lhs.value & rhs.value ) ) )
			)
				requires requires( const typename Derived::value_type& a, const typename Derived::value_type& b ) {
					static_cast<typename Derived::value_type>( a & b );
				}
			{
				return Derived( static_cast<typename Derived::value_type>( lhs.value & rhs.value ) );
			}
			[[nodiscard]] friend constexpr Derived operator|( const Derived& lhs, const Derived& rhs ) noexcept(
				noexcept( Derived( static_cast<typename Derived::value_type>( lhs.value | rhs.value ) ) )
			)
				requires requires( const typename Derived::value_type& a, const typename Derived::value_type& b ) {
					static_cast<typename Derived::value_type>( a | b );
				}
			{
				return Derived( static_cast<typename Derived::value_type>( lhs.value | rhs.value ) );
			}
			[[nodiscard]] friend constexpr Derived operator^( const Derived& lhs, const Derived& rhs ) noexcept(
				noexcept( Derived( static_cast<typename Derived::value_type>( lhs.value ^ rhs.value ) ) )
			)
				requires requires( const typename Derived::value_type& a, const typename Derived::value_type& b ) {
					static_cast<typename Derived::value_type>( a ^ b );
				}
			{
				return Derived( static_cast<typename Derived::value_type>( lhs.value ^ rhs.value ) );
			}
			[[nodiscard]] friend constexpr Derived operator~( const Derived& self ) noexcept(
				noexcept( Derived( static_cast<typename Derived::value_type>( ~self.value ) ) )
			)
				requires requires( const typename Derived::value_type& v ) {
					static_cast<typename Derived::value_type>( ~v );
				}
			{
				return Derived( static_cast<typename Derived::value_type>( ~self.value ) );
			}
			friend constexpr Derived& operator&=( Derived& lhs, const Derived& rhs ) noexcept(
				noexcept( lhs.value &= rhs.value )
			)
				requires requires( typename Derived::value_type& a, const typename Derived::value_type& b ) { a &= b; }
			{
				lhs.value &= rhs.value;
				return lhs;
			}
			friend constexpr Derived& operator|=( Derived& lhs, const Derived& rhs ) noexcept(
				noexcept( lhs.value |= rhs.value )
			)
				requires requires( typename Derived::value_type& a, const typename Derived::value_type& b ) { a |= b; }
			{
				lhs.value |= rhs.value;
				return lhs;
			}
			friend constexpr Derived& operator^=( Derived& lhs, const Derived& rhs ) noexcept(
				noexcept( lhs.value ^= rhs.value )
			)
				requires requires( typename Derived::value_type& a, const typename Derived::value_type& b ) { a ^= b; }
			{
				lhs.value ^= rhs.value;
				return lhs;
			}
			template <mclo::standard_integral Int>
			[[nodiscard]] friend constexpr Derived operator<<( const Derived& self, const Int shift ) noexcept(
				noexcept( Derived( static_cast<typename Derived::value_type>( self.value << shift ) ) )
			)
				requires requires( const typename Derived::value_type& v, const Int s ) {
					static_cast<typename Derived::value_type>( v << s );
				}
			{
				return Derived( static_cast<typename Derived::value_type>( self.value << shift ) );
			}
			template <mclo::standard_integral Int>
			[[nodiscard]] friend constexpr Derived operator>>( const Derived& self, const Int shift ) noexcept(
				noexcept( Derived( static_cast<typename Derived::value_type>( self.value >> shift ) ) )
			)
				requires requires( const typename Derived::value_type& v, const Int s ) {
					static_cast<typename Derived::value_type>( v >> s );
				}
			{
				return Derived( static_cast<typename Derived::value_type>( self.value >> shift ) );
			}
			template <mclo::standard_integral Int>
			friend constexpr Derived& operator<<=( Derived& self, const Int shift ) noexcept(
				noexcept( self.value <<= shift )
			)
				requires requires( typename Derived::value_type& v, const Int s ) { v <<= s; }
			{
				self.value <<= shift;
				return self;
			}
			template <mclo::standard_integral Int>
			friend constexpr Derived& operator>>=( Derived& self, const Int shift ) noexcept(
				noexcept( self.value >>= shift )
			)
				requires requires( typename Derived::value_type& v, const Int s ) { v >>= s; }
			{
				self.value >>= shift;
				return self;
			}
		};
	};
}
