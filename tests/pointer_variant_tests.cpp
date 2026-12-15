#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include "mclo/memory/pointer_variant.hpp"

#include "mclo/utility/overloaded.hpp"

namespace
{
	using test_variant = mclo::pointer_variant<int, bool, float, int>;
	static_assert( test_variant::size == 4 );
	static_assert( std::is_same_v<test_variant::alternative_t<0>, int> );
	static_assert( std::is_same_v<test_variant::alternative_t<1>, bool> );
	static_assert( std::is_same_v<test_variant::alternative_t<2>, float> );
	static_assert( std::is_same_v<test_variant::alternative_t<3>, int> );

	struct alignas( 16 ) virtual_base
	{
		char data[ 16 ];
	};

	struct first_base
	{
		virtual ~first_base() = default;
	};

	struct second_base : virtual virtual_base
	{
		virtual ~second_base() = default;
	};

	struct derived : first_base, second_base
	{
	};

	using qualified_variant = mclo::pointer_variant<int, const int, volatile int>;
	using volatile_variant = mclo::pointer_variant<int, volatile int>;
	static_assert( std::is_same_v<decltype( std::declval<test_variant&>().get_raw() ), void*> );
	static_assert(
		std::is_same_v<decltype( std::declval<mclo::pointer_variant<int, const int>&>().get_raw() ), const void*>
	);
	static_assert( std::is_same_v<decltype( std::declval<volatile_variant&>().get_raw() ), volatile void*> );
	static_assert(
		std::is_same_v<decltype( std::declval<const volatile_variant&>().get_raw() ), const volatile void*>
	);
	static_assert( std::is_same_v<decltype( std::declval<qualified_variant&>().get_raw() ), const volatile void*> );
}

TEST_CASE( "default pointer_variant, is first variant nullptr", "[pointer_variant]" )
{
	test_variant var;
	CHECK( var.index() == 0 );
	CHECK_FALSE( var.get_raw() );
	CHECK_FALSE( var.get<0>() );
}

TEST_CASE( "pointer_variant, construct with index 0 and int pointer, is first filled variant", "[pointer_variant]" )
{
	int i = 0;
	test_variant var( std::in_place_index<0>, &i );
	CHECK( var.index() == 0 );
	CHECK( var.get_raw() == &i );
	CHECK( var.get<0>() == &i );
}

TEST_CASE( "pointer_variant, construct with index and int pointer, is last filled variant", "[pointer_variant]" )
{
	int i = 0;
	test_variant var( std::in_place_index<3>, &i );
	CHECK( var.index() == 3 );
	CHECK( var.get_raw() == &i );
	CHECK( var.get<3>() == &i );
}

TEST_CASE( "pointer_variant, construct with other type pointer, is correctfilled variant", "[pointer_variant]" )
{
	bool i = 0;
	test_variant var( &i );
	CHECK( var.holds_alternative<bool>() );
	CHECK( var.index() == 1 );
	CHECK( var.get_raw() == &i );
	CHECK( var.get<bool>() == &i );
	CHECK( var.get<1>() == &i );
}

TEST_CASE( "active pointer_variant, emplace, is new value", "[pointer_variant]" )
{
	bool i = 0;
	float j = 0;
	test_variant var( &i );

	var.emplace( &j );

	CHECK( var.holds_alternative<float>() );
	CHECK( var.index() == 2 );
	CHECK( var.get_raw() == &j );
	CHECK( var.get<float>() == &j );
	CHECK( var.get<2>() == &j );
}

TEST_CASE( "active pointer_variant, assign, is new value", "[pointer_variant]" )
{
	bool i = 0;
	float j = 0;
	test_variant var( &i );

	var = &j;

	CHECK( var.holds_alternative<float>() );
	CHECK( var.index() == 2 );
	CHECK( var.get_raw() == &j );
	CHECK( var.get<float>() == &j );
	CHECK( var.get<2>() == &j );
}

TEST_CASE( "active pointer_variant, write through pointer, modifies original", "[pointer_variant]" )
{
	bool i = false;
	test_variant var( &i );

	*var.get<bool>() = true;

	CHECK( i );
}

TEST_CASE( "const active pointer_variant, read through pointer, reads original modifications", "[pointer_variant]" )
{
	bool i = false;
	const test_variant var( &i );
	i = true;

	CHECK( *var.get<bool>() );
}

TEST_CASE( "active pointer_variant, visit, calls correct overload", "[pointer_variant]" )
{
	float i = 0;
	test_variant var( &i );

	var.visit( mclo::overloaded{ []( float* ptr ) { *ptr = 42.42f; }, []( auto* ) { FAIL( "Should not reach" ); } } );

	CHECK( i == 42.42f );
}

TEST_CASE( "active pointer_variant, visit const, calls correct overload", "[pointer_variant]" )
{
	float i = 42.42f;
	const test_variant var( &i );

	var.visit(
		mclo::overloaded{
			[]( const float* ptr ) { CHECK( *ptr == 42.42f ); }, []( const auto* ) { FAIL( "Should not reach" ); }
		}
	);
}

TEST_CASE(
	"pointer_variant with mixed alignments, store odd-addressed char pointer, preserves exact address",
	"[pointer_variant]"
)
{
	char chars[ 4 ] = { 'a', 'b', 'c', 'd' };
	using mixed_variant = mclo::pointer_variant<double, char>;

	const mixed_variant var( &chars[ 1 ] );

	REQUIRE( var.holds_alternative<char>() );
	CHECK( var.get<char>() == &chars[ 1 ] );
	CHECK( *var.get<char>() == 'b' );
}

TEST_CASE(
	"active pointer_variant, get_if by type and index, returns pointer only for active alternative", "[pointer_variant]"
)
{
	float value = 3.5f;
	test_variant var( &value );

	CHECK( var.get_if<float>() == &value );
	CHECK( var.get_if<bool>() == nullptr );
	CHECK( var.get_if<2>() == &value );
	CHECK( var.get_if<0>() == nullptr );
}

TEST_CASE( "pointer_variant with a virtual base, store a base subobject, preserves its address", "[pointer_variant]" )
{
	derived object{};
	second_base* base = &object;

	const mclo::pointer_variant<second_base> var( base );

	CHECK( var.get<second_base>() == base );
}

TEST_CASE( "pointer_variant with mixed qualifiers, switch alternatives, preserves typed access", "[pointer_variant]" )
{
	volatile int input = 3;
	const int fixed = 5;
	int output = 0;
	qualified_variant var( &input );

	CHECK( var.get_raw() == &input );
	CHECK( var.get_if<volatile int>() == &input );
	var.visit( []( auto* ptr ) {
		if constexpr ( std::same_as<decltype( ptr ), volatile int*> )
		{
			*ptr = 7;
		}
	} );
	CHECK( input == 7 );
	CHECK( std::as_const( var ).visit( []( auto* ptr ) { return *ptr; } ) == 7 );

	var = &fixed;
	CHECK( var.get<const int>() == &fixed );
	var.emplace<0>( &output );
	*var.get<int>() = 9;
	CHECK( output == 9 );
}

TEST_CASE(
	"pointer_variant with duplicate alternative types, emplace by index, activates requested index", "[pointer_variant]"
)
{
	int value = 9;
	test_variant var;

	var.emplace<3>( &value );

	CHECK( var.index() == 3 );
	CHECK( var.get<3>() == &value );
}

TEST_CASE( "two pointer_variants, operator== and std::hash, compare index and pointer", "[pointer_variant]" )
{
	int value = 5;
	const test_variant first( std::in_place_index<0>, &value );
	const test_variant second( std::in_place_index<0>, &value );
	const test_variant different_index( std::in_place_index<3>, &value );

	CHECK( first == second );
	CHECK_FALSE( first == different_index );
	CHECK( std::hash<test_variant>{}( first ) == std::hash<test_variant>{}( second ) );
	CHECK( std::hash<test_variant>{}( first ) != std::hash<test_variant>{}( different_index ) );
}

namespace
{
	template <typename Variant, typename Ptr>
	concept can_type_emplace = requires( Variant& v, Ptr p ) { v.emplace( p ); };
}

static_assert( !std::is_constructible_v<mclo::pointer_variant<int, int>, int*> );
static_assert( !std::is_assignable_v<mclo::pointer_variant<int, int>&, int*> );
static_assert( !can_type_emplace<mclo::pointer_variant<int, int>, int*> );
static_assert( std::is_constructible_v<test_variant, std::in_place_index_t<3>, int*> );
static_assert( !std::is_constructible_v<test_variant, std::in_place_index_t<0>, float*> );
static_assert( !std::is_constructible_v<test_variant, std::in_place_index_t<4>, int*> );
