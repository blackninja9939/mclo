#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_all.hpp>

#include "mclo/container/span.hpp"
#include "mclo/container/virtual_vector.hpp"
#include "mclo/debug/asan.hpp"
#include "mclo/memory/page_size.hpp"
#include "mclo/platform/os_detection.hpp"

#include "test_lifetime.hpp"
#include "test_types.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <limits>
#include <ranges>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#if defined( MCLO_OS_LINUX ) || defined( MCLO_OS_ANDROID )
#include <sys/mman.h>
#endif

using namespace Catch::Matchers;

static_assert( std::is_default_constructible_v<mclo::virtual_vector<int>> );
static_assert( !std::is_copy_constructible_v<mclo::virtual_vector<int>> );
static_assert( !std::is_copy_assignable_v<mclo::virtual_vector<int>> );
static_assert( std::is_nothrow_move_constructible_v<mclo::virtual_vector<int>> );
static_assert( std::is_nothrow_move_assignable_v<mclo::virtual_vector<int>> );
static_assert( std::ranges::contiguous_range<mclo::virtual_vector<int>> );
static_assert( std::ranges::sized_range<mclo::virtual_vector<int>> );
static_assert( std::constructible_from<mclo::span<int>, mclo::virtual_vector<int>&> );
static_assert( std::constructible_from<mclo::span<const int>, const mclo::virtual_vector<int>&> );

namespace
{
	template <typename T>
	concept virtual_vector_element = requires { typename mclo::virtual_vector<T>; };

	struct incomplete;

	struct throwing_destructor
	{
		~throwing_destructor() noexcept( false );
	};

	static_assert( !virtual_vector_element<incomplete> );
	static_assert( !virtual_vector_element<int&> );
	static_assert( !virtual_vector_element<const int> );
	static_assert( !virtual_vector_element<volatile int> );
	static_assert( !virtual_vector_element<throwing_destructor> );

	struct throwing_on_nth
	{
		static inline int s_live = 0;
		static inline int s_remaining_before_throw = -1;

		int m_value = 0;

		throwing_on_nth()
		{
			if ( s_remaining_before_throw == 0 )
			{
				throw std::runtime_error( "intentional construction failure" );
			}
			if ( s_remaining_before_throw > 0 )
			{
				--s_remaining_before_throw;
			}
			++s_live;
		}

		explicit throwing_on_nth( const int value )
			: throwing_on_nth()
		{
			m_value = value;
		}

		throwing_on_nth( const throwing_on_nth& other )
			: throwing_on_nth()
		{
			m_value = other.m_value;
		}

		throwing_on_nth( throwing_on_nth&& ) = delete;

		~throwing_on_nth()
		{
			--s_live;
		}
	};

	struct throw_state_guard
	{
		explicit throw_state_guard( const int remaining ) noexcept
		{
			throwing_on_nth::s_live = 0;
			throwing_on_nth::s_remaining_before_throw = remaining;
		}

		~throw_state_guard()
		{
			throwing_on_nth::s_remaining_before_throw = -1;
		}
	};

	struct default_immovable
	{
		int m_value = 42;

		default_immovable() = default;
		default_immovable( const default_immovable& ) = delete;
		default_immovable& operator=( const default_immovable& ) = delete;
		default_immovable( default_immovable&& ) = delete;
		default_immovable& operator=( default_immovable&& ) = delete;
	};
}

TEST_CASE(
	"default constructed virtual_vector, inspect and modify, is empty with zero reservation", "[virtual_vector]"
)
{
	mclo::virtual_vector<int> vec;

	CHECK( vec.empty() );
	CHECK( vec.size() == 0 );
	CHECK( vec.capacity() == 0 );
	CHECK( vec.max_size() == 0 );
	CHECK( vec.committed_bytes() == 0 );
	CHECK( vec.reserved_bytes() == 0 );
	CHECK( vec.data() == nullptr );
	CHECK( vec.begin() == vec.end() );

	CHECK_THROWS_AS( vec.push_back( 1 ), std::length_error );
	CHECK_THROWS_AS( vec.emplace_back( 1 ), std::length_error );
	CHECK_THROWS_AS( vec.reserve( 1 ), std::length_error );
	CHECK_THROWS_AS( vec.resize( 1 ), std::length_error );
	CHECK_THROWS_AS( ( void )vec.at( 0 ), std::out_of_range );

	vec.reserve( 0 );
	vec.resize( 0 );
	vec.clear();
	vec.shrink_to_fit();
	CHECK( vec.empty() );
}

TEST_CASE( "virtual_vector constructed with zero max_capacity, makes no reservation", "[virtual_vector]" )
{
	mclo::virtual_vector<int> vec( 0 );

	CHECK( vec.empty() );
	CHECK( vec.max_size() == 0 );
	CHECK( vec.reserved_bytes() == 0 );
	CHECK( vec.committed_bytes() == 0 );
	CHECK( vec.data() == nullptr );
}

TEST_CASE( "virtual_vector constructed with overflowing max_capacity, throws bad_alloc", "[virtual_vector]" )
{
	CHECK_THROWS_AS( mclo::virtual_vector<std::uint64_t>( std::numeric_limits<std::size_t>::max() ), std::bad_alloc );
}

TEST_CASE(
	"virtual_vector, small max_capacity below one page, enforces exact max_size and clamps capacity", "[virtual_vector]"
)
{
	const std::size_t ps = mclo::page_size();
	mclo::virtual_vector<int> vec( 10 );

	CHECK( vec.empty() );
	CHECK( vec.size() == 0 );
	CHECK( vec.capacity() == 0 );
	CHECK( vec.max_size() == 10 );
	CHECK( vec.committed_bytes() == 0 );
	CHECK( vec.reserved_bytes() >= ps );

	for ( int i = 0; i < 10; ++i )
	{
		vec.push_back( i * 3 );
	}

	CHECK( vec.size() == 10 );
	CHECK( vec.capacity() == 10 );
	CHECK( vec.max_size() == 10 );
	CHECK( vec.committed_bytes() == ps );

	CHECK_THROWS_AS( vec.push_back( 999 ), std::length_error );
	CHECK_THROWS_AS( vec.emplace_back( 999 ), std::length_error );
	CHECK_THROWS_AS( vec.reserve( 11 ), std::length_error );
	CHECK_THROWS_AS( vec.resize( 11 ), std::length_error );
	CHECK( vec.size() == 10 );
}

TEST_CASE(
	"virtual_vector, push_back across multiple page boundaries, preserves element addresses and values",
	"[virtual_vector]"
)
{
	const std::size_t ps = mclo::page_size();
	const std::size_t ints_per_page = ps / sizeof( int );
	const std::size_t max_cap = ints_per_page * 4;

	mclo::virtual_vector<int> vec( max_cap, ps );

	std::vector<const int*> captured_pointers;
	captured_pointers.reserve( ints_per_page * 3 );

	for ( std::size_t i = 0; i < ints_per_page * 3; ++i )
	{
		const int& ref = vec.emplace_back( static_cast<int>( i ) );
		captured_pointers.push_back( &ref );
	}

	CHECK( vec.size() == ints_per_page * 3 );
	CHECK( vec.committed_bytes() == ps * 3 );
	CHECK( vec.capacity() == ints_per_page * 3 );

	for ( std::size_t i = 0; i < captured_pointers.size(); ++i )
	{
		CHECK( captured_pointers[ i ] == &vec[ i ] );
		CHECK( *captured_pointers[ i ] == static_cast<int>( i ) );
	}

	// Self-referencing push_back across a commit boundary stays valid because elements never move
	vec.push_back( vec[ 0 ] );
	CHECK( vec.back() == 0 );
	CHECK( vec.committed_bytes() == ps * 4 );
}

TEST_CASE(
	"virtual_vector of elements spanning pages, shrink and regrow, preserves the last live element", "[virtual_vector]"
)
{
	const std::size_t ps = mclo::page_size();

	SECTION( "element straddles the page boundary" )
	{
		using element = std::array<std::byte, 12>;
		const std::size_t per_page = ps / sizeof( element );
		mclo::virtual_vector<element> vec( per_page + 1, ps );
		vec.resize( per_page );
		vec.back().back() = std::byte{ 1 };
		CHECK( vec.capacity() == per_page );

		vec.emplace_back().back() = std::byte{ 2 };
		CHECK( vec.committed_bytes() == 2 * ps );
		CHECK( vec.back().back() == std::byte{ 2 } );
		vec.pop_back();
		vec.shrink_to_fit();

		CHECK( vec.committed_bytes() == ps );
		CHECK( vec.back().back() == std::byte{ 1 } );
		vec.emplace_back().back() = std::byte{ 3 };
		CHECK( vec.back().back() == std::byte{ 3 } );
	}

	SECTION( "each element occupies multiple pages" )
	{
		using element = std::array<std::byte, 65537>;
		mclo::virtual_vector<element> vec( 2, ps );
		vec.emplace_back().back() = std::byte{ 1 };
		const std::size_t first_bytes = ( ( sizeof( element ) + ps - 1 ) / ps ) * ps;
		CHECK( vec.committed_bytes() == first_bytes );
		vec.emplace_back().back() = std::byte{ 2 };
		vec.pop_back();
		vec.shrink_to_fit();

		CHECK( vec.committed_bytes() == first_bytes );
		vec.emplace_back().back() = std::byte{ 3 };
		CHECK( vec.front().back() == std::byte{ 1 } );
		CHECK( vec.back().back() == std::byte{ 3 } );
	}
}

TEST_CASE(
	"virtual_vector of immovable types, emplace_back and resize across pages, never moves elements", "[virtual_vector]"
)
{
	const std::size_t ps = mclo::page_size();

	SECTION( "emplace_back with test::immovable_value across multiple pages" )
	{
		const std::size_t count = ( ps / sizeof( test::immovable_value ) ) * 2 + 5;
		mclo::virtual_vector<test::immovable_value> vec( count, ps );

		const test::immovable_value* first_ptr = nullptr;
		for ( std::size_t i = 0; i < count; ++i )
		{
			auto& elem = vec.emplace_back( static_cast<int>( i ) );
			if ( i == 0 )
			{
				first_ptr = &elem;
			}
		}

		CHECK( vec.size() == count );
		CHECK( &vec[ 0 ] == first_ptr );
		CHECK( first_ptr->m_value == 0 );
		CHECK( vec.back().m_value == static_cast<int>( count - 1 ) );
	}

	SECTION( "resize with default-constructible immovable type" )
	{
		const std::size_t count = ( ps / sizeof( default_immovable ) ) * 2 + 3;
		mclo::virtual_vector<default_immovable> vec( count, ps );

		vec.resize( 5 );
		const default_immovable* const ptr0 = &vec[ 0 ];
		vec.resize( count );

		CHECK( vec.size() == count );
		CHECK( &vec[ 0 ] == ptr0 );
		CHECK( vec[ 0 ].m_value == 42 );
		CHECK( vec[ count - 1 ].m_value == 42 );
	}

	SECTION( "emplace_back with std::atomic<int>" )
	{
		mclo::virtual_vector<std::atomic<int>> vec( 64, ps );
		vec.emplace_back( 10 );
		vec.emplace_back( 20 );

		CHECK( vec[ 0 ].load() == 10 );
		CHECK( vec[ 1 ].load() == 20 );
	}
}

TEST_CASE(
	"virtual_vector, tracked object lifetimes, constructs and destroys every element accurately", "[virtual_vector]"
)
{
	test::lifetime_counters counters;

	{
		mclo::virtual_vector<test::tracked_object<true>> vec( 64 );

		vec.emplace_back( counters );
		vec.emplace_back( counters );
		vec.emplace_back( counters );
		CHECK( counters.m_live == 3 );
		CHECK( counters.m_constructions == 3 );
		CHECK( counters.m_destructions == 0 );

		vec.pop_back();
		CHECK( counters.m_live == 2 );
		CHECK( counters.m_destructions == 1 );

		vec.clear();
		CHECK( vec.empty() );
		CHECK( counters.m_live == 0 );
		CHECK( counters.m_destructions == 3 );

		vec.emplace_back( counters );
		vec.emplace_back( counters );
		CHECK( counters.m_live == 2 );
	}

	CHECK( counters.m_live == 0 );
	CHECK( counters.m_constructions == 5 );
	CHECK( counters.m_destructions == 5 );
}

TEST_CASE( "virtual_vector, throwing element constructor, maintains strong exception guarantee", "[virtual_vector]" )
{
	SECTION( "emplace_back throws on construction" )
	{
		throw_state_guard guard( 2 );
		mclo::virtual_vector<throwing_on_nth> vec( 16 );

		vec.emplace_back( 1 );
		vec.emplace_back( 2 );
		CHECK( vec.size() == 2 );
		CHECK( throwing_on_nth::s_live == 2 );

		CHECK_THROWS_AS( vec.emplace_back( 3 ), std::runtime_error );
		CHECK( vec.size() == 2 );
		CHECK( throwing_on_nth::s_live == 2 );
		CHECK( vec[ 0 ].m_value == 1 );
		CHECK( vec[ 1 ].m_value == 2 );
	}

	SECTION( "resize throws partway through growth" )
	{
		throw_state_guard guard( 5 );
		mclo::virtual_vector<throwing_on_nth> vec( 16 );

		vec.resize( 2 );
		CHECK( vec.size() == 2 );
		CHECK( throwing_on_nth::s_live == 2 );

		// 3 more succeed, 4th throws -> all 3 newly constructed must be rolled back
		CHECK_THROWS_AS( vec.resize( 10 ), std::runtime_error );
		CHECK( vec.size() == 2 );
		CHECK( throwing_on_nth::s_live == 2 );
	}
}

TEST_CASE(
	"virtual_vector of copy-only elements, push_back and resize from an existing element, copy the value",
	"[virtual_vector]"
)
{
	throw_state_guard guard( -1 );
	mclo::virtual_vector<throwing_on_nth> vec( 4 );
	vec.emplace_back( 42 );

	vec.push_back( vec.front() );
	vec.resize( 4, vec.front() );

	CHECK( vec[ 1 ].m_value == 42 );
	CHECK( vec.back().m_value == 42 );
	CHECK( throwing_on_nth::s_live == 4 );
}

TEST_CASE(
	"virtual_vector at a page boundary, construction throws during growth, restores capacity and elements",
	"[virtual_vector]"
)
{
	const std::size_t ps = mclo::page_size();
	const std::size_t per_page = ps / sizeof( throwing_on_nth );
	throw_state_guard guard( -1 );
	mclo::virtual_vector<throwing_on_nth> vec( per_page * 3, ps );
	vec.resize( per_page );
	vec.front().m_value = 42;
	std::size_t expected_pages = 1;

	SECTION( "emplace_back" )
	{
		throwing_on_nth::s_remaining_before_throw = 0;
		CHECK_THROWS_AS( vec.emplace_back( 1 ), std::runtime_error );
	}

	SECTION( "value initialization" )
	{
		throwing_on_nth::s_remaining_before_throw = 2;
		CHECK_THROWS_AS( vec.resize( 3 * per_page ), std::runtime_error );
	}

	SECTION( "copy construction with spare reserved capacity" )
	{
		vec.reserve( 2 * per_page );
		expected_pages = 2;
		throwing_on_nth::s_remaining_before_throw = static_cast<int>( per_page ) + 2;
		CHECK_THROWS_AS( vec.resize( 3 * per_page, vec.front() ), std::runtime_error );
	}

	CHECK( vec.size() == per_page );
	CHECK( vec.capacity() == expected_pages * per_page );
	CHECK( vec.committed_bytes() == expected_pages * ps );
	CHECK( throwing_on_nth::s_live == static_cast<int>( per_page ) );
	CHECK( vec.front().m_value == 42 );

	throwing_on_nth::s_remaining_before_throw = -1;
	vec.resize( expected_pages * per_page );
	vec.emplace_back( 7 );
	CHECK( vec.back().m_value == 7 );
}

#if defined( MCLO_OS_LINUX ) || defined( MCLO_OS_ANDROID )
TEST_CASE( "virtual_vector with a locked page, failed shrink_to_fit, can grow into the page", "[virtual_vector]" )
{
	const std::size_t ps = mclo::page_size();
	mclo::virtual_vector<std::byte> vec( 2 * ps, ps );
	vec.resize( 2 * ps );
	if ( ::mlock( vec.data() + ps, ps ) != 0 )
	{
		SKIP( "The environment does not permit locking a page" );
	}

	vec.resize( ps );
	vec.shrink_to_fit();
	CHECK( vec.committed_bytes() == 2 * ps );

	vec.push_back( std::byte{ 42 } );
	CHECK( vec.back() == std::byte{ 42 } );
	REQUIRE( ::munlock( vec.data() + ps, ps ) == 0 );
}
#endif

TEST_CASE(
	"virtual_vector, reserve and shrink_to_fit, commit and decommit pages without moving elements", "[virtual_vector]"
)
{
	const std::size_t ps = mclo::page_size();
	const std::size_t ints_per_page = ps / sizeof( int );
	mclo::virtual_vector<int> vec( ints_per_page * 4, ps );

	vec.reserve( ints_per_page * 3 );
	CHECK( vec.committed_bytes() == ps * 3 );
	CHECK( vec.capacity() == ints_per_page * 3 );
	CHECK( vec.empty() );

	vec.resize( ints_per_page * 3, 7 );
	const int* const first_ptr = &vec[ 0 ];
	CHECK( vec.size() == ints_per_page * 3 );

	// Shrink to 5 elements (fits in 1 page) and decommit trailing 2 pages
	vec.resize( 5 );
	CHECK( vec.committed_bytes() == ps * 3 );

	vec.shrink_to_fit();
	CHECK( vec.committed_bytes() == ps );
	CHECK( vec.capacity() == ints_per_page );
	CHECK( vec.max_size() == ints_per_page * 4 );
	CHECK( &vec[ 0 ] == first_ptr );
	CHECK( vec[ 0 ] == 7 );
	CHECK( vec[ 4 ] == 7 );

	// Clear + shrink_to_fit decommits everything while keeping reservation
	vec.clear();
	vec.shrink_to_fit();
	CHECK( vec.committed_bytes() == 0 );
	CHECK( vec.capacity() == 0 );
	CHECK( vec.max_size() == ints_per_page * 4 );

	// Can recommit and reuse after full decommit
	vec.push_back( 99 );
	CHECK( vec.size() == 1 );
	CHECK( vec[ 0 ] == 99 );
	CHECK( &vec[ 0 ] == first_ptr );
}

TEST_CASE(
	"virtual_vector, non-power-of-two commit_granularity, commits in configured step and clamps to reserved",
	"[virtual_vector]"
)
{
	const std::size_t ps = mclo::page_size();
	const std::size_t ints_per_page = ps / sizeof( int );
	mclo::virtual_vector<int> vec( ints_per_page * 5, ps * 3 );

	vec.push_back( 1 );
	CHECK( vec.committed_bytes() == ps * 3 );

	// Shrink to 1 page, then grow past 1 page: next commit adds 3 pages (total 4), then clamps final commit to 5
	vec.shrink_to_fit();
	CHECK( vec.committed_bytes() == ps );

	vec.resize( ints_per_page + 1, 2 );
	CHECK( vec.committed_bytes() == ps * 4 );

	vec.resize( ints_per_page * 5, 3 );
	CHECK( vec.committed_bytes() == ps * 5 );
	CHECK( vec.size() == ints_per_page * 5 );
	CHECK( vec[ 0 ] == 1 );
	CHECK( vec[ ints_per_page ] == 2 );
	CHECK( vec.back() == 3 );
}

TEST_CASE( "virtual_vector, accessors iterators and span conversion, match expected elements", "[virtual_vector]" )
{
	mclo::virtual_vector<int> vec( 16 );
	vec.push_back( 10 );
	vec.push_back( 20 );
	vec.push_back( 30 );

	CHECK( vec.front() == 10 );
	CHECK( vec.back() == 30 );
	CHECK( vec[ 1 ] == 20 );
	CHECK( vec.at( 2 ) == 30 );
	CHECK_THROWS_AS( ( void )vec.at( 3 ), std::out_of_range );

	const auto& cvec = vec;
	CHECK( cvec.front() == 10 );
	CHECK( cvec.back() == 30 );
	CHECK( cvec[ 1 ] == 20 );
	CHECK( cvec.at( 0 ) == 10 );
	CHECK_THROWS_AS( ( void )cvec.at( 3 ), std::out_of_range );

	const std::vector<int> expected_forward{ 10, 20, 30 };
	const std::vector<int> expected_reverse{ 30, 20, 10 };
	CHECK_THAT( vec, RangeEquals( expected_forward ) );
	CHECK( std::vector<int>( vec.rbegin(), vec.rend() ) == expected_reverse );
	CHECK( std::vector<int>( cvec.crbegin(), cvec.crend() ) == expected_reverse );

	const mclo::span<int> span_view( vec );
	CHECK( span_view.data() == vec.data() );
	CHECK( span_view.size() == 3 );
}

TEST_CASE( "virtual_vector, move and swap, transfer ownership and keep element addresses stable", "[virtual_vector]" )
{
	mclo::virtual_vector<std::string> a( 32 );
	a.emplace_back( "alpha" );
	a.emplace_back( "beta" );
	const std::string* const a0_ptr = &a[ 0 ];

	mclo::virtual_vector<std::string> b( 64 );
	b.emplace_back( "gamma" );
	const std::string* const b0_ptr = &b[ 0 ];

	SECTION( "move construction keeps pointers valid and leaves source empty" )
	{
		mclo::virtual_vector<std::string> moved( std::move( a ) );

		CHECK( moved.size() == 2 );
		CHECK( moved.max_size() == 32 );
		CHECK( &moved[ 0 ] == a0_ptr );
		CHECK( moved[ 0 ] == "alpha" );
		CHECK( moved[ 1 ] == "beta" );

		CHECK( a.empty() );
		CHECK( a.max_size() == 0 );
		CHECK( a.committed_bytes() == 0 );
		CHECK( a.data() == nullptr );
	}

	SECTION( "move assignment replaces target and leaves source empty" )
	{
		a = std::move( b );

		CHECK( a.size() == 1 );
		CHECK( a.max_size() == 64 );
		CHECK( &a[ 0 ] == b0_ptr );
		CHECK( a[ 0 ] == "gamma" );

		CHECK( b.empty() );
		CHECK( b.max_size() == 0 );
	}

	SECTION( "self move assignment is safe" )
	{
		auto& self_ref = a;
		a = std::move( self_ref );

		CHECK( a.size() == 2 );
		CHECK( &a[ 0 ] == a0_ptr );
		CHECK( a[ 0 ] == "alpha" );
	}

	SECTION( "swap exchanges contents and reservations" )
	{
		using std::swap;
		swap( a, b );

		CHECK( a.size() == 1 );
		CHECK( a.max_size() == 64 );
		CHECK( &a[ 0 ] == b0_ptr );

		CHECK( b.size() == 2 );
		CHECK( b.max_size() == 32 );
		CHECK( &b[ 0 ] == a0_ptr );
	}
}

TEST_CASE( "virtual_vector, equality and three-way comparisons, compare lexicographically", "[virtual_vector]" )
{
	mclo::virtual_vector<int> a( 16 );
	mclo::virtual_vector<int> b( 32 );

	a.push_back( 1 );
	a.push_back( 2 );
	b.push_back( 1 );
	b.push_back( 2 );

	CHECK( a == b );
	CHECK( ( a <=> b ) == std::strong_ordering::equal );

	b.push_back( 3 );
	CHECK( a != b );
	CHECK( a < b );
	CHECK( b > a );

	// Verify synth_three_way works for less-only types
	mclo::virtual_vector<test::less_only_value> la( 8 );
	mclo::virtual_vector<test::less_only_value> lb( 8 );
	la.push_back( test::less_only_value{ 1 } );
	lb.push_back( test::less_only_value{ 2 } );

	CHECK( ( la <=> lb ) == std::weak_ordering::less );
}

#if MCLO_ASAN_ENABLED
TEST_CASE(
	"virtual_vector under ASan, reserve grow shrink and clear, poisons committed unused tail with byte precision",
	"[virtual_vector][asan]"
)
{
	const std::size_t ps = mclo::page_size();
	mclo::virtual_vector<std::byte> vec( ps * 2, ps );

	SECTION( "reserve commits pages while keeping entire committed range poisoned" )
	{
		vec.reserve( 100 );

		REQUIRE( vec.committed_bytes() == ps );
		CHECK( mclo::asan_address_is_poisoned( vec.data() ) );
		CHECK( mclo::asan_address_is_poisoned( vec.data() + ps - 1 ) );
	}

	SECTION( "resize push_back pop_back and clear update poison boundary with byte precision" )
	{
		vec.resize( 5, std::byte{ 0x11 } );
		CHECK( mclo::asan_region_is_poisoned( vec.data(), 5 ) == nullptr );
		CHECK( mclo::asan_address_is_poisoned( vec.data() + 5 ) );

		vec.push_back( std::byte{ 0x22 } );
		CHECK( mclo::asan_region_is_poisoned( vec.data(), 6 ) == nullptr );
		CHECK( mclo::asan_address_is_poisoned( vec.data() + 6 ) );

		vec.pop_back();
		CHECK( mclo::asan_region_is_poisoned( vec.data(), 5 ) == nullptr );
		CHECK( mclo::asan_address_is_poisoned( vec.data() + 5 ) );

		vec.clear();
		CHECK( mclo::asan_address_is_poisoned( vec.data() ) );
	}

	SECTION( "grow across page boundary then shrink and shrink_to_fit preserves poisoned tail" )
	{
		vec.resize( ps + 7, std::byte{ 0x33 } );
		REQUIRE( vec.committed_bytes() == ps * 2 );
		CHECK( mclo::asan_region_is_poisoned( vec.data(), ps + 7 ) == nullptr );
		CHECK( mclo::asan_address_is_poisoned( vec.data() + ps + 7 ) );

		vec.resize( 3 );
		CHECK( mclo::asan_region_is_poisoned( vec.data(), 3 ) == nullptr );
		CHECK( mclo::asan_address_is_poisoned( vec.data() + 3 ) );
		CHECK( mclo::asan_address_is_poisoned( vec.data() + ps ) );

		vec.shrink_to_fit();
		CHECK( vec.committed_bytes() == ps );
		CHECK( mclo::asan_region_is_poisoned( vec.data(), 3 ) == nullptr );
		CHECK( mclo::asan_address_is_poisoned( vec.data() + 3 ) );
	}
}

TEST_CASE(
	"virtual_vector under ASan, throwing construction during growth, restores poisoned tail", "[virtual_vector][asan]"
)
{
	const std::size_t ps = mclo::page_size();
	const std::size_t per_page = ps / sizeof( throwing_on_nth );
	throw_state_guard guard( -1 );
	mclo::virtual_vector<throwing_on_nth> vec( per_page * 2, ps );
	vec.resize( 3 );
	CHECK( mclo::asan_region_is_poisoned( vec.data(), 3 * sizeof( throwing_on_nth ) ) == nullptr );
	CHECK( mclo::asan_address_is_poisoned( vec.data() + 3 ) );

	SECTION( "throw within already-committed page restores poisoned tail" )
	{
		throwing_on_nth::s_remaining_before_throw = 2;

		CHECK_THROWS_AS( vec.resize( 8 ), std::runtime_error );

		CHECK( vec.size() == 3 );
		CHECK( vec.committed_bytes() == ps );
		CHECK( mclo::asan_region_is_poisoned( vec.data(), 3 * sizeof( throwing_on_nth ) ) == nullptr );
		CHECK( mclo::asan_address_is_poisoned( vec.data() + 3 ) );
	}

	SECTION( "throw across newly committed page decommits and restores poisoned tail" )
	{
		throwing_on_nth::s_remaining_before_throw = static_cast<int>( per_page ) + 1;

		CHECK_THROWS_AS( vec.resize( per_page + 5 ), std::runtime_error );

		CHECK( vec.size() == 3 );
		CHECK( vec.committed_bytes() == ps );
		CHECK( mclo::asan_region_is_poisoned( vec.data(), 3 * sizeof( throwing_on_nth ) ) == nullptr );
		CHECK( mclo::asan_address_is_poisoned( vec.data() + 3 ) );
	}
}
#endif
