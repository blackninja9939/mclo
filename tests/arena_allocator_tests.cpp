#include <catch2/catch_test_macros.hpp>

#include "mclo/allocator/arena_allocator.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <list>
#include <new>
#include <string>
#include <utility>
#include <vector>

namespace
{
	[[nodiscard]] bool is_aligned_ptr( const void* const ptr, const std::size_t alignment ) noexcept
	{
		return ( reinterpret_cast<std::uintptr_t>( ptr ) % alignment ) == 0;
	}
}

TEST_CASE( "freshly constructed memory_arena, reset, remains usable", "[allocator][arena_allocator]" )
{
	mclo::memory_arena arena( 64 );

	arena.reset();

	void* const ptr = arena.allocate( 16 );
	CHECK( ptr != nullptr );
}

TEST_CASE( "freshly constructed memory_arena, reset_consolidate, remains usable", "[allocator][arena_allocator]" )
{
	mclo::memory_arena arena( 64 );

	arena.reset_consolidate();

	void* const ptr = arena.allocate( 16 );
	CHECK( ptr != nullptr );
}

TEST_CASE( "default-constructed memory_arena, allocate, lazily allocates a chunk", "[allocator][arena_allocator]" )
{
	mclo::memory_arena arena;

	arena.reset();
	arena.reset_consolidate();
	void* const ptr = arena.allocate( 32 );

	REQUIRE( ptr != nullptr );
	std::memset( ptr, 0xCD, 32 );
}

TEST_CASE( "zero-sized memory_arena, allocate, lazily allocates a chunk", "[allocator][arena_allocator]" )
{
	mclo::memory_arena arena( 0 );

	arena.reset();
	arena.reset_consolidate();
	void* const ptr = arena.allocate( 32 );

	REQUIRE( ptr != nullptr );
	std::memset( ptr, 0xAB, 32 );
}

TEST_CASE( "memory_arena after growth, reset, reuses all existing chunks", "[allocator][arena_allocator]" )
{
	mclo::memory_arena arena( 64 );
	void* const first_chunk_ptr = arena.allocate( 48, 8 );
	void* const second_chunk_ptr = arena.allocate( 128, 8 ); // Forces a second chunk
	REQUIRE( first_chunk_ptr != nullptr );
	REQUIRE( second_chunk_ptr != nullptr );

	arena.reset();

	// Both chunks should be reused in order, returning the exact same addresses without new growth
	void* const reused_first = arena.allocate( 48, 8 );
	void* const reused_second = arena.allocate( 128, 8 );
	CHECK( reused_first == first_chunk_ptr );
	CHECK( reused_second == second_chunk_ptr );
}

TEST_CASE(
	"memory_arena with multiple chunks, large allocation skips small chunk then later reuses it",
	"[allocator][arena_allocator]"
)
{
	mclo::memory_arena arena( 32 );
	void* const c0 = arena.allocate( 32, 8 );
	void* const c1 = arena.allocate( 64, 8 );
	void* const c2 = arena.allocate( 256, 8 );
	REQUIRE( c0 != nullptr );
	REQUIRE( c1 != nullptr );
	REQUIRE( c2 != nullptr );

	arena.reset();

	// Use c0, then request 200 bytes (skips c1, reuses c2), then request 48 bytes (should reuse c1!)
	void* const r0 = arena.allocate( 32, 8 );
	void* const r2 = arena.allocate( 200, 8 );
	void* const r2_fill = arena.allocate( 56, 8 );
	void* const r1 = arena.allocate( 48, 8 );
	CHECK( r0 == c0 );
	CHECK( r2 == c2 );
	CHECK( r2_fill != nullptr );
	CHECK( r1 == c1 );
}

TEST_CASE(
	"memory_arena after growth, reset_consolidate, serves combined capacity from single chunk",
	"[allocator][arena_allocator]"
)
{
	mclo::memory_arena arena( 64 );
	( void )arena.allocate( 64, 8 );
	( void )arena.allocate( 128, 8 );

	arena.reset_consolidate();

	// Combined capacity is at least 192 bytes; both allocations should be contiguous in the single consolidated chunk
	auto* const a = static_cast<std::byte*>( arena.allocate( 96, 8 ) );
	auto* const b = static_cast<std::byte*>( arena.allocate( 96, 8 ) );
	REQUIRE( a != nullptr );
	REQUIRE( b != nullptr );
	CHECK( b == a + 96 );
}

TEST_CASE(
	"memory_arena, various alignments and growth, returns aligned non-overlapping memory",
	"[allocator][arena_allocator]"
)
{
	mclo::memory_arena arena( 64 );
	constexpr std::size_t alignments[] = { 1, 2, 4, 8, 16, 32, 64, 128, 256 };

	struct block
	{
		std::byte* ptr;
		std::size_t size;
		std::byte fill;
	};
	std::vector<block> blocks;

	std::byte pattern{ 1 };
	for ( const std::size_t align : alignments )
	{
		// Misalign bump pointer deliberately before each aligned allocation
		auto* const pad = static_cast<std::byte*>( arena.allocate( 1, 1 ) );
		*pad = std::byte{ 0xFF };

		const std::size_t sz = align + 7;
		auto* const ptr = static_cast<std::byte*>( arena.allocate( sz, align ) );
		REQUIRE( ptr != nullptr );
		CHECK( is_aligned_ptr( ptr, align ) );
		std::memset( ptr, static_cast<int>( pattern ), sz );
		blocks.push_back( { ptr, sz, pattern } );
		pattern = static_cast<std::byte>( static_cast<unsigned>( pattern ) + 1 );
	}

	// Verify no block overwrote any other block
	for ( const auto& b : blocks )
	{
		for ( std::size_t i = 0; i < b.size; ++i )
		{
			CHECK( b.ptr[ i ] == b.fill );
		}
	}
}

TEST_CASE(
	"memory_arena, move construct, transfers chunks and moved-from arena remains reusable",
	"[allocator][arena_allocator]"
)
{
	mclo::memory_arena source( 64 );
	void* const first_ptr = source.allocate( 16, 8 );

	mclo::memory_arena moved( std::move( source ) );
	moved.reset();

	CHECK( moved.allocate( 16, 8 ) == first_ptr );
	source.reset();
	CHECK( source.allocate( 16, 8 ) != nullptr );
}

TEST_CASE( "memory_arena, move assign, releases destination and transfers chunks", "[allocator][arena_allocator]" )
{
	mclo::memory_arena destination( 64 );
	mclo::memory_arena source( 128 );
	void* const source_ptr = source.allocate( 32, 8 );

	destination = std::move( source );
	destination.reset();

	CHECK( destination.allocate( 32, 8 ) == source_ptr );
}

TEST_CASE( "memory_arena, self move assign, remains usable", "[allocator][arena_allocator]" )
{
	mclo::memory_arena arena( 64 );
	( void )arena.allocate( 16, 8 );

	mclo::memory_arena& alias = arena;
	arena = std::move( alias );

	CHECK( arena.allocate( 16, 8 ) != nullptr );
}

TEST_CASE(
	"memory_arena, release then allocate, frees chunks and lazily allocates again", "[allocator][arena_allocator]"
)
{
	mclo::memory_arena arena( 64 );
	( void )arena.allocate( 32, 8 );

	arena.release();
	arena.reset();
	arena.reset_consolidate();
	void* const fresh = arena.allocate( 32, 8 );

	CHECK( fresh != nullptr );
}

TEST_CASE( "memory_arena, overflowing allocation size, throws std::bad_alloc", "[allocator][arena_allocator]" )
{
	mclo::memory_arena arena( 64 );

	CHECK_THROWS_AS( ( void )arena.allocate( std::numeric_limits<std::size_t>::max(), 16 ), std::bad_alloc );
}

TEST_CASE(
	"arena_allocator, overflowing element count, throws std::bad_array_new_length", "[allocator][arena_allocator]"
)
{
	mclo::memory_arena arena( 64 );
	mclo::arena_allocator<std::uint64_t> allocator( arena );

	CHECK_THROWS_AS( ( void )allocator.allocate( std::numeric_limits<std::size_t>::max() ), std::bad_array_new_length );
}

TEST_CASE(
	"arena_allocator, rebind and equality, compares equal iff sharing same arena", "[allocator][arena_allocator]"
)
{
	mclo::memory_arena arena1( 256 );
	mclo::memory_arena arena2( 256 );

	const mclo::arena_allocator<int> alloc1( arena1 );
	const mclo::arena_allocator<double> rebound( alloc1 );
	const mclo::arena_allocator<int> alloc2( arena2 );

	CHECK( alloc1 == rebound );
	CHECK_FALSE( alloc1 != rebound );
	CHECK( alloc1 != alloc2 );
	CHECK( alloc1 == arena1 );
	CHECK_FALSE( alloc1 == arena2 );
}

TEST_CASE(
	"std::vector with arena_allocator, push_back across growth, stores all elements", "[allocator][arena_allocator]"
)
{
	mclo::memory_arena arena( 256 );
	std::vector<int, mclo::arena_allocator<int>> vec{ mclo::arena_allocator<int>( arena ) };

	for ( int i = 0; i < 100; ++i )
	{
		vec.push_back( i );
	}

	CHECK( vec.size() == 100 );
	CHECK( vec[ 99 ] == 99 );
}

TEST_CASE( "std::list with arena_allocator, emplace_back, allocates nodes from arena", "[allocator][arena_allocator]" )
{
	mclo::memory_arena arena( 256 );
	std::list<std::string, mclo::arena_allocator<std::string>> list{ mclo::arena_allocator<std::string>( arena ) };

	list.emplace_back( "hello" );
	list.emplace_back( "arena" );

	CHECK( list.size() == 2 );
	CHECK( list.front() == "hello" );
	CHECK( list.back() == "arena" );
}
