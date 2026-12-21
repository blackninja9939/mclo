#include <catch2/catch_test_macros.hpp>

#include "test_alignment.hpp"

#include "mclo/allocator/arena_allocator.hpp"
#include "mclo/debug/asan.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <list>
#include <memory>
#include <new>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

static_assert( !std::is_copy_constructible_v<mclo::memory_arena::scoped_mark> );
static_assert( !std::is_copy_assignable_v<mclo::memory_arena::scoped_mark> );
static_assert( !std::is_move_constructible_v<mclo::memory_arena::scoped_mark> );
static_assert( !std::is_move_assignable_v<mclo::memory_arena::scoped_mark> );

TEST_CASE( "freshly constructed memory_arena, reset, remains usable", "[allocator][arena_allocator]" )
{
	mclo::memory_arena arena( 64 );

	arena.reset();

	void* const ptr = arena.allocate( 16 );
	CHECK( ptr != nullptr );
}

TEST_CASE(
	"single-chunk memory_arena, reset_consolidate, reuses existing chunk without reallocating",
	"[allocator][arena_allocator]"
)
{
	mclo::memory_arena arena( 64 );
	void* const first = arena.allocate( 16, 8 );
	REQUIRE( first != nullptr );

	arena.reset_consolidate();

	CHECK( arena.allocate( 16, 8 ) == first );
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
	"memory_arena after splicing largest chunk into middle, repeated larger requests, grows geometrically",
	"[allocator][arena_allocator]"
)
{
	mclo::memory_arena arena( 32 );
	( void )arena.allocate( 32, 1 );
	( void )arena.allocate( 64, 1 );
	( void )arena.allocate( 256, 1 );

	// Splice a 512-byte chunk after the 32-byte head, leaving [32, 512, 64, 256].
	arena.reset();
	( void )arena.allocate( 32, 1 );
	( void )arena.allocate( 300, 1 );

	// Next larger request must double from the 512-byte chunk (1024), not from the 256-byte tail (600).
	arena.reset();
	( void )arena.allocate( 32, 1 );
	auto* const a = static_cast<std::byte*>( arena.allocate( 600, 1 ) );
	auto* const b = static_cast<std::byte*>( arena.allocate( 424, 1 ) );
	REQUIRE( a != nullptr );
	REQUIRE( b != nullptr );
	CHECK( b == a + 600 );

	// A subsequent 601-byte request after reset reuses the 1024-byte chunk rather than allocating a new one.
	arena.reset();
	( void )arena.allocate( 32, 1 );
	CHECK( arena.allocate( 601, 1 ) == a );
}

TEST_CASE(
	"memory_arena with largest chunk consumed before small tail chunk, larger request, grows from largest chunk",
	"[allocator][arena_allocator]"
)
{
	mclo::memory_arena arena( 32 );
	( void )arena.allocate( 32, 1 );
	( void )arena.allocate( 64, 1 );
	( void )arena.allocate( 600, 1 );

	// Splice 600 before 64 -> [32, 600, 64], then consume 64 so the 64-byte chunk is current and at the tail.
	arena.reset();
	( void )arena.allocate( 32, 1 );
	( void )arena.allocate( 600, 1 );
	( void )arena.allocate( 64, 1 );

	// Growth must still double from 600 (1200 bytes) rather than allocating an exact 601-byte chunk.
	auto* const a = static_cast<std::byte*>( arena.allocate( 601, 1 ) );
	auto* const b = static_cast<std::byte*>( arena.allocate( 599, 1 ) );
	REQUIRE( a != nullptr );
	REQUIRE( b != nullptr );
	CHECK( b == a + 601 );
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
	"memory_arena after reset_consolidate, growth, doubles from consolidated capacity", "[allocator][arena_allocator]"
)
{
	mclo::memory_arena arena( 64 );
	( void )arena.allocate( 64, 1 );
	( void )arena.allocate( 128, 1 );

	arena.reset_consolidate();
	( void )arena.allocate( 192, 1 );

	// Growth after filling the 192-byte consolidated chunk should allocate 384 bytes (192 * 2), not 256 (128 * 2).
	auto* const a = static_cast<std::byte*>( arena.allocate( 1, 1 ) );
	auto* const b = static_cast<std::byte*>( arena.allocate( 383, 1 ) );
	REQUIRE( a != nullptr );
	REQUIRE( b != nullptr );
	CHECK( b == a + 1 );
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
		CHECK( test::is_aligned_ptr( ptr, align ) );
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

TEST_CASE(
	"memory_arena containing another arena, move assign from nested arena, retains its allocations",
	"[allocator][arena_allocator]"
)
{
	mclo::memory_arena outer;
	mclo::arena_allocator<mclo::memory_arena> allocator( outer );
	auto* const inner = std::construct_at( allocator.allocate( 1 ), 64u );
	void* const first = inner->allocate( 32, 8 );

	outer = std::move( *inner );

	CHECK( outer.allocate( 32, 8 ) == static_cast<std::byte*>( first ) + 32 );
	outer.reset();
	CHECK( outer.allocate( 32, 8 ) == first );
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

TEST_CASE( "memory_arena after release, subsequent growth, resets max chunk size", "[allocator][arena_allocator]" )
{
	mclo::memory_arena arena( 64 );
	( void )arena.allocate( 64, 1 );
	( void )arena.allocate( 256, 1 );

	arena.release();
	( void )arena.allocate( 32, 1 );

	// Growth should double from the new 32-byte chunk (64 bytes), not the released 256-byte chunk (512 bytes).
	auto* const a = static_cast<std::byte*>( arena.allocate( 1, 1 ) );
	auto* const b = static_cast<std::byte*>( arena.allocate( 63, 1 ) );
	auto* const c = static_cast<std::byte*>( arena.allocate( 1, 1 ) );
	REQUIRE( a != nullptr );
	REQUIRE( b != nullptr );
	REQUIRE( c != nullptr );
	CHECK( b == a + 1 );
	CHECK( c != b + 63 );
}

TEST_CASE(
	"memory_arena, save_mark and reset_to_mark within chunk, reuses memory from mark", "[allocator][arena_allocator]"
)
{
	mclo::memory_arena arena( 128 );
	auto* const kept = static_cast<std::byte*>( arena.allocate( 16, 1 ) );
	REQUIRE( kept != nullptr );
	std::memset( kept, 0x5A, 16 );

	const auto mark1 = arena.save_mark();
	const auto mark2 = arena.save_mark();
	CHECK( mark1 == mark2 );

	void* const scratch = arena.allocate( 32, 1 );
	CHECK( arena.save_mark() != mark1 );

	arena.reset_to_mark( mark1 );

	CHECK( arena.save_mark() == mark1 );
	CHECK( arena.allocate( 32, 1 ) == scratch );
	for ( std::size_t i = 0; i < 16; ++i )
	{
		CHECK( kept[ i ] == std::byte{ 0x5A } );
	}
}

TEST_CASE(
	"memory_arena, reset_to_mark across chunk growth, retains and reuses grown chunks", "[allocator][arena_allocator]"
)
{
	mclo::memory_arena arena( 64 );
	( void )arena.allocate( 32, 1 );

	const auto saved = arena.save_mark();
	void* const tail_in_first = arena.allocate( 32, 1 );
	void* const in_second = arena.allocate( 128, 1 );
	void* const in_third = arena.allocate( 256, 1 );

	arena.reset_to_mark( saved );

	CHECK( arena.allocate( 32, 1 ) == tail_in_first );
	CHECK( arena.allocate( 128, 1 ) == in_second );
	CHECK( arena.allocate( 256, 1 ) == in_third );
}

TEST_CASE(
	"empty memory_arena, save_mark then allocate then reset_to_mark, retains lazily allocated chunk",
	"[allocator][arena_allocator]"
)
{
	mclo::memory_arena arena;

	const auto empty_mark = arena.save_mark();
	CHECK( empty_mark == mclo::memory_arena::mark{} );

	void* const first = arena.allocate( 64, 1 );
	arena.reset_to_mark( empty_mark );

	CHECK( arena.allocate( 64, 1 ) == first );
}

TEST_CASE( "memory_arena, nested scoped_mark, rewinds automatically in LIFO order", "[allocator][arena_allocator]" )
{
	mclo::memory_arena arena( 128 );
	( void )arena.allocate( 16, 1 );

	std::byte* outer_alloc = nullptr;
	{
		const mclo::memory_arena::scoped_mark outer_scope( arena );
		outer_alloc = static_cast<std::byte*>( arena.allocate( 16, 1 ) );
		REQUIRE( outer_alloc != nullptr );

		void* inner_alloc = nullptr;
		{
			const mclo::memory_arena::scoped_mark inner_scope( arena );
			inner_alloc = arena.allocate( 128, 1 );
		}

		// Inner scope rewound back to outer_alloc + 16 while retaining the second chunk for reuse
		CHECK( arena.allocate( 16, 1 ) == outer_alloc + 16 );
		CHECK( arena.allocate( 128, 1 ) == inner_alloc );
	}

	// Outer scope rewound
	CHECK( arena.allocate( 16, 1 ) == outer_alloc );
}

TEST_CASE(
	"memory_arena, try_resize_in_place growing at bump tip, expands when capacity permits",
	"[allocator][arena_allocator]"
)
{
	mclo::memory_arena arena( 64 );
	auto* const ptr = static_cast<std::byte*>( arena.allocate( 16, 1 ) );
	REQUIRE( ptr != nullptr );

	CHECK( arena.try_resize_in_place( ptr, 16, 48 ) );
	CHECK( arena.allocate( 16, 1 ) == ptr + 48 );
}

TEST_CASE(
	"memory_arena, try_resize_in_place exceeding chunk capacity, returns false without moving tip",
	"[allocator][arena_allocator]"
)
{
	mclo::memory_arena arena( 64 );
	auto* const ptr = static_cast<std::byte*>( arena.allocate( 16, 1 ) );
	REQUIRE( ptr != nullptr );

	CHECK_FALSE( arena.try_resize_in_place( ptr, 16, 65 ) );
	CHECK_FALSE( arena.try_resize_in_place( ptr, 16, std::numeric_limits<std::size_t>::max() ) );
	CHECK( arena.allocate( 48, 1 ) == ptr + 16 );
}

TEST_CASE(
	"memory_arena, try_resize_in_place growing non-tip allocation, returns false without moving tip",
	"[allocator][arena_allocator]"
)
{
	mclo::memory_arena arena( 128 );
	auto* const first = static_cast<std::byte*>( arena.allocate( 16, 1 ) );
	auto* const second = static_cast<std::byte*>( arena.allocate( 16, 1 ) );
	REQUIRE( first != nullptr );
	REQUIRE( second != nullptr );

	CHECK_FALSE( arena.try_resize_in_place( first, 16, 32 ) );
	CHECK( arena.allocate( 16, 1 ) == second + 16 );
}

TEST_CASE(
	"memory_arena, try_resize_in_place shrinking, reclaims tail at tip and succeeds as no-op elsewhere",
	"[allocator][arena_allocator]"
)
{
	mclo::memory_arena arena( 128 );
	auto* const first = static_cast<std::byte*>( arena.allocate( 32, 1 ) );
	REQUIRE( first != nullptr );

	// Shrink at tip reclaims tail bytes
	CHECK( arena.try_resize_in_place( first, 32, 12 ) );
	auto* const second = static_cast<std::byte*>( arena.allocate( 20, 1 ) );
	CHECK( second == first + 12 );

	// Shrink non-tip returns true without moving the bump tip
	CHECK( arena.try_resize_in_place( first, 12, 4 ) );
	CHECK( arena.allocate( 8, 1 ) == second + 20 );
}

TEST_CASE(
	"memory_arena, try_resize_in_place on allocation from earlier chunk, does not modify current tip",
	"[allocator][arena_allocator]"
)
{
	mclo::memory_arena arena( 64 );
	auto* const in_first = static_cast<std::byte*>( arena.allocate( 64, 1 ) );
	auto* const in_second = static_cast<std::byte*>( arena.allocate( 16, 1 ) );
	REQUIRE( in_first != nullptr );
	REQUIRE( in_second != nullptr );

	CHECK_FALSE( arena.try_resize_in_place( in_first, 64, 80 ) );
	CHECK( arena.try_resize_in_place( in_first, 64, 32 ) );
	CHECK( arena.allocate( 16, 1 ) == in_second + 16 );
}

TEST_CASE(
	"memory_arena, try_resize_in_place on empty arena or null pointer, returns false", "[allocator][arena_allocator]"
)
{
	std::byte dummy{};
	mclo::memory_arena empty_arena;
	CHECK_FALSE( empty_arena.try_resize_in_place( nullptr, 0, 0 ) );
	CHECK_FALSE( empty_arena.try_resize_in_place( &dummy, 1, 8 ) );

	mclo::memory_arena arena( 64 );
	( void )arena.allocate( 16, 1 );
	CHECK_FALSE( arena.try_resize_in_place( nullptr, 0, 16 ) );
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

#if MCLO_ASAN_ENABLED
TEST_CASE(
	"memory_arena under ASan, allocate with alignment padding, unpoisons allocation and leaves padding and tail "
	"poisoned",
	"[allocator][arena_allocator][asan]"
)
{
	mclo::memory_arena arena( 128 );

	// Start 32-byte aligned so a 16-byte allocation guarantees 16 bytes of padding before the next 32-byte allocation.
	auto* const a = static_cast<std::byte*>( arena.allocate( 16, 32 ) );
	REQUIRE( a != nullptr );
	auto* const b = static_cast<std::byte*>( arena.allocate( 16, 32 ) );
	REQUIRE( b != nullptr );

	CHECK( b == a + 32 );
	CHECK( mclo::asan_region_is_poisoned( a, 16 ) == nullptr );
	CHECK( mclo::asan_address_is_poisoned( a + 16 ) );
	CHECK( mclo::asan_region_is_poisoned( b, 16 ) == nullptr );
	CHECK( mclo::asan_address_is_poisoned( b + 16 ) );
}

TEST_CASE(
	"memory_arena under ASan, try_resize_in_place, updates poisoned region for grow and shrink",
	"[allocator][arena_allocator][asan]"
)
{
	mclo::memory_arena arena( 128 );
	auto* const first = static_cast<std::byte*>( arena.allocate( 32, 8 ) );
	REQUIRE( first != nullptr );

	SECTION( "grow at tip unpoisons expanded bytes and leaves remainder poisoned" )
	{
		CHECK( arena.try_resize_in_place( first, 32, 48 ) );

		CHECK( mclo::asan_region_is_poisoned( first, 48 ) == nullptr );
		CHECK( mclo::asan_address_is_poisoned( first + 48 ) );
	}

	SECTION( "shrink at tip poisons reclaimed tail" )
	{
		CHECK( arena.try_resize_in_place( first, 32, 16 ) );

		CHECK( mclo::asan_region_is_poisoned( first, 16 ) == nullptr );
		CHECK( mclo::asan_address_is_poisoned( first + 16 ) );
	}

	SECTION( "shrink away from tip poisons shrunk tail without affecting later allocation" )
	{
		auto* const second = static_cast<std::byte*>( arena.allocate( 16, 8 ) );
		REQUIRE( second != nullptr );

		CHECK( arena.try_resize_in_place( first, 32, 16 ) );

		CHECK( mclo::asan_region_is_poisoned( first, 16 ) == nullptr );
		CHECK( mclo::asan_address_is_poisoned( first + 16 ) );
		CHECK( mclo::asan_region_is_poisoned( second, 16 ) == nullptr );
	}
}

TEST_CASE(
	"memory_arena under ASan, reset_to_mark and reset, poison reclaimed allocations across chunks",
	"[allocator][arena_allocator][asan]"
)
{
	mclo::memory_arena arena( 128 );
	auto* const kept = static_cast<std::byte*>( arena.allocate( 16, 8 ) );
	REQUIRE( kept != nullptr );

	const auto saved = arena.save_mark();
	auto* const scratch_same = static_cast<std::byte*>( arena.allocate( 16, 8 ) );
	auto* const scratch_next = static_cast<std::byte*>( arena.allocate( 256, 8 ) );
	REQUIRE( scratch_same != nullptr );
	REQUIRE( scratch_next != nullptr );

	SECTION( "reset_to_mark poisons allocations after mark and preserves earlier ones" )
	{
		arena.reset_to_mark( saved );

		CHECK( mclo::asan_region_is_poisoned( kept, 16 ) == nullptr );
		CHECK( mclo::asan_address_is_poisoned( scratch_same ) );
		CHECK( mclo::asan_address_is_poisoned( scratch_next ) );
	}

	SECTION( "reset poisons all previously allocated memory" )
	{
		arena.reset();

		CHECK( mclo::asan_address_is_poisoned( kept ) );
		CHECK( mclo::asan_address_is_poisoned( scratch_same ) );
		CHECK( mclo::asan_address_is_poisoned( scratch_next ) );
	}
}

TEST_CASE(
	"arena_allocator under ASan, deallocate, poisons deallocated block before arena reset",
	"[allocator][arena_allocator][asan]"
)
{
	mclo::memory_arena arena( 128 );
	mclo::arena_allocator<std::uint64_t> allocator( arena );
	std::uint64_t* const ptr = allocator.allocate( 4 );
	REQUIRE( ptr != nullptr );
	CHECK( mclo::asan_region_is_poisoned( ptr, 4 * sizeof( std::uint64_t ) ) == nullptr );

	allocator.deallocate( ptr, 4 );

	CHECK( mclo::asan_address_is_poisoned( ptr ) );
	CHECK( mclo::asan_address_is_poisoned( ptr + 3 ) );
}
#endif
