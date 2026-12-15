#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_all.hpp>

#include "fancy_pointer.hpp"

#include "mclo/threading/instanced_thread_local.hpp"

#include <array>
#include <cstdint>
#include <iterator>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

static_assert( std::forward_iterator<mclo::instanced_thread_local<int>::iterator> );
static_assert( std::forward_iterator<mclo::instanced_thread_local<int>::const_iterator> );
static_assert( !std::is_nothrow_default_constructible_v<mclo::instanced_thread_local<int>> );
static_assert( !std::is_nothrow_constructible_v<mclo::instanced_thread_local<int>, const std::allocator<int>&> );

using namespace Catch::Matchers;

namespace
{
	struct alignas( 256 ) over_aligned
	{
		std::array<int, 256 / sizeof( int )> values{};
	};

	struct small_value
	{
		explicit small_value( int value ) noexcept
			: n( value )
		{
		}

		void operator&() const = delete;

		int n;
	};

	struct throwing_type
	{
		throwing_type( std::nothrow_t, int i ) noexcept
			: i( i )
		{
		}

		throwing_type()
		{
			i = count.fetch_add( 1, std::memory_order_relaxed );
			if ( i >= 2 )
			{
				throw std::logic_error( "Fail" );
			}
		}

		auto operator<=>( const throwing_type& ) const noexcept = default;

		static inline std::atomic_int count{ 0 };
		int i = 0;
	};

	class limited_use_resource final : public std::pmr::memory_resource
	{
	public:
		explicit limited_use_resource( const std::size_t use_count ) noexcept
			: m_use_count( use_count )
		{
		}

	protected:
		[[nodiscard]] void* do_allocate( const std::size_t size, const std::size_t alignment ) override
		{
			if ( m_use_count == 0 )
			{
				throw std::bad_alloc();
			}
			--m_use_count;
			return std::pmr::new_delete_resource()->allocate( size, alignment );
		}

		void do_deallocate( void* const ptr, const std::size_t size, const std::size_t alignment ) override
		{
			std::pmr::new_delete_resource()->deallocate( ptr, size, alignment );
		}

		[[nodiscard]] bool do_is_equal( const std::pmr::memory_resource& other ) const noexcept override
		{
			return this == &other;
		}

	private:
		std::size_t m_use_count = 0;
	};
}

TEST_CASE( "instanced_thread_local get are unique across threads", "[instanced_thread_local]" )
{
	mclo::instanced_thread_local<int> object;
	int& i = object.get();

	std::jthread thread( [ & ] { CHECK( &object.get() != &i ); } );
}

TEST_CASE( "instanced_thread_local dereference same as get", "[instanced_thread_local]" )
{
	mclo::instanced_thread_local<int> object;
	CHECK( &object.get() == &*object );
}

TEST_CASE( "instanced_thread_local arrow operator same as get", "[instanced_thread_local]" )
{
	mclo::instanced_thread_local<int> object;
	CHECK( &object.get() == object.operator->() );
}

TEST_CASE( "instanced_thread_local iterate over contains all threads", "[instanced_thread_local]" )
{
	mclo::instanced_thread_local<int> object;
	object.get() = 0;
	std::vector<std::jthread> threads;

	for ( int i = 1; i < 10; ++i )
	{
		threads.emplace_back( [ &object, i ] { object.get() = i; } );
	}

	threads.clear();
	constexpr std::array<int, 10> expected = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 };
	CHECK_THAT( object, UnorderedRangeEquals( expected ) );
}

TEST_CASE( "instanced_thread_local custom allocator", "[instanced_thread_local]" )
{
	limited_use_resource resource( 3 );
	mclo::pmr::instanced_thread_local<int> object( &resource );
	{
		std::jthread a( [ & ] { object.get() = 1; } );
	}
	{
		std::jthread b( [ & ] { object.get() = 2; } );
	}
	object.get() = 0;
	CHECK( object.get_allocator() == &resource );
}

TEST_CASE( "instanced_thread_local custom allocator throws strong exception guarantee", "[instanced_thread_local]" )
{
	limited_use_resource resource( 2 );
	mclo::pmr::instanced_thread_local<int> object( &resource );
	{
		std::jthread a( [ & ] { object.get() = 1; } );
	}
	{
		std::jthread b( [ & ] { object.get() = 2; } );
	}

	CHECK_THROWS_AS( object.get(), std::bad_alloc );

	CHECK_THAT( object, UnorderedRangeEquals( std::array{ 1, 2 } ) );
}

TEST_CASE( "instanced_thread_local with fancy pointers, get, preserves over-alignment", "[instanced_thread_local]" )
{
	mclo::instanced_thread_local<over_aligned, fancy_allocator<over_aligned>> object;

	auto& value = object.get();
	value.values.front() = 42;

	CHECK( reinterpret_cast<std::uintptr_t>( std::addressof( value ) ) % alignof( over_aligned ) == 0 );
	CHECK( object.begin()->values.front() == 42 );
}

TEST_CASE( "PMR instanced_thread_local, construct a string, uses the supplied resource", "[instanced_thread_local]" )
{
	std::pmr::monotonic_buffer_resource resource;
	mclo::pmr::instanced_thread_local<std::pmr::string> object( &resource );

	auto& value = object.get( 128, 'a' );

	CHECK( value.size() == 128 );
	CHECK( value.get_allocator().resource() == &resource );
}

TEST_CASE( "instanced_thread_local custom type throws strong exception guarantee", "[instanced_thread_local]" )
{
	mclo::instanced_thread_local<throwing_type> object;
	{
		std::jthread a( [ & ] { ( void )object.get(); } );
		std::jthread b( [ & ] { ( void )object.get(); } );
	}

	CHECK_THROWS_AS( object.get(), std::logic_error );

	CHECK_THAT(
		object, UnorderedRangeEquals( std::array{ throwing_type( std::nothrow, 0 ), throwing_type( std::nothrow, 1 ) } )
	);
}

TEST_CASE( "instanced_thread_local with custom default value emplacement", "[instanced_thread_local]" )
{
	mclo::instanced_thread_local<int> object;
	const int value = object.get( 42 );
	CHECK( value == 42 );
}

TEST_CASE(
	"instanced_thread_local with custom default value emplacement does not override existing value",
	"[instanced_thread_local]"
)
{
	mclo::instanced_thread_local<int> object;
	object.get( 42 ) = 16;

	const int value = object.get( 42 );

	CHECK( value == 16 );
}

TEST_CASE( "unset instanced_thread_local_value, get an integer, returns zero", "[instanced_thread_local]" )
{
	mclo::instanced_thread_local_value<int> object;
	CHECK( object.get() == 0 );
}

TEST_CASE(
	"instanced_thread_local_value, get a non-default-constructible value, preserves it", "[instanced_thread_local]"
)
{
	mclo::instanced_thread_local_value<const small_value> object;

	object.set( small_value( 42 ) );

	CHECK( object.get().n == 42 );
}

TEST_CASE(
	"instanced_thread_local_value, store null and first member pointers, distinguishes them", "[instanced_thread_local]"
)
{
	mclo::instanced_thread_local_value<int small_value::*> object;

	object.set( nullptr );
	CHECK( object.get() == nullptr );

	object.set( &small_value::n );
	CHECK( object.get() == &small_value::n );
}

TEST_CASE( "instanced_thread_local_value set changes get result", "[instanced_thread_local]" )
{
	mclo::instanced_thread_local_value<int> object;
	object.set( 4 );
	CHECK( object.get() == 4 );
}

TEST_CASE( "instanced_thread_local_value get are unique across threads", "[instanced_thread_local]" )
{
	mclo::instanced_thread_local_value<int> object;
	object.set( 4 );

	std::jthread thread( [ & ] { CHECK( object.get() != 4 ); } );
}

TEST_CASE( "instanced_thread_local, const iteration, reads all thread instances", "[instanced_thread_local]" )
{
	mclo::instanced_thread_local<int> object;
	object.get() = 10;
	{
		std::jthread t( [ &object ] { object.get() = 20; } );
	}

	const auto& const_object = object;
	CHECK_THAT( const_object, UnorderedRangeEquals( std::array{ 10, 20 } ) );
}

TEST_CASE(
	"instanced_thread_local_value, float double const pointer and small struct, preserve exact values",
	"[instanced_thread_local]"
)
{
	struct small_pair
	{
		std::uint16_t a;
		std::uint16_t b;
		bool operator==( const small_pair& ) const = default;
	};

	mclo::instanced_thread_local_value<float> float_val;
	float_val.set( 3.25f );
	CHECK( float_val.get() == 3.25f );

	mclo::instanced_thread_local_value<double> double_val;
	double_val.set( 6.5 );
	CHECK( double_val.get() == 6.5 );

	const int target = 99;
	mclo::instanced_thread_local_value<const int*> ptr_val;
	ptr_val.set( &target );
	CHECK( ptr_val.get() == &target );

	mclo::instanced_thread_local_value<small_pair> struct_val;
	struct_val.set( small_pair{ 12, 34 } );
	CHECK( struct_val.get() == small_pair{ 12, 34 } );
}
