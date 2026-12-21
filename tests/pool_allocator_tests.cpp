#include <catch2/catch_test_macros.hpp>

#include "test_alignment.hpp"

#include "mclo/allocator/pool_allocator.hpp"
#include "mclo/debug/asan.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <list>
#include <new>
#include <set>
#include <thread>
#include <type_traits>
#include <vector>

static_assert( !std::is_copy_constructible_v<mclo::memory_pool> );
static_assert( !std::is_copy_assignable_v<mclo::memory_pool> );
static_assert( !std::is_move_constructible_v<mclo::memory_pool> );
static_assert( !std::is_move_assignable_v<mclo::memory_pool> );
static_assert( !std::is_move_constructible_v<mclo::typed_memory_pool<int>> );

TEST_CASE(
	"memory_pool constructed with small chunk size and alignment, rounds up to pointer requirements",
	"[allocator][pool_allocator]"
)
{
	const mclo::memory_pool pool( 4, 1, 1 );

	CHECK( pool.chunk_count() == 4 );
	CHECK( pool.chunk_size() >= sizeof( void* ) );
	CHECK( pool.chunk_alignment() >= alignof( void* ) );
	CHECK( pool.chunk_size() % pool.chunk_alignment() == 0 );
}

TEST_CASE(
	"typed_memory_pool for overaligned type, allocate, returns pointer with requested alignment",
	"[allocator][pool_allocator]"
)
{
	mclo::typed_memory_pool<test::over_aligned<64>> pool( 4 );

	void* const ptr = pool.allocate( sizeof( test::over_aligned<64> ), alignof( test::over_aligned<64> ) );

	CHECK( pool.chunk_count() == 4 );
	CHECK( pool.chunk_alignment() >= alignof( test::over_aligned<64> ) );
	CHECK( pool.chunk_size() >= sizeof( test::over_aligned<64> ) );
	REQUIRE( ptr != nullptr );
	CHECK( test::is_aligned_ptr( ptr, alignof( test::over_aligned<64> ) ) );
	pool.deallocate( ptr, sizeof( test::over_aligned<64> ), alignof( test::over_aligned<64> ) );
}

TEST_CASE( "zero-chunk memory_pool, allocate, throws std::bad_alloc", "[allocator][pool_allocator]" )
{
	mclo::memory_pool pool( 0, 16, 8 );

	CHECK( pool.chunk_count() == 0 );
	CHECK_THROWS_AS( ( void )pool.allocate( 8, 8 ), std::bad_alloc );
}

TEST_CASE(
	"memory_pool, allocate until exhausted and deallocate, hands out unique chunks and reuses them",
	"[allocator][pool_allocator]"
)
{
	constexpr std::size_t count = 8;
	mclo::memory_pool pool( count, 32, 16 );

	std::vector<std::byte*> ptrs;
	for ( std::size_t i = 0; i < count; ++i )
	{
		auto* const p = static_cast<std::byte*>( pool.allocate( 32, 16 ) );
		REQUIRE( p != nullptr );
		CHECK( test::is_aligned_ptr( p, 16 ) );
		std::memset( p, static_cast<int>( i + 1 ), 32 );
		ptrs.push_back( p );
	}

	// Verify forward sequential ordering and intact data
	for ( std::size_t i = 0; i < count; ++i )
	{
		if ( i > 0 )
		{
			CHECK( ptrs[ i ] == ptrs[ i - 1 ] + pool.chunk_size() );
		}
		for ( std::size_t b = 0; b < 32; ++b )
		{
			CHECK( ptrs[ i ][ b ] == static_cast<std::byte>( i + 1 ) );
		}
	}

	// Exhausted pool throws std::bad_alloc
	CHECK_THROWS_AS( ( void )pool.allocate( 32, 16 ), std::bad_alloc );

	// Deallocating nullptr is a safe no-op
	pool.deallocate( nullptr, 32, 16 );
	CHECK_THROWS_AS( ( void )pool.allocate( 32, 16 ), std::bad_alloc );

	// Deallocating one chunk makes it immediately reusable
	pool.deallocate( ptrs[ 3 ], 32, 16 );
	void* const reused = pool.allocate( 32, 16 );
	CHECK( reused == ptrs[ 3 ] );

	for ( std::byte* const p : ptrs )
	{
		pool.deallocate( p, 32, 16 );
	}
}

TEST_CASE( "memory_pool, oversized size or alignment request, throws std::bad_alloc", "[allocator][pool_allocator]" )
{
	mclo::memory_pool pool( 4, 16, 8 );

	CHECK_THROWS_AS( ( void )pool.allocate( pool.chunk_size() + 1, 8 ), std::bad_alloc );
	CHECK_THROWS_AS( ( void )pool.allocate( 8, pool.chunk_alignment() * 2 ), std::bad_alloc );
}

TEST_CASE( "memory_pool constructor, overflowing chunk count, throws std::bad_alloc", "[allocator][pool_allocator]" )
{
	CHECK_THROWS_AS( mclo::memory_pool( std::numeric_limits<std::size_t>::max(), 16, 8 ), std::bad_alloc );
}

TEST_CASE(
	"pool_allocator, overflowing element count, throws std::bad_array_new_length", "[allocator][pool_allocator]"
)
{
	mclo::memory_pool pool( 4, 16, 8 );
	mclo::pool_allocator<std::uint64_t> allocator( pool );

	CHECK_THROWS_AS( ( void )allocator.allocate( std::numeric_limits<std::size_t>::max() ), std::bad_array_new_length );
}

TEST_CASE( "pool_allocator, rebind and equality, compares equal iff sharing same pool", "[allocator][pool_allocator]" )
{
	mclo::memory_pool pool1( 16, 64, alignof( std::max_align_t ) );
	mclo::memory_pool pool2( 16, 64, alignof( std::max_align_t ) );

	const mclo::pool_allocator<int> alloc1( pool1 );
	const mclo::pool_allocator<double> rebound( alloc1 );
	const mclo::pool_allocator<int> alloc2( pool2 );

	CHECK( alloc1 == rebound );
	CHECK_FALSE( alloc1 != rebound );
	CHECK( alloc1 != alloc2 );
	CHECK( alloc1 == pool1 );
	CHECK_FALSE( alloc1 == pool2 );
}

TEST_CASE(
	"std::list with pool_allocator, push_back and remove_if, allocates and reclaims nodes",
	"[allocator][pool_allocator]"
)
{
	// Large enough chunks for std::list nodes (including debug proxy/iterator nodes on MSVC)
	mclo::memory_pool pool( 256, 128, alignof( std::max_align_t ) );
	std::list<int, mclo::pool_allocator<int>> list{ mclo::pool_allocator<int>( pool ) };

	for ( int i = 0; i < 50; ++i )
	{
		list.push_back( i );
	}
	list.remove_if( []( int v ) { return v % 2 == 0; } );

	CHECK( list.size() == 25 );
}

TEST_CASE( "std::set with pool_allocator, insert, allocates nodes from pool", "[allocator][pool_allocator]" )
{
	mclo::memory_pool pool( 256, 128, alignof( std::max_align_t ) );
	std::set<int, std::less<>, mclo::pool_allocator<int>> set( std::less<>{}, mclo::pool_allocator<int>( pool ) );

	for ( int i = 0; i < 40; ++i )
	{
		set.insert( i * 3 );
	}

	CHECK( set.size() == 40 );
	CHECK( set.contains( 27 ) );
}

TEST_CASE(
	"memory_pool under multi-threaded contention, concurrent allocate/write/deallocate, has no corruption",
	"[allocator][pool_allocator]"
)
{
	constexpr std::size_t num_threads = 4;
	constexpr std::size_t batch_size = 16;
	constexpr std::size_t iterations = 2000;
	mclo::typed_memory_pool<std::uint64_t> pool( num_threads * batch_size );

	std::atomic<bool> corruption_detected{ false };
	std::vector<std::thread> threads;
	threads.reserve( num_threads );

	for ( std::size_t t = 0; t < num_threads; ++t )
	{
		threads.emplace_back( [ &, t ] {
			std::vector<std::uint64_t*> held;
			held.reserve( batch_size );

			for ( std::size_t iter = 0; iter < iterations; ++iter )
			{
				for ( std::size_t i = 0; i < batch_size; ++i )
				{
					auto* const p = static_cast<std::uint64_t*>(
						pool.allocate( sizeof( std::uint64_t ), alignof( std::uint64_t ) )
					);
					const std::uint64_t marker = ( static_cast<std::uint64_t>( t ) << 48 ) | ( iter << 16 ) | i;
					*p = marker;
					held.push_back( p );
				}

				for ( std::size_t i = 0; i < batch_size; ++i )
				{
					const std::uint64_t expected = ( static_cast<std::uint64_t>( t ) << 48 ) | ( iter << 16 ) | i;
					if ( *held[ i ] != expected )
					{
						corruption_detected.store( true, std::memory_order_relaxed );
					}
					pool.deallocate( held[ i ], sizeof( std::uint64_t ), alignof( std::uint64_t ) );
				}
				held.clear();
			}
		} );
	}

	for ( auto& th : threads )
	{
		th.join();
	}

	CHECK_FALSE( corruption_detected.load() );
}

#if MCLO_ASAN_ENABLED
TEST_CASE(
	"memory_pool under ASan, allocate and deallocate, poisons free chunks and chunk tails",
	"[allocator][pool_allocator][asan]"
)
{
	mclo::memory_pool pool( 2, 32, 8 );

	SECTION( "partial chunk allocation unpoisons requested bytes and leaves chunk tail poisoned" )
	{
		auto* const ptr = static_cast<std::byte*>( pool.allocate( 16, 8 ) );
		REQUIRE( ptr != nullptr );

		CHECK( mclo::asan_region_is_poisoned( ptr, 16 ) == nullptr );
		CHECK( mclo::asan_address_is_poisoned( ptr + 16 ) );

		pool.deallocate( ptr, 16, 8 );
	}

	SECTION( "deallocate poisons chunk and subsequent allocate unpoisons reused chunk" )
	{
		auto* const ptr = static_cast<std::byte*>( pool.allocate( 16, 8 ) );
		REQUIRE( ptr != nullptr );

		pool.deallocate( ptr, 16, 8 );

		CHECK( mclo::asan_address_is_poisoned( ptr ) );
		CHECK( mclo::asan_address_is_poisoned( ptr + 15 ) );

		auto* const reused = static_cast<std::byte*>( pool.allocate( 32, 8 ) );
		REQUIRE( reused != nullptr );

		CHECK( reused == ptr );
		CHECK( mclo::asan_region_is_poisoned( reused, 32 ) == nullptr );

		pool.deallocate( reused, 32, 8 );
	}

	SECTION( "zero-sized allocation stays poisoned and deallocates cleanly" )
	{
		auto* const ptr = static_cast<std::byte*>( pool.allocate( 0, 8 ) );
		REQUIRE( ptr != nullptr );

		CHECK( mclo::asan_address_is_poisoned( ptr ) );

		pool.deallocate( ptr, 0, 8 );
	}
}
#endif
