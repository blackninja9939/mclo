#include <catch2/catch_test_macros.hpp>

#include "../source/threading/linux_cpu_topology.hpp"

#include "mclo/threading/adaptive_waiter.hpp"
#include "mclo/threading/atomic_intrusive_forward_list.hpp"
#include "mclo/threading/condition_variable.hpp"
#include "mclo/threading/cpu_topology.hpp"
#include "mclo/threading/mutex.hpp"
#include "mclo/threading/thread_properties.hpp"

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <type_traits>
#include <vector>

static_assert( !std::is_copy_constructible_v<mclo::condition_variable> );
static_assert( !std::is_copy_assignable_v<mclo::condition_variable> );
static_assert( !std::is_move_constructible_v<mclo::condition_variable> );
static_assert( !std::is_move_assignable_v<mclo::condition_variable> );
static_assert( mclo::has_enum_size<mclo::thread_priority> );

namespace
{
#ifdef MCLO_OS_WINDOWS
	struct stepped_clock
	{
		using duration = std::chrono::milliseconds;
		using rep = duration::rep;
		using period = duration::period;
		using time_point = std::chrono::time_point<stepped_clock>;
		static constexpr bool is_steady = false;
		static inline thread_local int reads = 0;

		static time_point now() noexcept
		{
			return time_point{ duration{ reads++ / 2 } };
		}
	};

	struct throwing_rep
	{
		constexpr explicit throwing_rep( const int value = 0 )
			: m_value( value )
		{
		}

		operator double() const
		{
			if ( m_value != 0 )
			{
				throw std::runtime_error( "duration conversion" );
			}
			return 0;
		}

		auto operator<=>( const throwing_rep& ) const = default;

		int m_value;
	};
#endif

	struct list_node : mclo::intrusive_forward_list_hook<>
	{
		explicit list_node( const int v ) noexcept
			: value( v )
		{
		}

		int value;
	};

	struct sum_nodes
	{
		void operator()( list_node* node ) & noexcept
		{
			sum += node->value;
		}

		int& sum;
	};

	struct list_tag
	{
	};

	using tagged_hook = mclo::intrusive_forward_list_hook<list_tag>;
	tagged_hook* operator&( tagged_hook& ) = delete;

	struct tagged_node : list_node, tagged_hook
	{
		using list_node::list_node;

		void increment() noexcept
		{
			++value;
		}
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

#ifdef MCLO_OS_WINDOWS
TEST_CASE(
	"condition_variable, native wait expires before the deadline, returns a spurious wakeup",
	"[threading][condition_variable]"
)
{
	mclo::mutex mtx;
	mclo::condition_variable cv;
	std::unique_lock lock( mtx );
	stepped_clock::reads = 0;
	const stepped_clock::time_point deadline{ std::chrono::milliseconds{ 1 } };

	CHECK( cv.wait_until( lock, deadline ) == std::cv_status::no_timeout );
	CHECK( lock.owns_lock() );
}

TEST_CASE(
	"condition_variable, nonpositive wait_for, checks the predicate again on timeout", "[threading][condition_variable]"
)
{
	mclo::mutex mtx;
	mclo::condition_variable cv;
	std::unique_lock lock( mtx );

	for ( const auto timeout : { std::chrono::hours::zero(), std::chrono::hours::min() } )
	{
		int calls = 0;
		CHECK( cv.wait_for( lock, timeout, [ & ] { return ++calls == 2; } ) );
	}
}

TEST_CASE(
	"condition_variable, throwing duration conversion, preserves the lock and original deadline",
	"[threading][condition_variable]"
)
{
	using duration = std::chrono::duration<throwing_rep, std::nano>;
	using time_point = std::chrono::time_point<std::chrono::steady_clock, duration>;
	mclo::mutex mtx;
	mclo::condition_variable cv;
	std::unique_lock lock( mtx );

	SECTION( "wait_for propagates conversion exceptions" )
	{
		CHECK_THROWS_AS( cv.wait_for( lock, duration{ throwing_rep{ 1 } } ), std::runtime_error );
	}

	SECTION( "wait_until snapshots the deadline before invoking the predicate" )
	{
		time_point deadline{};
		CHECK_FALSE( cv.wait_until( lock, deadline, [ & ] {
			deadline = time_point{ duration{ throwing_rep{ 1 } } };
			return false;
		} ) );
	}
	CHECK( lock.owns_lock() );
}

TEST_CASE( "condition_variable, wait_for NaN, times out immediately", "[threading][condition_variable]" )
{
	mclo::mutex mtx;
	mclo::condition_variable cv;
	std::unique_lock lock( mtx );
	const std::chrono::duration<double> timeout{ std::numeric_limits<double>::quiet_NaN() };

	CHECK( cv.wait_for( lock, timeout ) == std::cv_status::timeout );
}
#endif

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

TEST_CASE(
	"Linux CPU topology, classifying cores from sysfs, uses complete core types or capacity",
	"[threading][cpu_topology]"
)
{
	mclo::cpu_topology topology{ { { 0x3 }, { 0x4 }, { std::uint64_t{ 1 } << 63 } } };
	std::map<std::string_view, std::string_view> sysfs;
	const auto read_line = [ & ]( const std::string_view path ) -> std::optional<std::string_view> {
		if ( const auto it = sysfs.find( path ); it != sysfs.end() )
		{
			return it->second;
		}
		return std::nullopt;
	};

	SECTION( "Intel lists include ranges, singletons and CPUs beyond the mask" )
	{
		sysfs[ "/sys/bus/event_source/devices/cpu_core/cpus" ] = "0-1,63-80";
		sysfs[ "/sys/bus/event_source/devices/cpu_atom/cpus" ] = "2";
		mclo::detail::classify_linux_cores( topology, read_line );

		CHECK( topology.m_is_hybrid );
		CHECK( topology.m_cores[ 0 ].m_class == mclo::core_class::performance );
		CHECK( topology.m_cores[ 1 ].m_class == mclo::core_class::efficiency );
		CHECK( topology.m_cores[ 2 ].m_class == mclo::core_class::performance );
	}

	SECTION( "split SMT siblings or differing boost frequencies alone cannot establish core types" )
	{
		SECTION( "split siblings" )
		{
			sysfs[ "/sys/bus/event_source/devices/cpu_core/cpus" ] = "0,63";
			sysfs[ "/sys/bus/event_source/devices/cpu_atom/cpus" ] = "1-2";
		}
		SECTION( "only boost frequencies" )
		{
			sysfs[ "/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq" ] = "5800000";
			sysfs[ "/sys/devices/system/cpu/cpu2/cpufreq/cpuinfo_max_freq" ] = "5600000";
			sysfs[ "/sys/devices/system/cpu/cpu63/cpufreq/cpuinfo_max_freq" ] = "5600000";
		}
		mclo::detail::classify_linux_cores( topology, read_line );

		CHECK_FALSE( topology.m_is_hybrid );
		for ( const mclo::cpu_core& core : topology.m_cores )
		{
			CHECK( core.m_class == mclo::core_class::unknown );
		}
	}

	SECTION( "scheduler capacity identifies the highest capacity cores without Intel lists" )
	{
		sysfs[ "/sys/devices/system/cpu/cpu0/cpu_capacity" ] = "512";
		sysfs[ "/sys/devices/system/cpu/cpu2/cpu_capacity" ] = "1024";
		sysfs[ "/sys/devices/system/cpu/cpu63/cpu_capacity" ] = "1024";
		mclo::detail::classify_linux_cores( topology, read_line );

		CHECK( topology.m_is_hybrid );
		CHECK( topology.m_cores[ 0 ].m_class == mclo::core_class::efficiency );
		CHECK( topology.m_cores[ 1 ].m_class == mclo::core_class::performance );
		CHECK( topology.m_cores[ 2 ].m_class == mclo::core_class::performance );
	}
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

TEST_CASE(
	"atomic_intrusive_forward_list, consume with an lvalue-only visitor, visits each node",
	"[threading][atomic_intrusive_forward_list]"
)
{
	list_node first( 1 );
	list_node second( 2 );
	mclo::atomic_intrusive_forward_list<list_node> list;
	list.push_front( first );
	list.push_front( second );
	int sum = 0;

	list.consume( sum_nodes{ sum } );

	CHECK( sum == 3 );
	CHECK( list.empty() );
}

TEST_CASE(
	"atomic_intrusive_forward_list with deleted hook address-of, consume by member pointer, preserves other tag",
	"[threading][atomic_intrusive_forward_list]"
)
{
	tagged_node node( 1 );
	mclo::atomic_intrusive_forward_list<tagged_node> other;
	mclo::atomic_intrusive_forward_list<tagged_node, list_tag> list;
	other.push_front( node );
	list.push_front( node );

	list.consume( &tagged_node::increment );

	CHECK( node.value == 2 );
	CHECK( list.empty() );
	CHECK( other.pop_front() == std::addressof( node ) );
}
