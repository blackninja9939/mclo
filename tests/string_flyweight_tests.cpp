#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include "mclo/meta/type_aliases.hpp"
#include "mclo/string/string_buffer.hpp"
#include "mclo/string/string_flyweight.hpp"

namespace
{
	template <typename CharT>
	constexpr auto hello_world = mclo::transcode_ascii_literal<CharT>( "hello world" );

	template <typename CharT>
	constexpr auto bye_world = mclo::transcode_ascii_literal<CharT>( "goodbye world" );

	template <typename CharT>
	constexpr auto cool_string = mclo::transcode_ascii_literal<CharT>( "new cool string" );
}

TEMPLATE_LIST_TEST_CASE( "string_flyweight default", "[string_flyweight]", mclo::meta::char_types )
{
	using test_string = mclo::basic_string_flyweight<struct test_domain, TestType>;
	using view = typename test_string::view;
	const test_string default_handle;
	CHECK( default_handle == view() );
}

TEMPLATE_LIST_TEST_CASE( "string_flyweight with value", "[string_flyweight]", mclo::meta::char_types )
{
	using test_string = mclo::basic_string_flyweight<struct test_domain, TestType>;
	using view = typename test_string::view;

	const test_string handle( hello_world<TestType> );
	CHECK( handle == view( hello_world<TestType> ) );

	const test_string handle2( hello_world<TestType> );
	CHECK( handle == handle2 );
	CHECK( handle2 == view( hello_world<TestType> ) );

	const test_string handle3( bye_world<TestType> );
	CHECK( handle != handle3 );

	// Existing handle still works
	CHECK( handle == view( hello_world<TestType> ) );
	CHECK( handle2 == view( hello_world<TestType> ) );

	// New handle is new string
	CHECK( handle3 == view( bye_world<TestType> ) );
}

TEMPLATE_LIST_TEST_CASE( "string_flyweight assign value", "[string_flyweight]", mclo::meta::char_types )
{
	using test_string = mclo::basic_string_flyweight<struct test_domain, TestType>;
	using view = typename test_string::view;

	test_string handle( hello_world<TestType> );
	CHECK( handle == view( hello_world<TestType> ) );

	const test_string handle2( hello_world<TestType> );
	CHECK( handle == handle2 );
	CHECK( handle2 == view( hello_world<TestType> ) );

	handle = view( cool_string<TestType> );
	CHECK( handle != handle2 );
	CHECK( handle == view( cool_string<TestType> ) );
	CHECK( handle2 == view( hello_world<TestType> ) );
}

TEMPLATE_LIST_TEST_CASE( "string_flyweight swap", "[string_flyweight]", mclo::meta::char_types )
{
	using test_string = mclo::basic_string_flyweight<struct test_domain, TestType>;
	using view = typename test_string::view;

	test_string handle( hello_world<TestType> );
	test_string handle2( bye_world<TestType> );
	CHECK( handle != handle2 );

	SECTION( "Member swap" )
	{
		handle.swap( handle2 );
		CHECK( handle == bye_world<TestType> );
		CHECK( handle2 == hello_world<TestType> );
	}
	SECTION( "Free swap" )
	{
		swap( handle, handle2 );
		CHECK( handle == bye_world<TestType> );
		CHECK( handle2 == hello_world<TestType> );
	}
}

TEST_CASE(
	"string_flyweight, empty size data hash format and three-way ordering, behave consistently", "[string_flyweight]"
)
{
	using flyweight = mclo::string_flyweight<struct extra_domain>;

	const flyweight empty_handle;
	const flyweight empty_from_view( "" );
	const flyweight a1( "alpha" );
	const flyweight a2( "alpha" );
	const flyweight b( "beta" );

	CHECK( empty_handle.empty() );
	CHECK( empty_handle.size() == 0 );
	CHECK( empty_handle.data() == nullptr );
	CHECK( empty_handle == empty_from_view );

	CHECK_FALSE( a1.empty() );
	CHECK( a1.size() == 5 );
	CHECK( a1.data() == a2.data() );
	CHECK( std::hash<flyweight>{}( a1 ) == std::hash<flyweight>{}( a2 ) );
	CHECK( std::format( "{}", a1 ) == "alpha" );
	CHECK( ( a1 <=> a2 ) == std::strong_ordering::equal );
	CHECK( ( ( a1 < b ) != ( b < a1 ) ) );
}
