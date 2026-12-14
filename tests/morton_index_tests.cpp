#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include "consteval_check.hpp"

#include "mclo/numeric/morton_index.hpp"

#include "mclo/meta/type_list.hpp"

namespace
{
	using test_types = mclo::meta::type_list<mclo::morton_index64, mclo::morton_index32, mclo::morton_index16>;
}

TEMPLATE_LIST_TEST_CASE( "morton_index encoding", "[morton_index]", test_types )
{
	using coord_type = typename TestType::coord_type;
	constexpr coord_type x = 5;
	constexpr coord_type y = 9;

	constexpr TestType morton( x, y );

	CONSTEVAL_CHECK( morton.decode() == std::pair( x, y ) );
}

TEMPLATE_LIST_TEST_CASE( "morton_index compare equal", "[morton_index]", test_types )
{
	using coord_type = typename TestType::coord_type;
	constexpr coord_type x = 5;
	constexpr coord_type y = 9;

	constexpr TestType morton( x, y );
	constexpr TestType morton2( x, y );

	CONSTEVAL_CHECK( morton == morton2 );
	CONSTEVAL_CHECK_FALSE( morton != morton2 );
	CONSTEVAL_CHECK_FALSE( morton < morton2 );
	CONSTEVAL_CHECK( morton <= morton2 );
	CONSTEVAL_CHECK_FALSE( morton > morton2 );
	CONSTEVAL_CHECK( morton >= morton2 );
	CONSTEVAL_CHECK( ( morton <=> morton2 ) == std::strong_ordering::equal );
}

TEMPLATE_LIST_TEST_CASE( "morton_index compare less", "[morton_index]", test_types )
{
	using coord_type = typename TestType::coord_type;
	constexpr coord_type x = 5;
	constexpr coord_type y = 9;

	constexpr TestType morton( x, y );
	constexpr TestType morton2( x + 1, y );

	CONSTEVAL_CHECK_FALSE( morton == morton2 );
	CONSTEVAL_CHECK( morton != morton2 );
	CONSTEVAL_CHECK( morton < morton2 );
	CONSTEVAL_CHECK( morton <= morton2 );
	CONSTEVAL_CHECK_FALSE( morton > morton2 );
	CONSTEVAL_CHECK_FALSE( morton >= morton2 );
	CONSTEVAL_CHECK( ( morton <=> morton2 ) == std::strong_ordering::less );
}

TEMPLATE_LIST_TEST_CASE( "morton_index compare greater", "[morton_index]", test_types )
{
	using coord_type = typename TestType::coord_type;
	constexpr coord_type x = 5;
	constexpr coord_type y = 9;

	constexpr TestType morton( x, y );
	constexpr TestType morton2( x - 1, y );

	CONSTEVAL_CHECK_FALSE( morton == morton2 );
	CONSTEVAL_CHECK( morton != morton2 );
	CONSTEVAL_CHECK_FALSE( morton < morton2 );
	CONSTEVAL_CHECK_FALSE( morton <= morton2 );
	CONSTEVAL_CHECK( morton > morton2 );
	CONSTEVAL_CHECK( morton >= morton2 );
	CONSTEVAL_CHECK( ( morton <=> morton2 ) == std::strong_ordering::greater );
}

TEMPLATE_LIST_TEST_CASE( "default constructed morton_index, value, is zero", "[morton_index]", test_types )
{
	using coord_type = typename TestType::coord_type;
	constexpr TestType morton{};

	CONSTEVAL_CHECK( morton.value == 0 );
	CONSTEVAL_CHECK( morton.decode() == std::pair( coord_type( 0 ), coord_type( 0 ) ) );
}

TEMPLATE_LIST_TEST_CASE(
	"morton_index with full-range coordinates, encode and decode, preserves upper bits", "[morton_index]", test_types
)
{
	using coord_type = typename TestType::coord_type;
	constexpr coord_type max_coord = std::numeric_limits<coord_type>::max();
	constexpr coord_type high_x = static_cast<coord_type>( max_coord - 3 );
	constexpr coord_type high_y = static_cast<coord_type>( max_coord / 2 + 1 );

	CONSTEVAL_CHECK( TestType( max_coord, max_coord ).decode() == std::pair( max_coord, max_coord ) );
	CONSTEVAL_CHECK( TestType( high_x, high_y ).decode() == std::pair( high_x, high_y ) );
	CONSTEVAL_CHECK( TestType( max_coord, coord_type( 0 ) ).decode() == std::pair( max_coord, coord_type( 0 ) ) );
	CONSTEVAL_CHECK( TestType( coord_type( 0 ), max_coord ).decode() == std::pair( coord_type( 0 ), max_coord ) );
}
