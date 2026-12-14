#include "mclo/preprocessor/concat.hpp"
#include "mclo/preprocessor/deprecated.hpp"
#include "mclo/preprocessor/empty.hpp"
#include "mclo/preprocessor/expand.hpp"
#include "mclo/preprocessor/if.hpp"
#include "mclo/preprocessor/is_defined.hpp"
#include "mclo/preprocessor/stringify.hpp"

#include <string_view>

#define MCLO_TEST_VALUE_A foo
#define MCLO_TEST_VALUE_B 42
#define MCLO_TEST_FLAG_ONE 1
#define MCLO_TEST_FLAG_ZERO 0
#define MCLO_TEST_FLAG_EMPTY
#define MCLO_TEST_FLAG_OTHER 99
#define MCLO_TEST_TWO_ARGS 10, 20

namespace
{
	// --- MCLO_CONCAT ---
	constexpr int MCLO_CONCAT( MCLO_TEST_VALUE_A, MCLO_TEST_VALUE_B ) = 123;
	static_assert( foo42 == 123 );

	// --- MCLO_STRINGIFY ---
	static_assert( std::string_view( MCLO_STRINGIFY( MCLO_TEST_VALUE_A ) ) == "foo" );
	static_assert( std::string_view( MCLO_STRINGIFY( MCLO_TEST_VALUE_B ) ) == "42" );
	static_assert( std::string_view( MCLO_STRINGIFY( int, float ) ) == "int, float" );

	// --- MCLO_EXPAND / MCLO_EMPTY ---
	constexpr int sum_pair( const int a, const int b ) noexcept
	{
		return a + b;
	}
	static_assert( sum_pair( MCLO_EXPAND( MCLO_TEST_TWO_ARGS ) ) == 30 );
	static_assert( MCLO_EMPTY 1 == 1 );

	// --- MCLO_IS_DEFINED ---
	static_assert( MCLO_IS_DEFINED( MCLO_TEST_FLAG_ONE ) == 1 );
	static_assert( MCLO_IS_DEFINED( MCLO_TEST_FLAG_EMPTY ) == 1 );
	static_assert( MCLO_IS_DEFINED( MCLO_TEST_FLAG_ZERO ) == 0 );
	static_assert( MCLO_IS_DEFINED( MCLO_TEST_FLAG_OTHER ) == 0 );
	static_assert( MCLO_IS_DEFINED( MCLO_TEST_FLAG_UNDEFINED ) == 0 );

	// --- MCLO_IF ---
	static_assert( MCLO_IF( 1 )( 11, 22 ) == 11 );
	static_assert( MCLO_IF( 0 )( 11, 22 ) == 22 );
	static_assert( MCLO_IF( MCLO_IS_DEFINED( MCLO_TEST_FLAG_ONE ) )( 11, 22 ) == 11 );
	static_assert( MCLO_IF( MCLO_IS_DEFINED( MCLO_TEST_FLAG_EMPTY ) )( 11, 22 ) == 11 );
	static_assert( MCLO_IF( MCLO_IS_DEFINED( MCLO_TEST_FLAG_ZERO ) )( 11, 22 ) == 22 );
	static_assert( MCLO_IF( MCLO_IS_DEFINED( MCLO_TEST_FLAG_UNDEFINED ) )( 11, 22 ) == 22 );

	// --- MCLO_DEPRECATED ---
	MCLO_DEPRECATED( MCLO_TEST_FLAG_UNDEFINED, "should not warn" )
	constexpr int not_deprecated_fn() noexcept
	{
		return 7;
	}
	static_assert( not_deprecated_fn() == 7 );

	MCLO_DEPRECATED( MCLO_TEST_FLAG_ONE, "deprecated when enabled" )
	[[maybe_unused]] constexpr int deprecated_fn() noexcept
	{
		return 8;
	}
}

#undef MCLO_TEST_VALUE_A
#undef MCLO_TEST_VALUE_B
#undef MCLO_TEST_FLAG_ONE
#undef MCLO_TEST_FLAG_ZERO
#undef MCLO_TEST_FLAG_EMPTY
#undef MCLO_TEST_FLAG_OTHER
#undef MCLO_TEST_TWO_ARGS
