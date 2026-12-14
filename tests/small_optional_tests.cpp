#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "mclo/meta/type_aliases.hpp"
#include "mclo/utility/small_optional.hpp"

#include <cmath>
#include <limits>

namespace
{
	enum class checker
	{
		a,
		b,
		c,
		d,
		e,
		f,
		enum_size
	};

	struct offset_traits
	{
		using storage_type = std::uint32_t;
		static constexpr storage_type sentinel_value = 0;

		static constexpr storage_type to_storage( const int value ) noexcept
		{
			return static_cast<storage_type>( value + 100 );
		}

		static constexpr int from_storage( const storage_type value ) noexcept
		{
			return static_cast<int>( value ) - 100;
		}
	};

	struct unhashable_value
	{
		int x = 0;
		constexpr bool operator==( const unhashable_value& ) const = default;
	};

	struct unhashable_traits
	{
		using storage_type = int;
		static constexpr int sentinel_value = -1;

		static constexpr int to_storage( const unhashable_value v ) noexcept
		{
			return v.x;
		}

		static constexpr unhashable_value from_storage( const int v ) noexcept
		{
			return { v };
		}
	};

	template <typename T>
	concept std_hashable = requires( const T& v ) { std::hash<T>{}( v ); };

	using custom_optional = mclo::small_optional<int, offset_traits>;
	using unhashable_optional = mclo::small_optional<unhashable_value, unhashable_traits>;
	using floating_types = mclo::meta::type_list<float, double>;
}

static_assert( sizeof( custom_optional ) == sizeof( offset_traits::storage_type ) );
static_assert( std::is_trivially_copyable_v<mclo::small_optional<int>> );
static_assert( std::is_trivially_copyable_v<custom_optional> );
static_assert( std::same_as<custom_optional::traits_type, offset_traits> );
static_assert( std_hashable<custom_optional> );
static_assert( !std_hashable<unhashable_optional> );
static_assert( std::same_as<decltype( custom_optional{} <=> mclo::small_optional<double>{} ), std::partial_ordering> );
static_assert( std::same_as<decltype( custom_optional{} <=> std::nullopt ), std::strong_ordering> );

template <typename T, typename Traits>
struct Catch::StringMaker<mclo::small_optional<T, Traits>>
{
	static std::string convert( const mclo::small_optional<T, Traits>& value )
	{
		return value ? Catch::StringMaker<T>::convert( *value ) : "null";
	}
};

TEMPLATE_LIST_TEST_CASE(
	"small_optional default constructed, query state, is empty", "[small_optional]", mclo::meta::integers
)
{
	const mclo::small_optional<TestType> value;
	CHECK_FALSE( value.has_value() );
	CHECK_FALSE( value );
	CHECK( value.value_or( 42 ) == 42 );

	CHECK( value.raw_value() == std::numeric_limits<TestType>::max() );
	CHECK_THROWS_AS( ( void )value.value(), std::bad_optional_access );
}

TEMPLATE_LIST_TEST_CASE(
	"small_optional constructed with value, access value, returns stored value",
	"[small_optional]",
	mclo::meta::integers
)
{
	const mclo::small_optional<TestType> value{ 16 };
	CHECK( value.has_value() );
	CHECK( value );
	CHECK( value.value() == 16 );
	CHECK( *value == 16 );
	CHECK( value.value_or( 42 ) == 16 );
}

TEMPLATE_LIST_TEST_CASE( "small_optional with value, reset, is empty", "[small_optional]", mclo::meta::integers )
{
	mclo::small_optional<TestType> value{ 16 };
	value.reset();

	CHECK_FALSE( value.has_value() );
	CHECK_FALSE( value );
	CHECK( value.value_or( 42 ) == 42 );
}

TEMPLATE_LIST_TEST_CASE(
	"small_optional with value, emplace, replaces stored value", "[small_optional]", mclo::meta::integers
)
{
	mclo::small_optional<TestType> value{ 16 };
	value.emplace( 8 );

	CHECK( value.has_value() );
	CHECK( value );
	CHECK( value.value() == 8 );
	CHECK( *value == 8 );
	CHECK( value.value_or( 42 ) == 8 );
}

TEMPLATE_LIST_TEST_CASE(
	"small_optional with signed value, assign positive value, replaces negative value",
	"[small_optional]",
	mclo::meta::signed_integers
)
{
	mclo::small_optional<TestType> value{ -16 };
	CHECK( value.has_value() );
	CHECK( value );
	CHECK( value.value() == -16 );
	CHECK( *value == -16 );
	CHECK( value.value_or( 42 ) == -16 );

	value = 16;
	CHECK( value.has_value() );
	CHECK( value );
	CHECK( value.value() == 16 );
	CHECK( *value == 16 );
	CHECK( value.value_or( 42 ) == 16 );
}

TEMPLATE_LIST_TEST_CASE(
	"two empty small_optionals, compare, are equivalent", "[small_optional]", mclo::meta::integers
)
{
	const mclo::small_optional<TestType> lhs;
	const mclo::small_optional<TestType> rhs;
	CHECK( lhs == rhs );
	CHECK( lhs <= rhs );
	CHECK( lhs >= rhs );
	CHECK_FALSE( lhs < rhs );
	CHECK_FALSE( lhs > rhs );
	CHECK_FALSE( lhs != rhs );
}

TEMPLATE_LIST_TEST_CASE(
	"small_optional with empty lhs, compare, orders before engaged rhs", "[small_optional]", mclo::meta::integers
)
{
	const mclo::small_optional<TestType> lhs;
	const mclo::small_optional<TestType> rhs{ 16 };
	CHECK_FALSE( lhs == rhs );
	CHECK( lhs <= rhs );
	CHECK_FALSE( lhs >= rhs );
	CHECK( lhs < rhs );
	CHECK_FALSE( lhs > rhs );
	CHECK( lhs != rhs );
}

TEMPLATE_LIST_TEST_CASE(
	"small_optional with engaged lhs, compare, orders after empty rhs", "[small_optional]", mclo::meta::integers
)
{
	const mclo::small_optional<TestType> lhs{ 16 };
	const mclo::small_optional<TestType> rhs;
	CHECK_FALSE( lhs == rhs );
	CHECK_FALSE( lhs <= rhs );
	CHECK( lhs >= rhs );
	CHECK_FALSE( lhs < rhs );
	CHECK( lhs > rhs );
	CHECK( lhs != rhs );
}

TEMPLATE_LIST_TEST_CASE(
	"small_optionals with equal values, compare, are equivalent", "[small_optional]", mclo::meta::integers
)
{
	const mclo::small_optional<TestType> lhs{ 16 };
	const mclo::small_optional<TestType> rhs{ 16 };
	CHECK( lhs == rhs );
	CHECK( lhs <= rhs );
	CHECK( lhs >= rhs );
	CHECK_FALSE( lhs < rhs );
	CHECK_FALSE( lhs > rhs );
	CHECK_FALSE( lhs != rhs );
}

TEMPLATE_LIST_TEST_CASE(
	"small_optionals with different values, compare, order by value", "[small_optional]", mclo::meta::integers
)
{
	const mclo::small_optional<TestType> lhs{ 16 };
	const mclo::small_optional<TestType> rhs{ 30 };
	CHECK_FALSE( lhs == rhs );
	CHECK( lhs <= rhs );
	CHECK_FALSE( lhs >= rhs );
	CHECK( lhs < rhs );
	CHECK_FALSE( lhs > rhs );
	CHECK( lhs != rhs );
}

TEMPLATE_LIST_TEST_CASE(
	"small_optional, hash, hashes held value or zero when empty", "[small_optional]", mclo::meta::integers
)
{
	const mclo::small_optional<TestType> empty;
	const mclo::small_optional<TestType> opt{ 16 };
	using hash = std::hash<mclo::small_optional<TestType>>;
	CHECK( hash{}( empty ) == 0 );
	CHECK( hash{}( opt ) == std::hash<TestType>{}( 16 ) );
}

TEST_CASE( "small_optional bool, store either boolean, distinguishes both from empty", "[small_optional]" )
{
	const mclo::small_optional<bool> empty;
	const mclo::small_optional<bool> set_true{ true };
	const mclo::small_optional<bool> set_false{ false };
	CHECK_FALSE( empty );
	REQUIRE( set_true.has_value() );
	REQUIRE( set_false.has_value() );
	CHECK( *set_true );
	CHECK_FALSE( *set_false );
	CHECK( set_false != empty );
	CHECK( set_false < set_true );
}

TEST_CASE( "small_optional pointer, store pointer or nullptr, distinguishes both from empty", "[small_optional]" )
{
	int i = 2;
	const mclo::small_optional<int*> empty;
	const mclo::small_optional<int*> set{ &i };
	const mclo::small_optional<int*> null{ nullptr };

	CHECK_FALSE( empty );
	REQUIRE( set.has_value() );
	REQUIRE( null.has_value() );
	CHECK( *set == &i );
	CHECK( *null == nullptr );
	CHECK( null != empty );
}

TEST_CASE( "small_optional enum with size, store enumerator, reserves enum_size for empty", "[small_optional]" )
{
	const mclo::small_optional<checker> empty;
	const mclo::small_optional<checker> set{ checker::e };

	CHECK_FALSE( empty );
	CHECK( empty.raw_value() == checker::enum_size );
	REQUIRE( set.has_value() );
	CHECK( *set == checker::e );
}

TEMPLATE_LIST_TEST_CASE(
	"small_optional floating point, store value, preserves value and empty state", "[small_optional]", floating_types
)
{
	const mclo::small_optional<TestType> empty;
	const mclo::small_optional<TestType> set{ 2.42f };

	CHECK_FALSE( empty );
	REQUIRE( set.has_value() );
	CHECK( *set == TestType( 2.42f ) );
}

TEMPLATE_LIST_TEST_CASE(
	"small_optional floating point with NaN, compare, is engaged and unordered", "[small_optional]", floating_types
)
{
	const mclo::small_optional<TestType> value{ std::numeric_limits<TestType>::quiet_NaN() };
	const mclo::small_optional<TestType> other{ 1 };
	const mclo::small_optional<TestType> empty;

	REQUIRE( value.has_value() );
	CHECK( std::isnan( *value ) );
	CHECK_FALSE( value == value );
	CHECK( ( value <=> other ) == std::partial_ordering::unordered );
	CHECK( ( value <=> TestType( 1 ) ) == std::partial_ordering::unordered );
	CHECK( ( TestType( 1 ) <=> value ) == std::partial_ordering::unordered );
	CHECK( empty < value );
	CHECK( value > empty );
}

TEMPLATE_LIST_TEST_CASE(
	"small_optional signed minimum, construct, retains minimum as a value",
	"[small_optional]",
	mclo::meta::signed_integers
)
{
	const mclo::small_optional<TestType> value{ std::numeric_limits<TestType>::min() };

	REQUIRE( value.has_value() );
	CHECK( *value == std::numeric_limits<TestType>::min() );
}

TEST_CASE( "small_optional with custom traits, emplace and reset, converts storage and sentinel", "[small_optional]" )
{
	custom_optional value;
	CHECK( value.raw_value() == offset_traits::sentinel_value );

	value.emplace( 16 );

	REQUIRE( value.has_value() );
	CHECK( value.raw_value() == 116 );
	CHECK( *value == 16 );
	CHECK( value.value_or( 42 ) == 16 );

	value.reset();

	CHECK_FALSE( value.has_value() );
	CHECK( value.raw_value() == offset_traits::sentinel_value );
	CHECK( value.value_or( 42 ) == 42 );
}

TEST_CASE( "small_optionals with different traits and types, compare, use decoded values", "[small_optional]" )
{
	custom_optional lhs;
	mclo::small_optional<long> rhs;

	SECTION( "both empty" )
	{
	}
	SECTION( "lhs empty" )
	{
		rhs = 16;
	}
	SECTION( "rhs empty" )
	{
		lhs = 16;
	}
	SECTION( "equal values" )
	{
		lhs = 16;
		rhs = 16;
	}
	SECTION( "lhs less" )
	{
		lhs = 8;
		rhs = 16;
	}
	SECTION( "lhs greater" )
	{
		lhs = 30;
		rhs = 16;
	}

	const std::optional<int> expected_lhs = lhs ? std::optional<int>( *lhs ) : std::nullopt;
	const std::optional<long> expected_rhs = rhs ? std::optional<long>( *rhs ) : std::nullopt;

	CHECK( ( lhs == rhs ) == ( expected_lhs == expected_rhs ) );
	CHECK( ( rhs == lhs ) == ( expected_rhs == expected_lhs ) );
	CHECK( ( lhs != rhs ) == ( expected_lhs != expected_rhs ) );
	CHECK( ( lhs <=> rhs ) == ( expected_lhs <=> expected_rhs ) );
	CHECK( ( rhs <=> lhs ) == ( expected_rhs <=> expected_lhs ) );
}

TEST_CASE(
	"small_optional with custom traits, compare bare value, orders empty first then by value", "[small_optional]"
)
{
	const bool engaged = GENERATE( false, true );
	const int rhs = GENERATE( 8, 16, 30 );
	custom_optional lhs;
	if ( engaged )
	{
		lhs = 16;
	}

	CHECK( ( lhs == rhs ) == ( engaged && 16 == rhs ) );
	CHECK( ( rhs == lhs ) == ( engaged && rhs == 16 ) );
	CHECK( ( lhs != rhs ) == ( !engaged || 16 != rhs ) );
	CHECK( ( rhs != lhs ) == ( !engaged || rhs != 16 ) );
	CHECK( ( lhs <=> rhs ) == ( engaged ? 16 <=> rhs : std::strong_ordering::less ) );
	CHECK( ( rhs <=> lhs ) == ( engaged ? rhs <=> 16 : std::strong_ordering::greater ) );
}

TEST_CASE( "small_optional with custom traits, compare nullopt, orders empty as equivalent", "[small_optional]" )
{
	const bool engaged = GENERATE( false, true );
	custom_optional value;
	if ( engaged )
	{
		value = 16;
	}

	CHECK( ( value == std::nullopt ) == !engaged );
	CHECK( ( std::nullopt == value ) == !engaged );
	CHECK( ( value != std::nullopt ) == engaged );
	CHECK( ( std::nullopt != value ) == engaged );
	CHECK( ( value <=> std::nullopt ) == ( engaged <=> false ) );
	CHECK( ( std::nullopt <=> value ) == ( false <=> engaged ) );
}

TEST_CASE( "small_optional with custom traits, hash, hashes decoded value or zero", "[small_optional]" )
{
	const custom_optional empty;
	const custom_optional value{ 16 };

	CHECK( std::hash<custom_optional>{}( empty ) == 0 );
	CHECK( std::hash<custom_optional>{}( value ) == std::hash<int>{}( 16 ) );
}

TEST_CASE( "small_optional with custom traits, copy or move, preserves state", "[small_optional]" )
{
	const bool engaged = GENERATE( false, true );
	custom_optional source;
	if ( engaged )
	{
		source = 16;
	}

	SECTION( "copy construction" )
	{
		const custom_optional value( source );

		CHECK( value.has_value() == engaged );
		CHECK( value.value_or( 42 ) == ( engaged ? 16 : 42 ) );
		CHECK( source.has_value() == engaged );
	}
	SECTION( "copy assignment" )
	{
		custom_optional value{ 8 };

		value = source;

		CHECK( value.has_value() == engaged );
		CHECK( value.value_or( 42 ) == ( engaged ? 16 : 42 ) );
		CHECK( source.has_value() == engaged );
	}
	SECTION( "move construction" )
	{
		const custom_optional value( std::move( source ) );

		CHECK( value.has_value() == engaged );
		CHECK( value.value_or( 42 ) == ( engaged ? 16 : 42 ) );
		CHECK( source.has_value() == engaged );
	}
	SECTION( "move assignment" )
	{
		custom_optional value{ 8 };

		value = std::move( source );

		CHECK( value.has_value() == engaged );
		CHECK( value.value_or( 42 ) == ( engaged ? 16 : 42 ) );
		CHECK( source.has_value() == engaged );
	}
}

TEST_CASE( "small_optional, nullopt construction and assignment, produces empty optional", "[small_optional]" )
{
	constexpr mclo::small_optional<int> constructed = std::nullopt;
	STATIC_CHECK_FALSE( constructed.has_value() );

	mclo::small_optional<int> assigned{ 42 };
	assigned = std::nullopt;

	CHECK_FALSE( assigned.has_value() );
	CHECK( assigned == std::nullopt );
}

TEST_CASE(
	"small_optional, constexpr construction access and comparison, evaluate at compile time", "[small_optional]"
)
{
	constexpr custom_optional a{ 16 };
	constexpr custom_optional b{ 30 };
	constexpr custom_optional empty{ std::nullopt };

	STATIC_CHECK( a.has_value() );
	STATIC_CHECK( *a == 16 );
	STATIC_CHECK( a.value() == 16 );
	STATIC_CHECK( empty.value_or( 99 ) == 99 );
	STATIC_CHECK( empty < a );
	STATIC_CHECK( a < b );
	STATIC_CHECK( a == 16 );
	STATIC_CHECK( a < 30 );
}

TEST_CASE( "small_optional with custom traits, swap, exchanges values and empty states", "[small_optional]" )
{
	custom_optional lhs{ 16 };
	custom_optional rhs;

	lhs.swap( rhs );

	CHECK_FALSE( lhs.has_value() );
	REQUIRE( rhs.has_value() );
	CHECK( *rhs == 16 );

	lhs = 8;
	swap( lhs, rhs );

	CHECK( *lhs == 16 );
	CHECK( *rhs == 8 );
}
