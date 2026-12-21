#include <catch2/catch_test_macros.hpp>

#include "mclo/container/span.hpp"
#include "mclo/memory/page_size.hpp"
#include "mclo/memory/virtual_memory.hpp"
#include "mclo/numeric/align.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <ranges>
#include <system_error>
#include <type_traits>
#include <utility>

static_assert( std::is_default_constructible_v<mclo::virtual_memory_region> );
static_assert( !std::is_copy_constructible_v<mclo::virtual_memory_region> );
static_assert( !std::is_copy_assignable_v<mclo::virtual_memory_region> );
static_assert( std::is_nothrow_move_constructible_v<mclo::virtual_memory_region> );
static_assert( std::is_nothrow_move_assignable_v<mclo::virtual_memory_region> );
static_assert( std::ranges::contiguous_range<mclo::virtual_memory_region> );
static_assert( std::ranges::sized_range<mclo::virtual_memory_region> );
static_assert( std::constructible_from<mclo::span<std::byte>, mclo::virtual_memory_region&> );
static_assert( std::constructible_from<mclo::span<const std::byte>, const mclo::virtual_memory_region&> );

TEST_CASE(
	"default constructed virtual_memory_region, inspect and operate, is empty and rejects subrange ops",
	"[virtual_memory]"
)
{
	mclo::virtual_memory_region region;

	CHECK( region.empty() );
	CHECK_FALSE( static_cast<bool>( region ) );
	CHECK( region.data() == nullptr );
	CHECK( region.size() == 0 );
	CHECK( region.begin() == region.end() );

	const auto commit_res = region.commit_all();
	CHECK_FALSE( commit_res.has_value() );
	CHECK( commit_res.error() == std::errc::invalid_argument );

	const auto decommit_res = region.decommit_all();
	CHECK_FALSE( decommit_res.has_value() );
	CHECK( decommit_res.error() == std::errc::invalid_argument );

	const auto protect_res = region.protect_all( mclo::virtual_memory_protection::read );
	CHECK_FALSE( protect_res.has_value() );
	CHECK( protect_res.error() == std::errc::invalid_argument );

	region.release();
	CHECK( region.empty() );
}

TEST_CASE( "virtual_memory_reserve and allocate, invalid sizes, return error", "[virtual_memory]" )
{
	const auto zero_reserve = mclo::virtual_memory_reserve( 0 );
	CHECK_FALSE( zero_reserve.has_value() );
	CHECK( zero_reserve.error() == std::errc::invalid_argument );

	const auto zero_alloc = mclo::virtual_memory_allocate( 0 );
	CHECK_FALSE( zero_alloc.has_value() );
	CHECK( zero_alloc.error() == std::errc::invalid_argument );

	const auto max_reserve = mclo::virtual_memory_reserve( std::numeric_limits<std::size_t>::max() );
	CHECK_FALSE( max_reserve.has_value() );

	const auto max_alloc = mclo::virtual_memory_allocate( std::numeric_limits<std::size_t>::max() );
	CHECK_FALSE( max_alloc.has_value() );
}

TEST_CASE(
	"virtual_memory_reserve, non-page-aligned size, rounds up to page size and converts to span", "[virtual_memory]"
)
{
	const std::size_t ps = mclo::page_size();
	REQUIRE( ps > 0 );

	auto reserved = mclo::virtual_memory_reserve( 1 );
	REQUIRE( reserved.has_value() );

	mclo::virtual_memory_region& region = *reserved;
	CHECK( static_cast<bool>( region ) );
	CHECK_FALSE( region.empty() );
	CHECK( region.data() != nullptr );
	CHECK( region.size() == ps );
	CHECK( mclo::is_aligned( reinterpret_cast<std::uintptr_t>( region.data() ), ps ) );

	const mclo::span<std::byte> view( region );
	CHECK( view.data() == region.data() );
	CHECK( view.size() == region.size() );

	const mclo::span<const std::byte> const_view( std::as_const( region ) );
	CHECK( const_view.data() == region.data() );
	CHECK( const_view.size() == region.size() );
}

TEST_CASE( "reserved virtual_memory_region, commit subrange, returns zeroed writable span", "[virtual_memory]" )
{
	const std::size_t ps = mclo::page_size();
	auto reserved = mclo::virtual_memory_reserve( ps * 4 );
	REQUIRE( reserved.has_value() );

	mclo::virtual_memory_region& region = *reserved;
	CHECK( region.size() == ps * 4 );

	const auto committed = region.commit( ps, ps * 2 );
	REQUIRE( committed.has_value() );
	CHECK( committed->data() == region.data() + ps );
	CHECK( committed->size() == ps * 2 );

	const bool all_zero = std::all_of( committed->begin(), committed->end(), []( const std::byte b ) noexcept {
		return b == std::byte{ 0 };
	} );
	CHECK( all_zero );

	( *committed )[ 0 ] = std::byte{ 0x5A };
	( *committed )[ committed->size() - 1 ] = std::byte{ 0xA5 };
	CHECK( ( *committed )[ 0 ] == std::byte{ 0x5A } );
	CHECK( ( *committed )[ committed->size() - 1 ] == std::byte{ 0xA5 } );
}

TEST_CASE(
	"committed virtual_memory_region, decommit subrange and recommit, zeroes only decommitted pages", "[virtual_memory]"
)
{
	const std::size_t ps = mclo::page_size();
	auto reserved = mclo::virtual_memory_reserve( ps * 3 );
	REQUIRE( reserved.has_value() );

	mclo::virtual_memory_region& region = *reserved;
	const auto all = region.commit_all();
	REQUIRE( all.has_value() );

	std::fill( all->begin(), all->end(), std::byte{ 0xCC } );

	// Decommit only the middle page
	const auto decommitted = region.decommit( ps, ps );
	REQUIRE( decommitted.has_value() );

	// Adjacent pages remain intact
	CHECK( ( *all )[ 0 ] == std::byte{ 0xCC } );
	CHECK( ( *all )[ ps - 1 ] == std::byte{ 0xCC } );
	CHECK( ( *all )[ ps * 2 ] == std::byte{ 0xCC } );
	CHECK( ( *all )[ ps * 3 - 1 ] == std::byte{ 0xCC } );

	// Recommitting the middle page returns fresh zero-initialized memory
	const auto recommitted = region.commit( ps, ps );
	REQUIRE( recommitted.has_value() );
	const bool middle_zero = std::all_of( recommitted->begin(), recommitted->end(), []( const std::byte b ) noexcept {
		return b == std::byte{ 0 };
	} );
	CHECK( middle_zero );
}

TEST_CASE(
	"committed virtual_memory_region, protect to read and back to read_write, preserves contents", "[virtual_memory]"
)
{
	const std::size_t ps = mclo::page_size();
	auto allocated = mclo::virtual_memory_allocate( ps * 2 );
	REQUIRE( allocated.has_value() );

	mclo::virtual_memory_region& region = *allocated;
	const mclo::span<std::byte> view( region );
	view[ 0 ] = std::byte{ 0x11 };
	view[ ps ] = std::byte{ 0x22 };

	const auto read_only = region.protect( 0, ps, mclo::virtual_memory_protection::read );
	REQUIRE( read_only.has_value() );
	CHECK( read_only->data() == region.data() );
	CHECK( read_only->size() == ps );
	CHECK( ( *read_only )[ 0 ] == std::byte{ 0x11 } );

	// Second page is still writable
	view[ ps ] = std::byte{ 0x33 };
	CHECK( view[ ps ] == std::byte{ 0x33 } );

	const auto rw = region.protect_all( mclo::virtual_memory_protection::read_write );
	REQUIRE( rw.has_value() );
	CHECK( rw->data() == region.data() );
	CHECK( rw->size() == ps * 2 );

	( *rw )[ 0 ] = std::byte{ 0x44 };
	CHECK( ( *rw )[ 0 ] == std::byte{ 0x44 } );
	CHECK( ( *rw )[ ps ] == std::byte{ 0x33 } );
}

TEST_CASE( "virtual_memory_allocate, read protection, returns readable zeroed region", "[virtual_memory]" )
{
	const std::size_t ps = mclo::page_size();
	auto allocated = mclo::virtual_memory_allocate( ps, mclo::virtual_memory_protection::read );
	REQUIRE( allocated.has_value() );

	const mclo::span<const std::byte> view( *allocated );
	CHECK( view.size() == ps );
	CHECK( view[ 0 ] == std::byte{ 0 } );
	CHECK( view[ ps - 1 ] == std::byte{ 0 } );
}

TEST_CASE( "virtual_memory_region, invalid subrange arguments, return invalid_argument", "[virtual_memory]" )
{
	const std::size_t ps = mclo::page_size();
	auto reserved = mclo::virtual_memory_reserve( ps * 2 );
	REQUIRE( reserved.has_value() );

	mclo::virtual_memory_region& region = *reserved;

	// Zero size
	CHECK( region.commit( 0, 0 ).error() == std::errc::invalid_argument );
	CHECK( region.decommit( 0, 0 ).error() == std::errc::invalid_argument );
	CHECK( region.protect( 0, 0, mclo::virtual_memory_protection::read ).error() == std::errc::invalid_argument );

	// Misaligned offset or size
	CHECK( region.commit( 1, ps ).error() == std::errc::invalid_argument );
	CHECK( region.commit( 0, ps + 1 ).error() == std::errc::invalid_argument );
	CHECK( region.decommit( 1, ps ).error() == std::errc::invalid_argument );
	CHECK( region.protect( 0, ps - 1, mclo::virtual_memory_protection::read ).error() == std::errc::invalid_argument );

	// Out of bounds and offset + size overflow
	CHECK( region.commit( ps, ps * 2 ).error() == std::errc::invalid_argument );
	CHECK( region.commit( ps * 2, ps ).error() == std::errc::invalid_argument );
	CHECK(
		region.commit( std::numeric_limits<std::size_t>::max() - ps + 1, ps ).error() == std::errc::invalid_argument
	);
}

TEST_CASE( "virtual_memory_region, move swap and release, transfer ownership cleanly", "[virtual_memory]" )
{
	const std::size_t ps = mclo::page_size();
	auto res_a = mclo::virtual_memory_allocate( ps );
	auto res_b = mclo::virtual_memory_allocate( ps * 2 );
	REQUIRE( res_a.has_value() );
	REQUIRE( res_b.has_value() );

	std::byte* const ptr_a = res_a->data();
	std::byte* const ptr_b = res_b->data();
	ptr_a[ 0 ] = std::byte{ 0xAA };
	ptr_b[ 0 ] = std::byte{ 0xBB };

	SECTION( "move construction transfers pointer and empties source" )
	{
		mclo::virtual_memory_region moved( std::move( *res_a ) );

		CHECK( moved.data() == ptr_a );
		CHECK( moved.size() == ps );
		CHECK( moved.data()[ 0 ] == std::byte{ 0xAA } );
		CHECK( res_a->empty() );
		CHECK( res_a->data() == nullptr );
	}

	SECTION( "move assignment replaces target and empties source" )
	{
		*res_a = std::move( *res_b );

		CHECK( res_a->data() == ptr_b );
		CHECK( res_a->size() == ps * 2 );
		CHECK( res_a->data()[ 0 ] == std::byte{ 0xBB } );
		CHECK( res_b->empty() );
	}

	SECTION( "self move assignment is safe" )
	{
		auto& self_ref = *res_a;
		*res_a = std::move( self_ref );

		CHECK( res_a->data() == ptr_a );
		CHECK( res_a->size() == ps );
		CHECK( res_a->data()[ 0 ] == std::byte{ 0xAA } );
	}

	SECTION( "move assignment from a region stored in the destination reservation" )
	{
		auto* const nested =
			std::construct_at( reinterpret_cast<mclo::virtual_memory_region*>( ptr_a ), std::move( *res_b ) );

		*res_a = std::move( *nested );

		REQUIRE( res_a->data() == ptr_b );
		CHECK( res_a->size() == ps * 2 );
		CHECK( res_a->data()[ 0 ] == std::byte{ 0xBB } );
	}

	SECTION( "swap exchanges ownership" )
	{
		using std::swap;
		swap( *res_a, *res_b );

		CHECK( res_a->data() == ptr_b );
		CHECK( res_a->size() == ps * 2 );
		CHECK( res_b->data() == ptr_a );
		CHECK( res_b->size() == ps );
	}

	SECTION( "release empties region and is idempotent" )
	{
		res_a->release();

		CHECK( res_a->empty() );
		CHECK( res_a->data() == nullptr );
		CHECK( res_a->size() == 0 );

		res_a->release();
		CHECK( res_a->empty() );
	}
}
