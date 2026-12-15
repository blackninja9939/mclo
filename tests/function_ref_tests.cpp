#include <catch2/catch_test_macros.hpp>

#include "mclo/functional/function_ref.hpp"

#include <memory>
#include <string>
#include <type_traits>

namespace
{
	int free_add( const int a, const int b ) noexcept
	{
		return a + b;
	}

	int free_negate( const int value )
	{
		return -value;
	}

	struct counter
	{
		int value = 0;

		int add( const int amount )
		{
			value += amount;
			return value;
		}

		int peek() const noexcept
		{
			return value;
		}
	};

	struct multiplier
	{
		int factor;

		int operator()( const int value ) const
		{
			return value * factor;
		}
	};

	struct qualified_callable
	{
		template <typename... Args>
		int operator()( Args&&... ) && noexcept
		{
			return 1;
		}

		template <typename... Args>
		int operator()( Args&&... ) const&
		{
			return 2;
		}
	};

	struct pointer_callable
	{
		int operator()( int*&& ptr ) const noexcept
		{
			return *ptr;
		}

		int operator()( int* const& ) const = delete;
	};
}

using qualified_tag = mclo::constant_wrapper<qualified_callable{}>;
static_assert( !std::is_constructible_v<mclo::function_ref<int() noexcept>, qualified_tag> );
static_assert( !std::is_constructible_v<mclo::function_ref<int() noexcept>, qualified_tag, int&> );
static_assert( !std::is_constructible_v<mclo::function_ref<int() noexcept>, qualified_tag, int*> );

TEST_CASE( "function_ref from a compatible specialization, rebind source, preserves original target", "[function_ref]" )
{
	auto first = []() noexcept { return 1; };
	auto second = []() noexcept { return 2; };
	mclo::function_ref<int() const noexcept> source = first;
	mclo::function_ref<int()> converted = source;
	mclo::function_ref<int() const> assigned = second;
	assigned = source;

	source = mclo::function_ref<int() const noexcept>( second );

	CHECK( converted() == 1 );
	CHECK( assigned() == 1 );
	CHECK( source() == 2 );
}

TEST_CASE(
	"function_ref from a temporary noexcept binding, invoke after conversion, calls the function", "[function_ref]"
)
{
	const mclo::function_ref<int( int, int )> ref = mclo::function_ref<int( int, int ) noexcept>( &free_add );

	CHECK( ref( 2, 3 ) == 5 );
}

TEST_CASE( "function_ref with constant callable, invoke, uses const lvalue and pointer value", "[function_ref]" )
{
	int value = 42;
	const mclo::function_ref<int()> unbound( mclo::cw<qualified_callable{}> );
	const mclo::function_ref<int() noexcept> bound( mclo::cw<pointer_callable{}>, &value );

	CHECK( unbound() == 2 );
	CHECK( bound() == 42 );
}

TEST_CASE( "function_ref referring to a lambda, when invoked, then forwards the call", "[function_ref]" )
{
	// Given
	int captured = 3;
	auto lambda = [ & ]( const int value ) { return value + captured; };
	const mclo::function_ref<int( int )> ref = lambda;

	// When / Then
	CHECK( ref( 4 ) == 7 );
}

TEST_CASE(
	"function_ref referring to a stateful callable, when the callable mutates, then it observes changes",
	"[function_ref]"
)
{
	// Given
	int total = 0;
	auto accumulate = [ & ]( const int value ) { total += value; };
	const mclo::function_ref<void( int )> ref = accumulate;

	// When
	ref( 5 );
	ref( 10 );

	// Then
	CHECK( total == 15 );
}

TEST_CASE( "function_ref referring to a function pointer, when invoked, then calls the function", "[function_ref]" )
{
	// Given
	const mclo::function_ref<int( int )> ref = &free_negate;

	// When / Then
	CHECK( ref( 8 ) == -8 );
}

TEST_CASE(
	"function_ref with a noexcept signature bound to a noexcept function, when invoked, then calls it", "[function_ref]"
)
{
	// Given
	const mclo::function_ref<int( int, int ) noexcept> ref = &free_add;

	// When / Then
	CHECK( ref( 2, 3 ) == 5 );
	static_assert( std::is_nothrow_invocable_r_v<int, decltype( ref ), int, int> );
}

TEST_CASE(
	"function_ref with a const signature bound to a const-callable object, when invoked, then calls it",
	"[function_ref]"
)
{
	// Given
	const multiplier times_three{ 3 };
	const mclo::function_ref<int( int ) const> ref = times_three;

	// When / Then
	CHECK( ref( 4 ) == 12 );
}

TEST_CASE(
	"function_ref bound to a member function via cw and an object, when invoked, then calls the member",
	"[function_ref]"
)
{
	// Given
	counter object;
	const mclo::function_ref<int( int )> ref( mclo::cw<&counter::add>, object );

	// When
	const int first = ref( 2 );
	const int second = ref( 3 );

	// Then
	CHECK( first == 2 );
	CHECK( second == 5 );
	CHECK( object.value == 5 );
}

TEST_CASE(
	"function_ref bound to a const member function via cw and a pointer, when invoked, then calls it", "[function_ref]"
)
{
	// Given
	const counter object{ 42 };
	const mclo::function_ref<int() const> ref( mclo::cw<&counter::peek>, &object );

	// When / Then
	CHECK( ref() == 42 );
}

TEST_CASE( "function_ref bound to a free function via cw, when invoked, then calls the function", "[function_ref]" )
{
	// Given
	constexpr mclo::function_ref<int( int )> ref( mclo::cw<&free_negate> );

	// When / Then
	CHECK( ref( 6 ) == -6 );
}

TEST_CASE(
	"function_ref referring to one callable, when copy-assigned from another, then it rebinds", "[function_ref]"
)
{
	// Given
	auto first = []( const int value ) { return value + 1; };
	auto second = []( const int value ) { return value + 100; };
	mclo::function_ref<int( int )> ref = first;
	const mclo::function_ref<int( int )> other = second;

	// When
	ref = other;

	// Then
	CHECK( ref( 1 ) == 101 );
}

TEST_CASE( "function_ref deduces its signature from a function pointer", "[function_ref]" )
{
	// Given
	mclo::function_ref ref = &free_add;

	// When / Then
	CHECK( ref( 4, 5 ) == 9 );
	static_assert( std::is_same_v<decltype( ref ), mclo::function_ref<int( int, int ) noexcept>> );
}

TEST_CASE( "function_ref deduces its signature from a pointer to member data bound to an object", "[function_ref]" )
{
	// Given
	counter object{ 42 };
	mclo::function_ref ref( mclo::cw<&counter::value>, object );

	// When / Then
	CHECK( ref() == 42 );
#if defined( __cpp_lib_function_ref ) && ( __cpp_lib_function_ref >= 202604L )
	static_assert( std::is_same_v<decltype( ref ), mclo::function_ref<int&() noexcept>> );
#else
	static_assert( std::is_same_v<decltype( ref ), mclo::function_ref<int&()>> );
#endif
}

static_assert( std::is_trivially_copyable_v<mclo::function_ref<int( int )>> );
static_assert( std::is_trivially_copyable_v<mclo::function_ref<void() const noexcept>> );
static_assert( std::is_same_v<
			   decltype( std::declval<mclo::function_ref<int( int )>&>() = &free_negate ),
			   mclo::function_ref<int( int )>&> );
static_assert( !std::is_assignable_v<mclo::function_ref<int( int )>&, multiplier> );

TEST_CASE( "non-const function_ref, copy constructed, copies directly without double-wrapping", "[function_ref]" )
{
	auto first = []( const int value ) { return value + 1; };
	auto second = []( const int value ) { return value + 100; };
	mclo::function_ref<int( int )> original = first;
	mclo::function_ref<int( int )> copy( original );

	// Rebinding original must not affect copy (proves copy did not capture &original)
	original = mclo::function_ref<int( int )>( second );

	CHECK( original( 1 ) == 101 );
	CHECK( copy( 1 ) == 2 );
}

#if !defined( __cpp_lib_function_ref ) || ( __cpp_lib_function_ref < 202604L )
TEST_CASE( "function_ref from unbound cw member pointer, CTAD, deduces object parameter signature", "[function_ref]" )
{
	counter object{ 10 };

	mclo::function_ref add_ref( mclo::cw<&counter::add> );
	mclo::function_ref peek_ref( mclo::cw<&counter::peek> );

	static_assert( std::is_same_v<decltype( add_ref ), mclo::function_ref<int( counter&, int )>> );
	static_assert( std::is_same_v<decltype( peek_ref ), mclo::function_ref<int( const counter& ) noexcept>> );
	CHECK( add_ref( object, 5 ) == 15 );
	CHECK( peek_ref( object ) == 15 );
}
#endif

TEST_CASE(
	"void-returning function_ref, invoke with move-only argument, forwards argument and discards return",
	"[function_ref]"
)
{
	int observed = 0;
	auto take_unique = [ & ]( std::unique_ptr<int> ptr ) {
		observed = *ptr;
		return observed * 2;
	};
	const mclo::function_ref<void( std::unique_ptr<int> )> void_ref = take_unique;

	void_ref( std::make_unique<int>( 33 ) );

	CHECK( observed == 33 );
}

TEST_CASE(
	"function_ref constructed from free function lvalue, when invoked, calls function directly", "[function_ref]"
)
{
	const mclo::function_ref<int( int )> ref = free_negate;

	CHECK( ref( 8 ) == -8 );
}

TEST_CASE(
	"function_ref constructed from lvalue function pointer, reassigning pointer, still invokes original function",
	"[function_ref]"
)
{
	int ( *fp )( int ) = &free_negate;
	const mclo::function_ref<int( int )> ref = fp;

	fp = nullptr;

	CHECK( ref( 8 ) == -8 );
}

TEST_CASE(
	"function_ref from cw member pointer and lvalue object pointer, reassigning pointer, still invokes on "
	"original object",
	"[function_ref]"
)
{
	counter object{ 10 };
	counter* ptr = &object;
	const mclo::function_ref<int( int )> ref( mclo::cw<&counter::add>, ptr );

	ptr = nullptr;

	CHECK( ref( 5 ) == 15 );
	CHECK( object.value == 15 );
}
