#pragma once

#include "mclo/debug/assert.hpp"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace mclo
{
	namespace detail
	{
		// Largest row whose triangular_size(row) fits in std::size_t.
		inline constexpr std::size_t triangular_max_row =
			sizeof( std::size_t ) >= 8 ? std::size_t{ 6074000999ull } : std::size_t{ 92681u };

		[[nodiscard]] constexpr std::size_t triangular_isqrt( const std::size_t value ) noexcept
		{
			if ( value < 2 )
			{
				return value;
			}
			std::size_t x = std::size_t{ 1 } << ( ( std::bit_width( value ) + 1 ) / 2 );
			while ( true )
			{
				const std::size_t next = ( x + value / x ) >> 1;
				if ( next >= x )
				{
					return x;
				}
				x = next;
			}
		}
	}

	/// @brief Returns the Nth triangular number, equal to the number of elements in the lower triangle of an N x N
	/// matrix including the diagonal.
	/// @param n The dimension of the matrix, or the index of the triangular number.
	/// @return n * (n + 1) / 2.
	[[nodiscard]] constexpr std::size_t triangular_size( const std::size_t n ) noexcept
	{
		MCLO_DEBUG_ASSERT( n <= detail::triangular_max_row, "triangular_size overflow" );
		// Divide the even factor before multiplying to double the overflow-free range.
		if ( ( n & 1 ) != 0 )
		{
			return n * ( ( n + 1 ) / 2 );
		}
		return ( n / 2 ) * ( n + 1 );
	}

	/// @brief Computes the flat index into a lower-triangular storage layout for a symmetric matrix.
	/// @details The arguments are order-independent, triangular_index(i, j) == triangular_index(j, i).
	/// @param row The row of the matrix element.
	/// @param column The column of the matrix element.
	/// @return The flat index corresponding to the element at (row, column).
	/// @see triangular_row_column
	[[nodiscard]] constexpr std::size_t triangular_index( std::size_t row, std::size_t column ) noexcept
	{
		if ( row < column )
		{
			std::swap( row, column );
		}
		return triangular_size( row ) + column;
	}

	/// @brief Recovers the row and column from a flat index into a lower-triangular storage layout.
	/// @details Exact for the full @c std::size_t range without floating-point precision loss. For any valid row and
	/// column where row >= column, triangular_row_column(triangular_index(row, column)) == {row, column}.
	/// @param index The flat index to convert.
	/// @return A pair of {row, column}.
	/// @see triangular_index
	[[nodiscard]] constexpr std::pair<std::size_t, std::size_t> triangular_row_column(
		const std::size_t index
	) noexcept
	{
		constexpr std::size_t max_row = detail::triangular_max_row;

		// Approximate row ~ sqrt(2 * index) = sqrt(2) * sqrt(index) within +/-1 across the full 64-bit range.
		const std::uint64_t root = static_cast<std::uint64_t>( detail::triangular_isqrt( index ) );
		std::size_t row = static_cast<std::size_t>( root + ( root * 414213562ull ) / 1000000000ull );
		if ( row > max_row )
		{
			row = max_row;
		}
		while ( row > 0 && triangular_size( row ) > index )
		{
			--row;
		}
		while ( row < max_row && triangular_size( row + 1 ) <= index )
		{
			++row;
		}
		return { row, index - triangular_size( row ) };
	}
}
