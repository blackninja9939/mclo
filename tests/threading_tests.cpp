#include <catch2/catch_test_macros.hpp>

#include "mclo/threading/adaptive_waiter.hpp"
#include "mclo/threading/atomic_intrusive_forward_list.hpp"
#include "mclo/threading/condition_variable.hpp"
#include "mclo/threading/cpu_topology.hpp"
#include "mclo/threading/mutex.hpp"

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <memory>
#include <thread>
#include <type_traits>
#include <vector>

static_assert( !std::is_copy_constructible_v<mclo::condition_variable> );
static_assert( !std::is_copy_assignable_v<mclo::condition_variable> );
static_assert( !std::is_move_constructible_v<mclo::condition_variable> );
static_assert( !std::is_move_assignable_v<mclo::condition_variable> );

namespace
{
	struct list_node : mclo::intrusive_forward_list_hook<>
	{
		explicit list_node( const int v ) noexcept
			: value( v )
		{
		}

		int value;
	};
}

TEST_CASE(
	"condition_variable, wait_for with move-only predicate and max duration, wakes on notify",
	"[threading][condition_variable]"
)
{
	mclo::mutex mtx;
	mclo::condition_variable cv;
	bool ready = false;

	std::jthread notifier( [ & ] {
		std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
		{
			const std::scoped_lock lock( mtx );
			ready = true;
		}
		cv.notify_one();
	} );

	auto token = std::make_unique<int>( 1 );
	std::unique_lock lock( mtx );
	const bool woken = cv.wait_for( lock, std::chrono::hours::max(), [ &ready, guard = std::move( token ) ]() {
		return ready && guard != nullptr;
	} );

	CHECK( woken );
	CHECK( ready );
}

TEST_CASE(
	"condition_variable, wait_for past short duration without notify, times out", "[threading][condition_variable]"
)
{
	mclo::mutex mtx;
	mclo::condition_variable cv;

	std::unique_lock lock( mtx );
	const bool result = cv.wait_for( lock, std::chrono::milliseconds( 5 ), [] { return false; } );

	CHECK_FALSE( result );
}

TEST_CASE(
	"adaptive_waiter, repeated wait calls, escalates from spinning to yielding cleanly", "[threading][adaptive_waiter]"
)
{
	mclo::adaptive_waiter waiter;

	for ( int i = 0; i < 20; ++i )
	{
		waiter.wait();
	}

	SUCCEED();
}

TEST_CASE( "query_cpu_topology, returns non-empty valid physical cores", "[threading][cpu_topology]" )
{
	const mclo::cpu_topology topology = mclo::query_cpu_topology();

	REQUIRE_FALSE( topology.m_cores.empty() );
	std::uint64_t combined_mask = 0;
	for ( const mclo::cpu_core& core : topology.m_cores )
	{
		CHECK( core.m_logical_mask != 0 );
		CHECK( ( combined_mask & core.m_logical_mask ) == 0 );
		combined_mask |= core.m_logical_mask;
		if ( !topology.m_is_hybrid )
		{
			CHECK( core.m_class == mclo::core_class::unknown );
		}
		else
		{
			CHECK( core.m_class != mclo::core_class::unknown );
		}
	}

	const unsigned int hw_threads = std::thread::hardware_concurrency();
	if ( hw_threads > 0 && hw_threads <= 64 )
	{
		CHECK( static_cast<unsigned int>( std::popcount( combined_mask ) ) == hw_threads );
	}
}

TEST_CASE(
	"atomic_intrusive_forward_list, concurrent push_front and single-consumer pop_front, preserves all nodes",
	"[threading][atomic_intrusive_forward_list]"
)
{
	constexpr int num_producers = 4;
	constexpr int per_producer = 500;
	constexpr int total = num_producers * per_producer;

	std::vector<list_node> nodes;
	nodes.reserve( total );
	for ( int i = 0; i < total; ++i )
	{
		nodes.emplace_back( i );
	}

	mclo::atomic_intrusive_forward_list<list_node> list;
	{
		std::vector<std::jthread> producers;
		for ( int p = 0; p < num_producers; ++p )
		{
			producers.emplace_back( [ &list, &nodes, p ] {
				for ( int i = 0; i < per_producer; ++i )
				{
					list.push_front( nodes[ static_cast<std::size_t>( p * per_producer + i ) ] );
				}
			} );
		}
	}

	int popped_count = 0;
	while ( const list_node* const node = list.pop_front() )
	{
		( void )node;
		++popped_count;
	}

	CHECK( popped_count == total );
	CHECK( list.empty() );
}
