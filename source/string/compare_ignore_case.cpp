#include "mclo/string/compare_ignore_case.hpp"

#include "ascii_string_simd.hpp"

#include <bit>

int mclo::detail::compare_ignore_case_simd( const char* lhs, const char* rhs, std::size_t size ) noexcept
{
	while ( size >= char_batch::size )
	{
		const char_batch lhs_data = to_lower_simd( lhs );
		const char_batch rhs_data = to_lower_simd( rhs );

		const char_batch::batch_bool_type result = ( lhs_data == rhs_data );
		const auto mask = result.mask();
		const int first_not_equal = std::countr_one( mask );

		if ( first_not_equal != char_batch::size )
		{
			// It is quicker to compute the difference here ourselves than to use the batch.get function as that
			// performs an aligned store into a buffer just to extract out the data, whereas with this the two pointers
			// are already in cache and this is very simple branchless CPU wise code as to_lower becomes a conditional
			// move
			const unsigned char lhs_char = static_cast<unsigned char>( to_lower( lhs[ first_not_equal ] ) );
			const unsigned char rhs_char = static_cast<unsigned char>( to_lower( rhs[ first_not_equal ] ) );
			return static_cast<int>( lhs_char ) - static_cast<int>( rhs_char );
		}

		lhs += char_batch::size;
		rhs += char_batch::size;
		size -= char_batch::size;
	}

	return detail::compare_ignore_case_scalar( lhs, rhs, size );
}
