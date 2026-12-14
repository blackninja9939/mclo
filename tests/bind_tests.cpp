#include <catch2/catch_test_macros.hpp>

#include "mclo/functional/bind.hpp"

#include <concepts>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>

namespace
{
	constexpr int subtract( const int a, const int b ) noexcept
	{
		return a - b;
	}

	int throwing_add( const int a, const int b )
	{
		return a + b;
	}

	int consume_unique( std::unique_ptr<int> ptr, const int offset ) noexcept
	{
		return *ptr + offset;
	}

	struct accumulator
	{
		int base = 0;

		constexpr int add( const int x, const int y ) noexcept
		{
			base += x + y;
			return base;
		}
	};

	struct rvalue_only_callable
	{
		int operator()( const int a, const int b ) && noexcept
		{
			return a * 10 + b;
		}
	};

	struct const_lvalue_structural_callable
	{
		int bias = 0;

		constexpr int operator()( const int a, const int b ) const& noexcept
		{
			return bias + a + b;
		}
		int operator()( int, int ) const&& = delete;
	};
	using nothrow_front_t = decltype( mclo::bind_front( &subtract, 10 ) );
	using throwing_front_t = decltype( mclo::bind_front( &throwing_add, 10 ) );
	using nothrow_nttp_t = decltype( mclo::bind_back<&subtract>( 3 ) );
	using throwing_nttp_t = decltype( mclo::bind_back<&throwing_add>( 3 ) );

	static_assert( std::invocable<nothrow_front_t, int> );
	static_assert( !std::invocable<nothrow_front_t, std::string> );
	static_assert( !std::invocable<nothrow_front_t> );
	static_assert( !std::invocable<nothrow_nttp_t, std::string> );

	static_assert( std::is_nothrow_invocable_v<nothrow_front_t, int> );
	static_assert( !std::is_nothrow_invocable_v<throwing_front_t, int> );
	static_assert( std::is_nothrow_invocable_v<nothrow_nttp_t, int> );
	static_assert( !std::is_nothrow_invocable_v<throwing_nttp_t, int> );
}

TEST_CASE( "bind_front and bind_back with runtime callable, invoke, binds arguments in order", "[functional][bind]" )
{
	static constexpr auto front = mclo::bind_front( &subtract, 10 );
	static constexpr auto back = mclo::bind_back( &subtract, 3 );

	STATIC_CHECK( front( 3 ) == 7 );
	STATIC_CHECK( back( 10 ) == 7 );
}

TEST_CASE( "bind_front and bind_back with NTTP callable, invoke, binds arguments in order", "[functional][bind]" )
{
	static constexpr auto front = mclo::bind_front<&subtract>( 10 );
	static constexpr auto back = mclo::bind_back<&subtract>( 3 );

	STATIC_CHECK( front( 3 ) == 7 );
	STATIC_CHECK( back( 10 ) == 7 );
}

TEST_CASE( "bind_front with NTTP callable and no bound arguments, wrapper type, is empty", "[functional][bind]" )
{
	static constexpr auto bound = mclo::bind_front<&subtract>();

	STATIC_CHECK( std::is_empty_v<decltype( bound )> );
	STATIC_CHECK( bound( 9, 4 ) == 5 );
}

TEST_CASE( "bind_front with mutable lambda, invoke repeatedly, mutates captured state", "[functional][bind]" )
{
	auto bound = mclo::bind_front(
		[ count = 0 ]( const int a, const int b ) mutable {
			count += a + b;
			return count;
		},
		10
	);

	CHECK( bound( 5 ) == 15 );
	CHECK( bound( 3 ) == 28 );
}

TEST_CASE(
	"bind_front and bind_back with rvalue-only callable, invoke as rvalue, forwards value category",
	"[functional][bind]"
)
{
	auto bound_front = mclo::bind_front( rvalue_only_callable{}, 4 );
	auto bound_back = mclo::bind_back( rvalue_only_callable{}, 7 );
	static_assert( !std::invocable<decltype( bound_front )&, int> );
	static_assert( std::invocable<decltype( bound_front )&&, int> );

	CHECK( std::move( bound_front )( 2 ) == 42 );
	CHECK( std::move( bound_back )( 3 ) == 37 );
}

TEST_CASE( "bind_front with move-only bound argument, invoke as rvalue, moves bound argument", "[functional][bind]" )
{
	auto bound = mclo::bind_front<&consume_unique>( std::make_unique<int>( 40 ) );
	static_assert( !std::invocable<decltype( bound )&, int> );
	static_assert( std::invocable<decltype( bound )&&, int> );

	CHECK( std::move( bound )( 2 ) == 42 );
}

TEST_CASE( "bind_front with NTTP member function pointer, invoke, mutates bound object", "[functional][bind]" )
{
	accumulator acc{ 1 };
	auto bound = mclo::bind_front<&accumulator::add>( &acc, 10 );

	CHECK( bound( 5 ) == 16 );
	CHECK( acc.base == 16 );
}

TEST_CASE(
	"bind_front with structural class NTTP having const-lvalue operator(), invoke, succeeds", "[functional][bind]"
)
{
	static constexpr auto bound = mclo::bind_front<const_lvalue_structural_callable{ 100 }>( 20 );

	STATIC_CHECK( bound( 3 ) == 123 );
}

static_assert( noexcept( mclo::bind_front( &subtract, 10 ) ) );
static_assert( noexcept( mclo::bind_front<&subtract>( 10 ) ) );
static_assert( noexcept( mclo::bind_back( &subtract, 3 ) ) );
static_assert( noexcept( mclo::bind_back<&subtract>( 3 ) ) );
