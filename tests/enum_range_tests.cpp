#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_all.hpp>

#include "test_types.hpp"

#include "mclo/container/span.hpp"
#include "mclo/enum/enum_range.hpp"

#include <array>
#include <cstdint>
#include <limits>
#include <ranges>

using namespace Catch::Matchers;

namespace
{
	enum class specialized_size_enum
	{
		first,
		my_size,
	};
}

template <>
inline constexpr specialized_size_enum mclo::enum_size<specialized_size_enum> = specialized_size_enum::my_size;

namespace
{
	static constexpr std::array<test::five_value_enum, 5> ALL_VALUES{
		test::five_value_enum::first,
		test::five_value_enum::second,
		test::five_value_enum::third,
		test::five_value_enum::fourth,
		test::five_value_enum::fifth,
	};

	static_assert( mclo::has_enum_size<specialized_size_enum> );
	static_assert( specialized_size_enum::my_size == mclo::enum_size<specialized_size_enum> );

	enum class enum_no_size
	{
		first,
		last,
	};
	static_assert( !mclo::has_enum_size<enum_no_size> );

	enum class custom_order
	{
		first,
		second,
		enum_size,
	};

	bool operator==( custom_order, custom_order ) = delete;
	std::strong_ordering operator<=>( custom_order, custom_order ) = delete;

	enum class enum_max_underlying
	{
		first,
		max_underlying = std::numeric_limits<int>::max(),
	};
	static_assert( !mclo::has_enum_size<enum_max_underlying> );

	struct not_an_enum
	{
		[[maybe_unused]] static constexpr int enum_size = 4;
	};
	static_assert( !mclo::has_enum_size<not_an_enum> );

	static_assert( std::ranges::random_access_range<mclo::enum_range<test::five_value_enum>> );
	static_assert( std::ranges::borrowed_range<mclo::enum_range<test::five_value_enum>> );
	static_assert(
		std::same_as<mclo::enum_iterator<test::five_value_enum>::iterator_category, std::input_iterator_tag>
	);
	static_assert(
		std::same_as<mclo::enum_range<test::five_value_enum>::iterator, mclo::enum_iterator<test::five_value_enum>>
	);
}

TEST_CASE( "unscoped enum at its maximum, construct inclusive enum_range, end stays an integer", "[enum_range]" )
{
	enum unscoped
	{
		first,
		last,
	};

	constexpr mclo::enum_range range( first, last );

	STATIC_CHECK( range.size() == 2 );
	STATIC_CHECK( *( range.end() - 1 ) == last );
	STATIC_CHECK( range.begin()[ 1 ] == last );
}

TEST_CASE( "enum with deleted comparisons, compare enum_range iterators, uses numeric positions", "[enum_range]" )
{
	constexpr mclo::enum_range range( custom_order::first, custom_order::second );

	STATIC_CHECK( range.begin() < range.end() );
	STATIC_CHECK( range.begin() + 2 == range.end() );
}

TEST_CASE( "enum_range over entire range", "[enum_range]" )
{
	const mclo::enum_range<test::five_value_enum> range;
	CHECK_THAT( range, UnorderedRangeEquals( ALL_VALUES ) );
}

TEST_CASE( "temporary enum_range, std::ranges::find, returns valid iterator as borrowed range", "[enum_range]" )
{
	const auto found = std::ranges::find( mclo::enum_range<test::five_value_enum>{}, test::five_value_enum::third );

	REQUIRE( found != mclo::enum_range<test::five_value_enum>{}.end() );
	CHECK( *found == test::five_value_enum::third );
}

TEST_CASE( "enum_range with uint64_t underlying type, decrement and subtract, step backwards safely", "[enum_range]" )
{
	enum class wide_unsigned_enum : std::uint64_t
	{
		a = 0,
		b = 1,
		c = 2,
		enum_size = 3,
	};
	const mclo::enum_range<wide_unsigned_enum> range;

	auto it = range.end();
	--it;
	CHECK( *it == wide_unsigned_enum::c );

	it -= 2;
	CHECK( *it == wide_unsigned_enum::a );
}

TEST_CASE(
	"unsigned enum_range crossing PTRDIFF_MAX, subtract adjacent iterators, returns signed distance", "[enum_range]"
)
{
	enum class wide : std::uint64_t
	{
		low = std::numeric_limits<std::ptrdiff_t>::max(),
		high,
	};
	constexpr mclo::enum_range range( mclo::exclusive_enum_range, wide::low, wide::high );

	STATIC_CHECK( range.size() == 1 );
	STATIC_CHECK( range.end() - range.begin() == 1 );
	STATIC_CHECK( range.begin() - range.end() == -1 );
	STATIC_CHECK( *( mclo::enum_iterator( wide{} ) - std::numeric_limits<std::ptrdiff_t>::min() ) == wide::high );
}

TEST_CASE( "signed enum iterator, subtract PTRDIFF_MIN, crosses zero without negating the offset", "[enum_range]" )
{
	enum class wide : std::ptrdiff_t
	{
		low = std::numeric_limits<std::ptrdiff_t>::min(),
		zero = 0,
	};
	constexpr mclo::enum_iterator first( wide::low );
	constexpr auto zero = first - std::numeric_limits<std::ptrdiff_t>::min();

	STATIC_CHECK( *zero == wide::zero );
	STATIC_CHECK( first - zero == std::numeric_limits<std::ptrdiff_t>::min() );
	STATIC_CHECK( zero + std::numeric_limits<std::ptrdiff_t>::min() == first );
}

TEST_CASE( "enum_range over inclusive pair", "[enum_range]" )
{
	const mclo::enum_range range( test::five_value_enum::second, test::five_value_enum::fourth );
	CHECK_THAT( range, UnorderedRangeEquals( mclo::span( ALL_VALUES ).subspan<1, 3>() ) );
}

TEST_CASE( "enum_range over exclusive range", "[enum_range]" )
{
	const mclo::enum_range range(
		mclo::exclusive_enum_range, test::five_value_enum::second, test::five_value_enum::fourth
	);
	CHECK_THAT( range, UnorderedRangeEquals( mclo::span( ALL_VALUES ).subspan<1, 2>() ) );
}

TEST_CASE( "enum_range over empty range", "[enum_range]" )
{
	const mclo::enum_range range(
		mclo::exclusive_enum_range, test::five_value_enum::second, test::five_value_enum::second
	);
	CHECK_THAT( range, IsEmpty() );
}
