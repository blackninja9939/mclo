#include <catch2/catch_test_macros.hpp>

#include "consteval_check.hpp"
#include "mclo/utility/array.hpp"

namespace
{
	constexpr int broadcast_value = 42;

	struct explicit_copy
	{
		int m_value = 42;

		constexpr explicit_copy() = default;
		constexpr explicit explicit_copy( const explicit_copy& ) noexcept = default;

		template <typename T>
		constexpr explicit_copy( const T& )
			: m_value( 0 )
		{
		}
	};

	template <typename T, std::size_t size>
	constexpr bool are_equal( const std::array<T, size>& lhs, const std::array<T, size>& rhs )
	{
		return std::equal( lhs.begin(), lhs.end(), rhs.begin() );
	}
}

TEST_CASE( "broadcast_array", "[array]" )
{
	constexpr std::array<int, 5> manual{
		broadcast_value, broadcast_value, broadcast_value, broadcast_value, broadcast_value
	};

	constexpr std::array arr = mclo::broadcast_array<5>( broadcast_value );
	STATIC_CHECK( are_equal( arr, manual ) );
}

TEST_CASE( "explicit copy constructor, broadcast_array, selects direct copy over implicit conversion", "[array]" )
{
	constexpr explicit_copy value;

	constexpr auto copies = mclo::broadcast_array<2>( value );

	STATIC_CHECK( copies.back().m_value == value.m_value );
}

TEST_CASE( "join_arrays", "[array]" )
{
	constexpr std::array first{ 1, 2, 3, 4, 5 };
	constexpr std::array second{ 5, 4, 3, 2, 1 };

	constexpr std::array joined = mclo::join_arrays( first, second );
	CONSTEVAL_CHECK( are_equal( joined, std::array{ 1, 2, 3, 4, 5, 5, 4, 3, 2, 1 } ) );
}

TEST_CASE( "to_array from fixed-extent span, copies elements at compile time and runtime", "[array]" )
{
	static constexpr std::array source{ 10, 20, 30 };
	constexpr mclo::span<const int, 3> view( source );

	constexpr auto copied = mclo::to_array( view );

	STATIC_CHECK( are_equal( copied, source ) );
}
