#include <catch2/catch_approx.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_all.hpp>

#include "test_lifetime.hpp"

#include "mclo/container/graph/algorithms.hpp"
#include "mclo/container/graph/dot.hpp"
#include "mclo/container/graph/graph.hpp"
#include "mclo/meta/type_list.hpp"
#include "mclo/random/random_generator.hpp"
#include "mclo/random/xoshiro256plusplus.hpp"

#include <array>
#include <memory>
#include <memory_resource>
#include <ranges>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <vector>

using namespace Catch::Matchers;

// Compile-time type safety and API constraint checks
static_assert( !std::same_as<mclo::directed_graph<int>::node_handle, mclo::directed_graph<int>::edge_handle> );
static_assert( !std::same_as<mclo::directed_graph<int>::node_handle, mclo::undirected_graph<int>::node_handle> );
static_assert( !std::same_as<mclo::directed_graph<int>::node_handle, mclo::directed_acyclic_graph<int>::node_handle> );
static_assert( !std::same_as<mclo::directed_graph<int>::node_handle, mclo::directed_multigraph<int>::node_handle> );

static_assert( std::ranges::random_access_range<decltype( std::declval<const mclo::directed_graph<>&>().nodes() )> );
static_assert( std::ranges::sized_range<decltype( std::declval<const mclo::directed_graph<>&>().nodes() )> );
static_assert( std::ranges::view<decltype( std::declval<const mclo::directed_graph<>&>().nodes() )> );
static_assert( std::ranges::borrowed_range<decltype( std::declval<const mclo::directed_graph<>&>().nodes() )> );

static_assert( std::ranges::random_access_range<decltype( std::declval<const mclo::directed_graph<>&>().edges() )> );
static_assert( std::ranges::view<decltype( std::declval<const mclo::directed_graph<>&>().edges() )> );
static_assert( std::ranges::borrowed_range<decltype( std::declval<const mclo::directed_graph<>&>().edges() )> );

static_assert( std::ranges::forward_range<decltype( std::declval<const mclo::directed_graph<>&>()
														.out_edges( mclo::directed_graph<>::node_handle{} ) )> );
static_assert( std::ranges::sized_range<decltype( std::declval<const mclo::directed_graph<>&>()
													  .out_edges( mclo::directed_graph<>::node_handle{} ) )> );
static_assert( std::ranges::view<decltype( std::declval<const mclo::directed_graph<>&>()
											   .out_edges( mclo::directed_graph<>::node_handle{} ) )> );
static_assert( std::ranges::borrowed_range<decltype( std::declval<const mclo::directed_graph<>&>()
														 .out_edges( mclo::directed_graph<>::node_handle{} ) )> );

static_assert( std::ranges::forward_range<decltype( std::declval<const mclo::directed_graph<>&>().roots() )> );
static_assert( std::ranges::view<decltype( std::declval<const mclo::directed_graph<>&>().roots() )> );
static_assert( std::ranges::borrowed_range<decltype( std::declval<const mclo::directed_graph<>&>().roots() )> );

static_assert(
	std::ranges::forward_range<decltype( std::declval<const mclo::directed_acyclic_graph<>&>().topological_order() )>
);
static_assert(
	std::ranges::sized_range<decltype( std::declval<const mclo::directed_acyclic_graph<>&>().topological_order() )>
);
static_assert(
	std::ranges::view<decltype( std::declval<const mclo::directed_acyclic_graph<>&>().topological_order() )>
);
static_assert(
	std::ranges::borrowed_range<decltype( std::declval<const mclo::directed_acyclic_graph<>&>().topological_order() )>
);

namespace
{
	template <typename G>
	concept has_node_subscript = requires( G& g, typename G::node_handle n ) { g[ n ]; };

	template <typename G>
	concept has_edge_subscript = requires( G& g, typename G::edge_handle e ) { g[ e ]; };

	template <typename G>
	concept has_node_data_fn = requires( G& g ) { g.node_data(); };

	template <typename G>
	concept has_edge_data_fn = requires( G& g ) { g.edge_data(); };

	template <typename G>
	concept has_out_edges_fn = requires( const G& g, typename G::node_handle n ) { g.out_edges( n ); };

	template <typename G>
	concept has_in_edges_fn = requires( const G& g, typename G::node_handle n ) { g.in_edges( n ); };

	template <typename G>
	concept has_source_fn = requires( const G& g, typename G::edge_handle e ) { g.source( e ); };

	template <typename G>
	concept has_neighbors_fn = requires( const G& g, typename G::node_handle n ) { g.neighbors( n ); };

	template <typename G>
	concept has_topological_order_fn = requires( const G& g ) { g.topological_order(); };

	template <typename G>
	concept can_call_topological_sort =
		requires( const G& g, typename G::node_handle* out ) { mclo::topological_sort( g, out ); };
}

// Lazy graph algorithm views satisfy std::ranges::view and std::ranges::input_range, and intentionally do NOT opt into
// borrowed_range so std::ranges::dangling prevents dangling iterators into temporary view scratch state.
static_assert( std::ranges::view<mclo::ancestors_view<mclo::directed_graph<>>> );
static_assert( !std::ranges::borrowed_range<mclo::ancestors_view<mclo::directed_graph<>>> );
static_assert( std::ranges::input_range<mclo::descendants_view<mclo::directed_graph<>>> );
static_assert( !std::ranges::borrowed_range<mclo::descendants_view<mclo::directed_graph<>>> );
static_assert( std::ranges::view<mclo::topological_levels_view<mclo::directed_acyclic_graph<>>> );
static_assert( !std::ranges::borrowed_range<mclo::topological_levels_view<mclo::directed_acyclic_graph<>>> );
static_assert( std::ranges::view<mclo::connected_components_view<mclo::undirected_graph<>>> );
static_assert( !std::ranges::borrowed_range<mclo::connected_components_view<mclo::undirected_graph<>>> );
static_assert( std::ranges::view<mclo::strongly_connected_components_view<mclo::directed_graph<>>> );
static_assert( !std::ranges::borrowed_range<mclo::strongly_connected_components_view<mclo::directed_graph<>>> );

// topological_sort is only enabled on non-DAG directed graphs (DAGs use topological_order())
static_assert( can_call_topological_sort<mclo::directed_graph<>> );
static_assert( can_call_topological_sort<mclo::directed_multigraph<>> );
static_assert( !can_call_topological_sort<mclo::directed_acyclic_graph<>> );
static_assert( !can_call_topological_sort<mclo::directed_acyclic_multigraph<>> );
static_assert( !can_call_topological_sort<mclo::undirected_graph<>> );

// Void payload graphs expose no payload accessors
static_assert( !has_node_subscript<mclo::directed_graph<void, void>> );
static_assert( !has_edge_subscript<mclo::directed_graph<void, void>> );
static_assert( !has_node_data_fn<mclo::directed_graph<void, void>> );
static_assert( !has_edge_data_fn<mclo::directed_graph<void, void>> );
static_assert( has_node_subscript<mclo::directed_graph<int, void>> );
static_assert( !has_edge_subscript<mclo::directed_graph<int, void>> );
static_assert( !has_node_subscript<mclo::directed_graph<void, int>> );
static_assert( has_edge_subscript<mclo::directed_graph<void, int>> );

// Directed-only and undirected-only APIs are strictly constrained
static_assert( !has_out_edges_fn<mclo::undirected_graph<>> );
static_assert( !has_in_edges_fn<mclo::undirected_graph<>> );
static_assert( !has_source_fn<mclo::undirected_graph<>> );
static_assert( has_neighbors_fn<mclo::undirected_graph<>> );
static_assert( !has_neighbors_fn<mclo::directed_graph<>> );
static_assert( has_out_edges_fn<mclo::directed_graph<>> );
static_assert( !has_topological_order_fn<mclo::directed_graph<>> );
static_assert( has_topological_order_fn<mclo::directed_acyclic_graph<>> );

// Zero-overhead void payload check: void/void graph should be smaller than non-void graph
static_assert( sizeof( mclo::directed_graph<void, void> ) < sizeof( mclo::directed_graph<int, int> ) );
static_assert( sizeof( mclo::directed_graph<void, void> ) < sizeof( mclo::directed_acyclic_graph<void, void> ) );

namespace
{
	using all_graph_kinds_void = mclo::meta::type_list<
		mclo::undirected_graph<>,
		mclo::undirected_multigraph<>,
		mclo::directed_graph<>,
		mclo::directed_multigraph<>,
		mclo::directed_acyclic_graph<>,
		mclo::directed_acyclic_multigraph<>>;

	using all_graph_kinds_payload = mclo::meta::type_list<
		mclo::undirected_graph<std::string, int>,
		mclo::undirected_multigraph<std::string, int>,
		mclo::directed_graph<std::string, int>,
		mclo::directed_multigraph<std::string, int>,
		mclo::directed_acyclic_graph<std::string, int>,
		mclo::directed_acyclic_multigraph<std::string, int>>;

	struct non_default_payload
	{
		explicit non_default_payload( const int v ) noexcept
			: value( v )
		{
		}

		int value;
	};

	struct throwing_payload
	{
		explicit throwing_payload( const bool should_throw )
		{
			if ( should_throw )
			{
				throw std::runtime_error( "construction failed" );
			}
		}
	};

	struct tiny_multigraph_traits
		: mclo::default_graph_traits<void, void, mclo::graph_kind::directed, mclo::graph_edge_policy::multigraph>
	{
		static constexpr std::size_t handle_total_bits = 8;
		static constexpr std::size_t generation_bits = 2;
	};
	static_assert( mclo::graph_traits<tiny_multigraph_traits> );

	struct wide_undirected_traits
		: mclo::default_graph_traits<int, int, mclo::graph_kind::undirected, mclo::graph_edge_policy::simple>
	{
		static constexpr std::size_t handle_total_bits = 64;
		static constexpr std::size_t generation_bits = 16;
	};
	static_assert( mclo::graph_traits<wide_undirected_traits> );

	template <typename Graph>
	void verify_dag_invariants( const Graph& dag )
	{
		std::vector<typename Graph::node_handle> order;
		for ( const auto n : dag.topological_order() )
		{
			order.push_back( n );
		}
		REQUIRE( order.size() == dag.node_count() );

		std::unordered_set<typename Graph::node_handle> seen;
		for ( std::size_t i = 0; i < order.size(); ++i )
		{
			CHECK( dag.is_valid( order[ i ] ) );
			CHECK( seen.insert( order[ i ] ).second );
			if ( i > 0 )
			{
				CHECK( dag.topological_rank( order[ i - 1 ] ) < dag.topological_rank( order[ i ] ) );
			}
		}

		for ( const auto e : dag.edges() )
		{
			const auto src = dag.source( e );
			const auto dst = dag.target( e );
			CHECK( dag.topological_rank( src ) < dag.topological_rank( dst ) );
		}
	}
}

TEMPLATE_LIST_TEST_CASE(
	"default constructed graph, inspect state, is empty and rejects null handles", "[graph]", all_graph_kinds_void
)
{
	// Given
	TestType g;

	// Then
	CHECK( g.empty() );
	CHECK_FALSE( g.has_edges() );
	CHECK( g.node_count() == 0 );
	CHECK( g.edge_count() == 0 );
	CHECK_THAT( g.nodes(), IsEmpty() );
	CHECK_THAT( g.edges(), IsEmpty() );
	CHECK_FALSE( g.is_valid( typename TestType::node_handle{} ) );
	CHECK_FALSE( g.is_valid( typename TestType::edge_handle{} ) );
}

TEMPLATE_LIST_TEST_CASE( "populated graph", "[graph]", all_graph_kinds_payload )
{
	// Given
	TestType g;
	const auto a = g.emplace_node( "A" );
	const auto b = g.emplace_node( "B" );
	const auto c = g.emplace_node( "C" );
	const auto ab = g.emplace_edge( a, b, 10 );
	const auto bc = g.emplace_edge( b, c, 20 );

	SECTION( "when cleared, then becomes empty and stale handles stay invalid after reuse" )
	{
		// When
		g.clear();

		// Then
		CHECK( g.empty() );
		CHECK( g.node_count() == 0 );
		CHECK( g.edge_count() == 0 );
		CHECK_FALSE( g.is_valid( a ) );
		CHECK_FALSE( g.is_valid( b ) );
		CHECK_FALSE( g.is_valid( ab ) );
		CHECK( g.lookup( a ) == nullptr );
		CHECK( g.lookup( ab ) == nullptr );

		const auto a2 = g.emplace_node( "A2" );
		CHECK( g.is_valid( a2 ) );
		CHECK_FALSE( g.is_valid( a ) );
		CHECK( a2 != a );
		CHECK( g[ a2 ] == "A2" );
	}

	SECTION( "when clear_edges is called, then removes only edges and keeps nodes valid" )
	{
		// When
		g.clear_edges();

		// Then
		CHECK( g.node_count() == 3 );
		CHECK( g.edge_count() == 0 );
		CHECK( g.is_valid( a ) );
		CHECK( g.is_valid( b ) );
		CHECK( g.is_valid( c ) );
		CHECK_FALSE( g.is_valid( ab ) );
		CHECK_FALSE( g.is_valid( bc ) );
		CHECK( g.degree( a ) == 0 );
		CHECK( g.degree( b ) == 0 );
	}

	SECTION( "when reset is called, then clears slots and rebuilds cleanly" )
	{
		// When
		g.reset();

		// Then
		CHECK( g.empty() );
		CHECK( g.node_slot_count() == 0 );
		CHECK( g.edge_slot_count() == 0 );

		const auto fresh = g.emplace_node( "Fresh" );
		CHECK( g.node_count() == 1 );
		CHECK( g[ fresh ] == "Fresh" );
	}
}

TEST_CASE( "undirected_graph with three nodes in a chain", "[graph][undirected]" )
{
	// Given
	mclo::undirected_graph<std::string, int> g;
	const auto [ a_ref, a ] = g.emplace_node_and_get( "A" );
	CHECK( a_ref == "A" );
	const auto b = g.emplace_node( "B" );
	const auto c = g.emplace_node( "C" );
	const auto [ ab_ref, ab ] = g.emplace_edge_and_get( a, b, 10 );
	CHECK( ab_ref == 10 );
	const auto bc = g.emplace_edge( b, c, 20 );

	SECTION( "when querying adjacency and endpoints, then results are symmetric" )
	{
		// Then
		CHECK( g.node_count() == 3 );
		CHECK( g.edge_count() == 2 );
		CHECK( g[ a ] == "A" );
		CHECK( g[ ab ] == 10 );
		CHECK( g.has_edge( a, b ) );
		CHECK( g.has_edge( b, a ) );
		CHECK( g.find_edge( b, a ) == ab );
		CHECK_FALSE( g.has_edge( a, c ) );
		CHECK( g.find_edge( a, c ).is_null() );
		CHECK( g.opposite( ab, a ) == b );
		CHECK( g.opposite( ab, b ) == a );
		CHECK( g.degree( a ) == 1 );
		CHECK( g.degree( b ) == 2 );
		CHECK( g.degree( c ) == 1 );
		CHECK_THAT( g.neighbors( b ), UnorderedRangeEquals( std::array{ a, c } ) );
		CHECK_THAT( g.edges( b ), UnorderedRangeEquals( std::array{ ab, bc } ) );
	}

	SECTION( "when adding duplicate edge or self-loop, then returns appropriate graph_error" )
	{
		// When
		const auto duplicate = g.try_emplace_edge( b, a, 99 );
		const auto self_loop = g.try_emplace_edge( a, a, 5 );

		// Then
		REQUIRE_FALSE( duplicate.has_value() );
		CHECK( duplicate.error() == mclo::graph_error::duplicate_edge );
		REQUIRE_FALSE( self_loop.has_value() );
		CHECK( self_loop.error() == mclo::graph_error::self_loop );
	}

	SECTION( "when removing middle node, then removes incident edges and keeps remaining nodes valid" )
	{
		// When
		const bool removed_first = g.remove_node( b );
		const bool removed_second = g.remove_node( b );

		// Then
		CHECK( removed_first );
		CHECK_FALSE( removed_second );
		CHECK_FALSE( g.is_valid( b ) );
		CHECK_FALSE( g.is_valid( ab ) );
		CHECK_FALSE( g.is_valid( bc ) );
		CHECK( g.node_count() == 2 );
		CHECK( g.edge_count() == 0 );
		CHECK( g.is_valid( a ) );
		CHECK( g.is_valid( c ) );
		CHECK( g[ a ] == "A" );
		CHECK( g[ c ] == "C" );
		CHECK( g.degree( a ) == 0 );
		CHECK( g.degree( c ) == 0 );
	}
}

TEST_CASE( "undirected_multigraph with parallel edges and self-loop", "[graph][undirected]" )
{
	// Given
	mclo::undirected_multigraph<int, int> g;
	const auto a = g.add_node( 1 );
	const auto b = g.add_node( 2 );
	const auto c = g.add_node( 3 );
	const auto e1 = g.add_edge( a, b, 10 );
	const auto e2 = g.add_edge( b, a, 20 );
	const auto loop = g.add_edge( a, a, 30 );
	const auto ac = g.add_edge( a, c, 40 );

	SECTION( "when querying degrees and incidence, then counts parallel edges and self-loop" )
	{
		// Then
		CHECK( g.edge_count() == 4 );
		CHECK( g.degree( a ) == 4 );
		CHECK( g.degree( b ) == 2 );
		CHECK( g.opposite( loop, a ) == a );
		CHECK_THAT( g.edges( a ), UnorderedRangeEquals( std::array{ e1, e2, loop, ac } ) );
	}

	SECTION( "when remove_edges is called between a and b, then removes both parallel edges only" )
	{
		// When
		const auto removed = g.remove_edges( a, b );

		// Then
		CHECK( removed == 2 );
		CHECK( g.edge_count() == 2 );
		CHECK_FALSE( g.has_edge( a, b ) );
		CHECK( g.is_valid( loop ) );
		CHECK( g.is_valid( ac ) );
	}

	SECTION( "when removing node with self-loop, then removes all incident edges and keeps remaining nodes valid" )
	{
		// When
		const bool removed = g.remove_node( a );

		// Then
		CHECK( removed );
		CHECK( g.node_count() == 2 );
		CHECK( g.edge_count() == 0 );
		CHECK( g.is_valid( b ) );
		CHECK( g.is_valid( c ) );
	}
}

TEST_CASE( "simple directed_graph with opposing edges, duplicate and self-loop rejected", "[graph][directed]" )
{
	// Given
	mclo::directed_graph<void, int> g;
	const auto a = g.add_node();
	const auto b = g.add_node();

	// When
	const auto ab = g.add_edge( a, b, 1 );
	const auto ba = g.add_edge( b, a, 2 );
	const auto duplicate = g.try_add_edge( a, b, 3 );
	const auto self_loop = g.try_add_edge( a, a, 4 );

	// Then
	CHECK( g.source( ab ) == a );
	CHECK( g.target( ab ) == b );
	CHECK( g.source( ba ) == b );
	CHECK( g.target( ba ) == a );
	CHECK( g.find_edge( a, b ) == ab );
	CHECK( g.find_edge( b, a ) == ba );
	CHECK( g.out_degree( a ) == 1 );
	CHECK( g.in_degree( a ) == 1 );
	CHECK( g.degree( a ) == 2 );
	REQUIRE_FALSE( duplicate.has_value() );
	CHECK( duplicate.error() == mclo::graph_error::duplicate_edge );
	REQUIRE_FALSE( self_loop.has_value() );
	CHECK( self_loop.error() == mclo::graph_error::self_loop );
}

TEST_CASE(
	"directed_multigraph with parallel edges and self-loop, remove_edges, removes only matching direction",
	"[graph][directed]"
)
{
	// Given
	mclo::directed_multigraph<int, int> g;
	const auto a = g.add_node( 1 );
	const auto b = g.add_node( 2 );
	const auto e1 = g.add_edge( a, b, 10 );
	const auto e2 = g.add_edge( a, b, 20 );
	const auto self = g.add_edge( a, a, 30 );

	CHECK( g.out_degree( a ) == 3 );
	CHECK( g.in_degree( a ) == 1 );
	CHECK( g.in_degree( b ) == 2 );
	CHECK_THAT( g.out_edges( a ), UnorderedRangeEquals( std::array{ e1, e2, self } ) );
	CHECK_THAT( g.in_edges( a ), RangeEquals( std::array{ self } ) );

	// When
	const auto removed = g.remove_edges( a, b );

	// Then
	CHECK( removed == 2 );
	CHECK( g.edge_count() == 1 );
	CHECK( g.is_valid( self ) );
}

TEST_CASE( "directed_acyclic_graph with diamond pipeline", "[graph][dag]" )
{
	// Given — edges inserted out of creation order to exercise Pearce-Kelly rank reordering
	mclo::directed_acyclic_graph<std::string, void> dag;
	const auto build = dag.emplace_node( "build" );
	const auto test = dag.emplace_node( "test" );
	const auto package = dag.emplace_node( "package" );
	const auto deploy = dag.emplace_node( "deploy" );

	REQUIRE( dag.try_add_edge( package, deploy ).has_value() );
	REQUIRE( dag.try_add_edge( test, deploy ).has_value() );
	REQUIRE( dag.try_add_edge( build, test ).has_value() );
	REQUIRE( dag.try_add_edge( build, package ).has_value() );

	SECTION( "when inspecting topological invariants, roots, and leaves, then order is valid" )
	{
		// Then
		verify_dag_invariants( dag );
		CHECK_THAT( dag.roots(), RangeEquals( std::array{ build } ) );
		CHECK_THAT( dag.leaves(), RangeEquals( std::array{ deploy } ) );

		// Borrowed topology ranges return real iterators (not std::ranges::dangling) from std::ranges algorithms
		const auto found = std::ranges::find( dag.topological_order(), test );
		REQUIRE( found != dag.topological_order().end() );
		CHECK( *found == test );
		const auto found_nbr = std::ranges::find( dag.out_neighbors( build ), package );
		REQUIRE( found_nbr != dag.out_neighbors( build ).end() );
		CHECK( *found_nbr == package );
	}

	SECTION( "when adding self-loop, cycle, or invalid node edge, then rejects without mutating" )
	{
		// When
		const auto self = dag.try_add_edge( build, build );
		const auto cycle = dag.try_add_edge( deploy, build );
		const auto invalid = dag.try_add_edge( decltype( dag )::node_handle{}, build );

		// Then
		CHECK( dag.would_create_cycle( build, build ) );
		CHECK( dag.would_create_cycle( deploy, build ) );
		REQUIRE_FALSE( self.has_value() );
		CHECK( self.error() == mclo::graph_error::self_loop );
		REQUIRE_FALSE( cycle.has_value() );
		CHECK( cycle.error() == mclo::graph_error::cycle_detected );
		REQUIRE_FALSE( invalid.has_value() );
		CHECK( invalid.error() == mclo::graph_error::invalid_node );
		CHECK( dag.edge_count() == 4 );
	}

	SECTION( "when removing edges that formed path, then reverse edge succeeds and preserves order" )
	{
		// When
		REQUIRE( dag.remove_edges( build, test ) == 1 );
		REQUIRE( dag.remove_edges( build, package ) == 1 );
		const auto reversed = dag.try_add_edge( deploy, build );

		// Then
		CHECK( reversed.has_value() );
		verify_dag_invariants( dag );
	}
}

TEST_CASE(
	"directed_acyclic_graph under randomized mutations, every step, preserves topological invariant", "[graph][dag]"
)
{
	// Given
	mclo::directed_acyclic_graph<int, int> dag;
	mclo::random_generator<mclo::xoshiro256plusplus> rng( 123456 );

	std::vector<decltype( dag )::node_handle> live_nodes;
	for ( int i = 0; i < 40; ++i )
	{
		live_nodes.push_back( dag.add_node( i ) );
	}

	// When & Then
	for ( int step = 0; step < 300; ++step )
	{
		const int op = rng.uniform( 0, 9 );
		if ( op < 6 && live_nodes.size() >= 2 )
		{
			const auto u = live_nodes[ rng.uniform<std::size_t>( 0, live_nodes.size() - 1 ) ];
			const auto v = live_nodes[ rng.uniform<std::size_t>( 0, live_nodes.size() - 1 ) ];
			const bool would_cycle = dag.would_create_cycle( u, v );
			const bool already_edge = dag.has_edge( u, v );
			const auto res = dag.try_add_edge( u, v, step );
			if ( u == v )
			{
				REQUIRE_FALSE( res.has_value() );
				CHECK( res.error() == mclo::graph_error::self_loop );
			}
			else if ( already_edge )
			{
				REQUIRE_FALSE( res.has_value() );
				CHECK( res.error() == mclo::graph_error::duplicate_edge );
			}
			else if ( would_cycle )
			{
				REQUIRE_FALSE( res.has_value() );
				CHECK( res.error() == mclo::graph_error::cycle_detected );
			}
			else
			{
				CHECK( res.has_value() );
			}
		}
		else if ( op == 6 && dag.edge_count() > 0 )
		{
			const auto e = dag.edge_at_index( rng.uniform<std::uint32_t>( 0, dag.edge_count() - 1 ) );
			CHECK( dag.remove_edge( e ) );
		}
		else if ( op == 7 && live_nodes.size() > 10 )
		{
			const std::size_t idx = rng.uniform<std::size_t>( 0, live_nodes.size() - 1 );
			CHECK( dag.remove_node( live_nodes[ idx ] ) );
			live_nodes.erase( live_nodes.begin() + static_cast<std::ptrdiff_t>( idx ) );
		}
		else if ( op == 8 )
		{
			live_nodes.push_back( dag.add_node( step ) );
		}
		else
		{
			dag.compact();
		}

		verify_dag_invariants( dag );
	}
}

TEST_CASE(
	"directed_graph with scattered edges, compact, preserves handles and groups out_edges sequentially",
	"[graph][compact]"
)
{
	// Given
	mclo::directed_graph<int, int> g;
	std::vector<decltype( g )::node_handle> nodes;
	for ( int i = 0; i < 6; ++i )
	{
		nodes.push_back( g.add_node( i ) );
	}

	std::vector<decltype( g )::edge_handle> edges;
	edges.push_back( g.add_edge( nodes[ 4 ], nodes[ 5 ], 45 ) );
	edges.push_back( g.add_edge( nodes[ 0 ], nodes[ 1 ], 1 ) );
	edges.push_back( g.add_edge( nodes[ 2 ], nodes[ 3 ], 23 ) );
	edges.push_back( g.add_edge( nodes[ 0 ], nodes[ 2 ], 2 ) );
	edges.push_back( g.add_edge( nodes[ 4 ], nodes[ 0 ], 40 ) );
	edges.push_back( g.add_edge( nodes[ 0 ], nodes[ 3 ], 3 ) );

	// When
	g.compact();

	// Then
	CHECK( g[ edges[ 0 ] ] == 45 );
	CHECK( g[ edges[ 1 ] ] == 1 );
	CHECK( g[ edges[ 2 ] ] == 23 );
	CHECK( g[ edges[ 3 ] ] == 2 );
	CHECK( g[ edges[ 4 ] ] == 40 );
	CHECK( g[ edges[ 5 ] ] == 3 );
	CHECK( g.source( edges[ 0 ] ) == nodes[ 4 ] );
	CHECK( g.target( edges[ 0 ] ) == nodes[ 5 ] );

	for ( const auto n : nodes )
	{
		std::vector<std::uint32_t> dense_ids;
		for ( const auto e : g.out_edges( n ) )
		{
			dense_ids.push_back( g.dense_index( e ) );
		}
		for ( std::size_t i = 1; i < dense_ids.size(); ++i )
		{
			CHECK( dense_ids[ i ] == dense_ids[ i - 1 ] + 1 );
		}
	}
}

TEST_CASE(
	"directed_graph with move-only and non-default payloads, emplace and remove, preserves values", "[graph][lifetime]"
)
{
	// Given
	mclo::directed_graph<std::unique_ptr<int>, non_default_payload> g;

	// When
	const auto a = g.emplace_node( std::make_unique<int>( 42 ) );
	const auto b = g.emplace_node( std::make_unique<int>( 99 ) );
	const auto e = g.emplace_edge( a, b, 7 );

	// Then
	CHECK( *g[ a ] == 42 );
	CHECK( *g[ b ] == 99 );
	CHECK( g[ e ].value == 7 );

	CHECK( g.remove_node( a ) );
	CHECK( *g[ b ] == 99 );
}

TEST_CASE(
	"undirected_graph with tracked objects, node removal and destruction, destroys every object once",
	"[graph][lifetime]"
)
{
	// Given
	test::lifetime_counters node_counters;
	test::lifetime_counters edge_counters;

	// When
	{
		mclo::undirected_graph<test::tracked_object<>, test::tracked_object<>> g;
		const auto a = g.emplace_node( node_counters );
		const auto b = g.emplace_node( node_counters );
		const auto c = g.emplace_node( node_counters );
		( void )g.emplace_edge( a, b, edge_counters );
		( void )g.emplace_edge( b, c, edge_counters );

		CHECK( node_counters.m_live == 3 );
		CHECK( edge_counters.m_live == 2 );

		CHECK( g.remove_node( b ) );
		CHECK( node_counters.m_live == 2 );
		CHECK( edge_counters.m_live == 0 );
	}

	// Then
	CHECK( node_counters.m_live == 0 );
	CHECK( edge_counters.m_live == 0 );
}

TEST_CASE( "directed_graph with throwing payload, construction throws, rolls back cleanly", "[graph][lifetime]" )
{
	// Given
	mclo::directed_graph<throwing_payload, throwing_payload> g;
	const auto a = g.emplace_node( false );
	const auto b = g.emplace_node( false );

	// When & Then
	CHECK_THROWS_AS( ( void )g.emplace_node( true ), std::runtime_error );
	CHECK( g.node_count() == 2 );

	CHECK_THROWS_AS( ( void )g.try_emplace_edge( a, b, true ), std::runtime_error );
	CHECK( g.edge_count() == 0 );
	CHECK( g.out_degree( a ) == 0 );
	CHECK( g.in_degree( b ) == 0 );
}

TEST_CASE(
	"basic_graph with tiny 8-bit handle traits, exceeding capacity, returns capacity_exceeded", "[graph][traits]"
)
{
	// Given — TotalBits = 8, GenerationBits = 2 => 6 index bits => max 63 entries
	mclo::basic_graph<tiny_multigraph_traits> g;
	CHECK( g.max_nodes() == 63 );
	const auto a = g.add_node();
	const auto b = g.add_node();
	for ( std::uint32_t i = 0; i < 63; ++i )
	{
		REQUIRE( g.try_add_edge( a, b ).has_value() );
	}

	// When
	const auto overflow = g.try_add_edge( a, b );

	// Then
	REQUIRE_FALSE( overflow.has_value() );
	CHECK( overflow.error() == mclo::graph_error::capacity_exceeded );
}

TEST_CASE( "basic_graph with 64-bit handle traits, add edge, uses 8-byte handles", "[graph][traits]" )
{
	// Given
	mclo::basic_graph<wide_undirected_traits> g;
	STATIC_CHECK( sizeof( decltype( g )::node_handle ) == 8 );

	// When
	const auto a = g.add_node( 1 );
	const auto b = g.add_node( 2 );
	const auto e = g.add_edge( a, b, 3 );

	// Then
	CHECK( g[ e ] == 3 );
}

TEST_CASE(
	"pmr directed_acyclic_graph with monotonic buffer, add nodes and edge, stores values in buffer", "[graph][pmr]"
)
{
	// Given
	std::array<std::byte, 8192> buffer{};
	std::pmr::monotonic_buffer_resource pool( buffer.data(), buffer.size() );
	mclo::pmr::directed_acyclic_graph<int, int> dag( &pool );

	// When
	const auto a = dag.add_node( 1 );
	const auto b = dag.add_node( 2 );
	const auto e = dag.add_edge( a, b, 10 );

	// Then
	CHECK( dag[ a ] == 1 );
	CHECK( dag[ b ] == 2 );
	CHECK( dag[ e ] == 10 );
}

TEST_CASE( "directed_graph with diamond and disconnected node", "[graph][algorithms]" )
{
	// Given
	mclo::directed_graph<int, void> g;
	const auto n0 = g.add_node( 0 );
	const auto n1 = g.add_node( 1 );
	const auto n2 = g.add_node( 2 );
	const auto n3 = g.add_node( 3 );
	const auto n4 = g.add_node( 4 );
	( void )g.add_edge( n0, n1 );
	( void )g.add_edge( n0, n2 );
	( void )g.add_edge( n1, n3 );
	( void )g.add_edge( n2, n3 );

	SECTION( "when running breadth_first_search, then visits in level order and honors traversal_control" )
	{
		// When
		std::vector<int> seen;
		mclo::breadth_first_search( g, n0, [ & ]( const auto node ) { seen.push_back( g[ node ] ); } );

		std::vector<int> skipped;
		mclo::breadth_first_search( g, n0, [ & ]( const auto node ) {
			skipped.push_back( g[ node ] );
			return node == n0 ? mclo::traversal_control::skip_children : mclo::traversal_control::continue_;
		} );

		// Then
		REQUIRE( seen.size() == 4 );
		CHECK( seen.front() == 0 );
		CHECK( seen.back() == 3 );
		CHECK_THAT( skipped, RangeEquals( std::array{ 0 } ) );
	}

	SECTION( "when running reverse BFS and pipeable ancestor/descendant views, then excludes disconnected node" )
	{
		// When
		using node_handle = decltype( g )::node_handle;
		std::vector<int> rev_seen;
		mclo::reverse_breadth_first_search( g, n3, [ & ]( const auto node ) { rev_seen.push_back( g[ node ] ); } );

		mclo::small_vector<node_handle, 8> live;
		for ( const auto node : mclo::ancestors( g, { n3 } ) )
		{
			live.push_back( node );
		}

		// Pipe graph -> mclo::ancestors -> std::views::transform
		mclo::small_vector<int, 8> piped_values;
		for ( const int value :
			  g | mclo::ancestors( { n3 } ) | std::views::transform( [ & ]( const auto node ) { return g[ node ]; } ) )
		{
			piped_values.push_back( value );
		}

		mclo::small_vector<node_handle, 8> desc;
		const std::array sources{ n1 };
		std::ranges::copy( g | mclo::descendants( sources ), std::back_inserter( desc ) );

		// Then
		CHECK_THAT( rev_seen, UnorderedRangeEquals( std::array{ 0, 1, 2, 3 } ) );
		CHECK_THAT( live, UnorderedRangeEquals( std::array{ n0, n1, n2, n3 } ) );
		CHECK_THAT( piped_values, UnorderedRangeEquals( std::array{ 0, 1, 2, 3 } ) );
		CHECK_THAT( desc, UnorderedRangeEquals( std::array{ n1, n3 } ) );
	}

	SECTION( "when running pre/post depth_first_search, then finishes descendants before parent" )
	{
		// When
		std::vector<int> pre;
		std::vector<int> post;
		mclo::depth_first_search(
			g,
			n0,
			[ & ]( const auto node ) { pre.push_back( g[ node ] ); },
			[ & ]( const auto node ) { post.push_back( g[ node ] ); }
		);

		// Then
		CHECK( pre.size() == 4 );
		CHECK( post.size() == 4 );
		CHECK( pre.front() == 0 );
		CHECK( post.front() == 3 );
		CHECK( post.back() == 0 );
	}

	SECTION( "when querying reachability and unweighted shortest_path, then matches graph paths" )
	{
		// When
		using node_handle = decltype( g )::node_handle;
		mclo::small_vector<node_handle, 8> path;
		( void )mclo::shortest_path( g, n0, n3, std::back_inserter( path ) );

		mclo::small_vector<node_handle, 8> missing;
		( void )mclo::shortest_path( g, n0, n4, std::back_inserter( missing ) );

		// Then
		CHECK( mclo::is_reachable( g, n0, n3 ) );
		CHECK_FALSE( mclo::is_reachable( g, n3, n0 ) );
		CHECK_FALSE( mclo::is_reachable( g, n0, n4 ) );
		REQUIRE( path.size() == 3 );
		CHECK( path.front() == n0 );
		CHECK( path.back() == n3 );
		CHECK( missing.empty() );
	}
}

TEST_CASE(
	"weighted directed_graph, shortest_path_dijkstra, selects lower-weight indirect path", "[graph][algorithms]"
)
{
	// Given
	mclo::directed_graph<int, float> g;
	using node_handle = decltype( g )::node_handle;
	const auto n0 = g.add_node( 0 );
	const auto n1 = g.add_node( 1 );
	const auto n2 = g.add_node( 2 );
	const auto n3 = g.add_node( 3 );
	const auto n4 = g.add_node( 4 );
	( void )g.add_edge( n0, n1, 1.0f );
	( void )g.add_edge( n0, n2, 5.0f );
	( void )g.add_edge( n1, n2, 1.5f );
	( void )g.add_edge( n2, n3, 2.0f );

	mclo::small_vector<float, 16> distances( g.node_count() );
	mclo::small_vector<std::uint32_t, 16> predecessors( g.node_count() );

	// When
	const auto sp = mclo::shortest_path_dijkstra( g, n0, distances, predecessors );
	mclo::small_vector<node_handle, 8> path;
	( void )sp.write_path_to( n3, std::back_inserter( path ) );
	mclo::small_vector<node_handle, 8> missing;
	( void )sp.write_path_to( n4, std::back_inserter( missing ) );

	// Then
	CHECK( sp.is_reachable( n3 ) );
	CHECK_FALSE( sp.is_reachable( n4 ) );
	REQUIRE( sp.distance( n3 ).has_value() );
	CHECK( *sp.distance( n3 ) == Catch::Approx( 4.5f ) );
	CHECK_FALSE( sp.distance( n4 ).has_value() );
	CHECK_THAT( path, RangeEquals( std::array{ n0, n1, n2, n3 } ) );
	CHECK( missing.empty() );
}

TEST_CASE( "render-graph DAG with redundant barrier edge", "[graph][algorithms][dag]" )
{
	// Given
	//   shadow(4)  -> lighting(5) -> tonemap(2)
	//   gbuffer(3) -> lighting(5)
	//   shadow(4)  -> tonemap(2)   (transitively redundant)
	mclo::directed_acyclic_graph<int, void> dag;
	using node_handle = decltype( dag )::node_handle;
	const auto shadow = dag.add_node( 4 );
	const auto gbuffer = dag.add_node( 3 );
	const auto lighting = dag.add_node( 5 );
	const auto tonemap = dag.add_node( 2 );
	( void )dag.add_edge( shadow, lighting );
	( void )dag.add_edge( gbuffer, lighting );
	( void )dag.add_edge( lighting, tonemap );
	( void )dag.add_edge( shadow, tonemap );

	SECTION( "when iterating topological_levels via pipe syntax, then yields parallel wavefronts lazily" )
	{
		// When
		std::vector<std::vector<node_handle>> levels;
		for ( const auto level : dag | mclo::topological_levels )
		{
			levels.emplace_back( level.begin(), level.end() );
		}

		// Then
		REQUIRE( levels.size() == 3 );
		CHECK_THAT( levels[ 0 ], UnorderedRangeEquals( std::array{ shadow, gbuffer } ) );
		CHECK_THAT( levels[ 1 ], RangeEquals( std::array{ lighting } ) );
		CHECK_THAT( levels[ 2 ], RangeEquals( std::array{ tonemap } ) );
	}

	SECTION( "when computing critical_path, then writes maximum-weight chain and earliest finish times" )
	{
		// When
		mclo::small_vector<node_handle, 8> path;
		std::array<int, 4> earliest_finish{};
		const auto cp = mclo::critical_path( dag, std::back_inserter( path ), earliest_finish );

		// Then
		CHECK( cp.total_weight == 11 );
		CHECK_THAT( path, RangeEquals( std::array{ shadow, lighting, tonemap } ) );
		CHECK( earliest_finish[ dag.dense_index( shadow ) ] == 4 );
		CHECK( earliest_finish[ dag.dense_index( lighting ) ] == 9 );
		CHECK( earliest_finish[ dag.dense_index( tonemap ) ] == 11 );
	}

	SECTION( "when running transitive_reduction, then removes redundant edge while preserving reachability" )
	{
		// When
		const auto removed = mclo::transitive_reduction( dag );

		// Then
		CHECK( removed == 1 );
		CHECK( dag.edge_count() == 3 );
		CHECK_FALSE( dag.has_edge( shadow, tonemap ) );
		CHECK( mclo::is_reachable( dag, shadow, tonemap ) );
	}

	SECTION( "when transposing, then reverses all edges and preserves DAG invariants" )
	{
		// When
		const auto rev = mclo::transpose( dag );

		// Then
		CHECK( rev.node_count() == dag.node_count() );
		CHECK( rev.edge_count() == dag.edge_count() );
		verify_dag_invariants( rev );
	}
}

TEST_CASE(
	"directed_graph chain with back-edge added, cycle detection topological_sort and SCC view, detect cycle",
	"[graph][algorithms]"
)
{
	// Given
	mclo::directed_graph<int, void> g;
	using node_handle = decltype( g )::node_handle;
	const auto a = g.add_node( 0 );
	const auto b = g.add_node( 1 );
	const auto c = g.add_node( 2 );
	const auto d = g.add_node( 3 );
	( void )g.add_edge( a, b );
	( void )g.add_edge( b, c );
	( void )g.add_edge( c, d );

	CHECK_FALSE( mclo::has_cycle( g ) );
	std::array<node_handle, 4> sorted{};
	const auto sort_end = mclo::topological_sort( g, sorted.begin() );
	REQUIRE( sort_end.has_value() );
	CHECK( *sort_end == sorted.end() );
	CHECK_THAT( sorted, RangeEquals( std::array{ a, b, c, d } ) );

	// When — introduce cycle b -> c -> b
	( void )g.add_edge( c, b );
	mclo::small_vector<node_handle, 8> failed_out;
	const auto failed = mclo::topological_sort( g, std::back_inserter( failed_out ) );

	std::size_t scc_count = 0;
	bool found_cycle_scc = false;
	for ( const auto scc : g | mclo::strongly_connected_components )
	{
		++scc_count;
		if ( scc.size() == 2 )
		{
			CHECK_THAT( scc, UnorderedRangeEquals( std::array{ b, c } ) );
			found_cycle_scc = true;
		}
	}

	// Then
	CHECK( mclo::has_cycle( g ) );
	REQUIRE_FALSE( failed.has_value() );
	CHECK( failed.error() == mclo::graph_error::cycle_detected );
	CHECK( failed_out.empty() );
	CHECK( scc_count == 3 );
	CHECK( found_cycle_scc );
}

TEST_CASE( "undirected_multigraph with parallel edge, has_cycle, detects 2-cycle", "[graph][algorithms]" )
{
	// Given
	mclo::undirected_multigraph<void, void> mg;
	const auto x = mg.add_node();
	const auto y = mg.add_node();
	( void )mg.add_edge( x, y );
	CHECK_FALSE( mclo::has_cycle( mg ) );

	// When
	( void )mg.add_edge( x, y );

	// Then
	CHECK( mclo::has_cycle( mg ) );
}

TEST_CASE(
	"weighted undirected_graph with two components, components view and MST, finds two components and minimum weight",
	"[graph][algorithms]"
)
{
	// Given
	mclo::undirected_graph<int, int> g;
	const auto n0 = g.add_node( 0 );
	const auto n1 = g.add_node( 1 );
	const auto n2 = g.add_node( 2 );
	const auto n3 = g.add_node( 3 );
	( void )g.add_node( 4 ); // disconnected second component
	( void )g.add_edge( n0, n1, 1 );
	( void )g.add_edge( n1, n2, 2 );
	( void )g.add_edge( n0, n2, 10 );
	( void )g.add_edge( n2, n3, 3 );

	// When
	std::size_t component_count = 0;
	for ( const auto comp : g | mclo::connected_components )
	{
		( void )comp;
		++component_count;
	}
	mclo::small_vector<decltype( g )::edge_handle, 8> mst_edges;
	const auto mst = mclo::minimum_spanning_tree( g, std::back_inserter( mst_edges ) );

	// Then
	CHECK( mclo::has_cycle( g ) );
	CHECK( component_count == 2 );
	CHECK( mst_edges.size() == 3 );
	CHECK( mst.total_weight == 6 );
}

TEST_CASE( "directed_graph with special characters in labels, graph_to_dot, emits escaped digraph", "[graph][dot]" )
{
	// Given
	mclo::directed_graph<std::string, int> g;
	const auto a = g.emplace_node( "Pass \"A\"" );
	const auto b = g.emplace_node( "Pass\\B" );
	( void )g.emplace_edge( a, b, 42 );

	// When
	const std::string dot = mclo::graph_to_dot( g, "render_graph" );

	// Then
	CHECK_THAT( dot, StartsWith( "digraph render_graph {\n" ) );
	CHECK_THAT( dot, ContainsSubstring( "n0 [label=\"Pass \\\"A\\\"\"];\n" ) );
	CHECK_THAT( dot, ContainsSubstring( "n1 [label=\"Pass\\\\B\"];\n" ) );
	CHECK_THAT( dot, ContainsSubstring( "n0 -> n1 [label=\"42\"];\n" ) );
	CHECK_THAT( dot, EndsWith( "}\n" ) );
}

TEST_CASE( "undirected_graph with void payloads, graph_to_dot, emits unlabeled graph", "[graph][dot]" )
{
	// Given
	mclo::undirected_graph<> g;
	const auto a = g.add_node();
	const auto b = g.add_node();
	( void )g.add_edge( a, b );

	// When
	const std::string dot = mclo::graph_to_dot( g, "mesh" );

	// Then
	CHECK_THAT( dot, StartsWith( "graph mesh {\n" ) );
	CHECK_THAT( dot, ContainsSubstring( "n0 -- n1;\n" ) );
	CHECK_THAT( dot, !ContainsSubstring( "[label=" ) );
}

TEST_CASE(
	"directed_acyclic_multigraph with parallel barriers, copy swap and spans, preserves topology and payloads",
	"[graph][dag]"
)
{
	// Given
	mclo::directed_acyclic_multigraph<int, std::string> dag;
	const auto a = dag.add_node( 1 );
	const auto b = dag.add_node( 2 );
	const auto c = dag.add_node( 3 );
	const auto e1 = dag.try_emplace_edge_and_get( a, b, "color" );
	REQUIRE( e1.has_value() );
	CHECK( e1->data == "color" );
	const auto e2 = dag.try_emplace_edge_and_get( a, b, "depth" );
	REQUIRE( e2.has_value() );
	CHECK( e2->data == "depth" );
	( void )dag.emplace_edge( b, c, "present" );

	// When
	const auto cycle = dag.try_emplace_edge_and_get( c, a, "bad" );
	auto copy = dag;
	mclo::directed_acyclic_multigraph<int, std::string> other;
	swap( copy, other );

	// Then
	REQUIRE_FALSE( cycle.has_value() );
	CHECK( cycle.error() == mclo::graph_error::cycle_detected );
	CHECK_THAT( dag.node_data(), RangeEquals( std::array{ 1, 2, 3 } ) );
	CHECK( dag.edge_data().size() == 3 );
	CHECK( copy.empty() );
	CHECK( other.node_count() == 3 );
	CHECK( other.edge_count() == 3 );
	CHECK( other[ a ] == 1 );
	CHECK( other[ b ] == 2 );
	CHECK( other[ e1->handle ] == "color" );
	CHECK( other[ e2->handle ] == "depth" );
	verify_dag_invariants( other );
}
