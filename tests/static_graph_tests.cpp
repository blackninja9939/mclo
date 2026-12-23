#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_all.hpp>

#include "test_lifetime.hpp"

#include "mclo/container/graph/algorithms.hpp"
#include "mclo/container/graph/dot.hpp"
#include "mclo/container/graph/graph.hpp"
#include "mclo/container/graph/static_graph.hpp"

#include <algorithm>
#include <array>
#include <iterator>
#include <memory>
#include <memory_resource>
#include <ranges>
#include <string>
#include <vector>

using namespace Catch::Matchers;

// Compile-time type safety and range trait assertions
static_assert( !std::same_as<
			   mclo::static_directed_acyclic_graph_builder<int>::node_id,
			   mclo::static_directed_acyclic_graph<int>::node_handle> );
static_assert(
	!std::same_as<mclo::static_directed_graph<int>::node_handle, mclo::static_directed_graph<int>::edge_handle>
);
static_assert( sizeof( mclo::static_directed_graph<>::node_handle ) == sizeof( std::uint32_t ) );

// CSR ranges satisfy contiguous / random_access + view + borrowed_range
static_assert(
	std::ranges::contiguous_range<decltype( std::declval<const mclo::static_directed_graph<>&>()
												.out_neighbors( mclo::static_directed_graph<>::node_handle{} ) )>
);
static_assert(
	std::ranges::borrowed_range<decltype( std::declval<const mclo::static_directed_graph<>&>()
											  .out_neighbors( mclo::static_directed_graph<>::node_handle{} ) )>
);
static_assert(
	std::ranges::random_access_range<decltype( std::declval<const mclo::static_directed_acyclic_graph<>&>().levels() )>
);
static_assert(
	std::ranges::borrowed_range<decltype( std::declval<const mclo::static_directed_acyclic_graph<>&>().levels() )>
);
static_assert( std::ranges::view<decltype( std::declval<const mclo::static_directed_acyclic_graph<>&>().levels() )> );
static_assert( mclo::graph_container<mclo::static_directed_graph<>> );
static_assert( mclo::dag_graph_container<mclo::static_directed_acyclic_graph<>> );
static_assert( mclo::undirected_graph_container<mclo::static_undirected_graph<>> );

// Zero-overhead void payload check
static_assert( sizeof( mclo::static_directed_graph<void, void> ) < sizeof( mclo::static_directed_graph<int, int> ) );

namespace
{
	struct forward_only_dag_traits : mclo::default_static_graph_traits<
										 int,
										 float,
										 mclo::graph_kind::directed_acyclic,
										 mclo::graph_edge_policy::simple,
										 false>
	{
	};
	static_assert( mclo::static_graph_traits<forward_only_dag_traits> );
	static_assert( !mclo::basic_static_graph<forward_only_dag_traits>::has_reverse_edges );
	static_assert( !mclo::reverse_directed_graph_container<mclo::basic_static_graph<forward_only_dag_traits>> );

	struct compact_u16_traits : mclo::default_static_graph_traits<
									void,
									void,
									mclo::graph_kind::directed,
									mclo::graph_edge_policy::simple,
									false,
									std::uint16_t>
	{
	};
	static_assert( sizeof( mclo::basic_static_graph<compact_u16_traits>::node_handle ) == sizeof( std::uint16_t ) );

	template <typename G>
	concept has_in_neighbors_fn = requires( const G& g, typename G::node_handle n ) { g.in_neighbors( n ); };

	template <typename G>
	concept can_pipe_ancestors = requires( const G& g, typename G::node_handle n ) { g | mclo::ancestors( { n } ); };
}

static_assert( !has_in_neighbors_fn<mclo::basic_static_graph<forward_only_dag_traits>> );
static_assert( !can_pipe_ancestors<mclo::basic_static_graph<forward_only_dag_traits>> );
static_assert( has_in_neighbors_fn<mclo::static_directed_acyclic_graph<int, float>> );
static_assert( can_pipe_ancestors<mclo::static_directed_acyclic_graph<int, float>> );

TEST_CASE( "empty static_graph_builder, build, produces empty static graph", "[static_graph]" )
{
	// Given
	mclo::static_directed_acyclic_graph_builder<int, int> builder;

	// When
	const auto built = std::move( builder ).build();

	// Then
	REQUIRE( built.has_value() );
	CHECK( built->empty() );
	CHECK_FALSE( built->has_edges() );
	CHECK( built->node_count() == 0 );
	CHECK( built->edge_count() == 0 );
	CHECK( built->level_count() == 0 );
	CHECK_THAT( built->levels(), IsEmpty() );
}

TEST_CASE(
	"static_directed_acyclic_graph_builder with out-of-order passes, build with remapping, reorders into wavefronts",
	"[static_graph][dag]"
)
{
	// Given — declare sink (Present) first, then middle (Lighting), then roots (Shadow, GBuffer)
	mclo::static_directed_acyclic_graph_builder<std::string, int> builder;
	builder.reserve( 4, 4 );
	const auto present = builder.emplace_node( "Present" );
	const auto lighting = builder.emplace_node( "Lighting" );
	const auto shadow = builder.emplace_node( "Shadow" );
	const auto gbuffer = builder.emplace_node( "GBuffer" );
	builder.emplace_edge( shadow, lighting, 10 );
	builder.emplace_edge( gbuffer, lighting, 20 );
	builder.emplace_edge( lighting, present, 30 );
	builder.emplace_edge( shadow, present, 40 );

	std::array<mclo::static_directed_acyclic_graph<std::string, int>::node_handle, 4> remapped{};

	// When
	auto built = std::move( builder ).build( remapped );

	// Then
	REQUIRE( built.has_value() );
	const auto& dag = *built;
	const auto h_present = remapped[ present.index ];
	const auto h_lighting = remapped[ lighting.index ];
	const auto h_shadow = remapped[ shadow.index ];
	const auto h_gbuffer = remapped[ gbuffer.index ];

	CHECK( dag.node_count() == 4 );
	CHECK( dag.edge_count() == 4 );
	CHECK( dag[ h_present ] == "Present" );
	CHECK( dag[ h_lighting ] == "Lighting" );
	CHECK( dag[ h_shadow ] == "Shadow" );
	CHECK( dag[ h_gbuffer ] == "GBuffer" );

	// Every edge satisfies source.index < target.index in physical memory
	for ( const auto e : dag.edges() )
	{
		CHECK( dag.topological_rank( dag.source( e ) ) < dag.topological_rank( dag.target( e ) ) );
	}

	// Precomputed levels match wavefronts and mclo::topological_levels fast-paths to dag.levels()
	REQUIRE( dag.level_count() == 3 );
	CHECK_THAT( dag.level( 0 ), UnorderedRangeEquals( std::array{ h_shadow, h_gbuffer } ) );
	CHECK_THAT( dag.level( 1 ), RangeEquals( std::array{ h_lighting } ) );
	CHECK_THAT( dag.level( 2 ), RangeEquals( std::array{ h_present } ) );
	CHECK( ( dag | mclo::topological_levels ).size() == 3 );

	// Edge lookup and payloads match
	const auto e_sl = dag.find_edge( h_shadow, h_lighting );
	REQUIRE( dag.is_valid( e_sl ) );
	CHECK( dag[ e_sl ] == 10 );
	CHECK( dag.source( e_sl ) == h_shadow );
	CHECK( dag.target( e_sl ) == h_lighting );
	CHECK_THAT( dag.in_neighbors( h_lighting ), UnorderedRangeEquals( std::array{ h_shadow, h_gbuffer } ) );
	CHECK_THAT( dag.roots(), UnorderedRangeEquals( std::array{ h_shadow, h_gbuffer } ) );
	CHECK_THAT( dag.leaves(), RangeEquals( std::array{ h_present } ) );
}

TEST_CASE(
	"static_directed_acyclic_graph_builder with invalid edges, build, returns specific graph_error",
	"[static_graph][dag]"
)
{
	SECTION( "when cycle exists, then build returns cycle_detected" )
	{
		// Given
		mclo::static_directed_acyclic_graph_builder<int> builder;
		const auto a = builder.add_node( 1 );
		const auto b = builder.add_node( 2 );
		const auto c = builder.add_node( 3 );
		builder.add_edge( a, b );
		builder.add_edge( b, c );
		builder.add_edge( c, a );

		// When
		const auto built = std::move( builder ).build();

		// Then
		REQUIRE_FALSE( built.has_value() );
		CHECK( built.error() == mclo::graph_error::cycle_detected );
	}

	SECTION( "when duplicate edge exists in simple DAG, then build returns duplicate_edge" )
	{
		// Given
		mclo::static_directed_acyclic_graph_builder<> builder;
		const auto a = builder.add_node();
		const auto b = builder.add_node();
		builder.add_edge( a, b );
		builder.add_edge( a, b );

		// When
		const auto built = std::move( builder ).build();

		// Then
		REQUIRE_FALSE( built.has_value() );
		CHECK( built.error() == mclo::graph_error::duplicate_edge );
	}

	SECTION( "when self-loop exists, then build returns self_loop" )
	{
		// Given
		mclo::static_directed_acyclic_graph_builder<> builder;
		const auto a = builder.add_node();
		builder.add_edge( a, a );

		// When
		const auto built = std::move( builder ).build();

		// Then
		REQUIRE_FALSE( built.has_value() );
		CHECK( built.error() == mclo::graph_error::self_loop );
	}

	SECTION( "when out-of-range node_id is used, then build returns invalid_node" )
	{
		// Given
		mclo::static_directed_acyclic_graph_builder<> builder;
		const auto a = builder.add_node();
		builder.add_edge( a, decltype( builder )::node_id{ 99 } );

		// When
		const auto built = std::move( builder ).build();

		// Then
		REQUIRE_FALSE( built.has_value() );
		CHECK( built.error() == mclo::graph_error::invalid_node );
	}
}

TEST_CASE(
	"static_undirected_graph_builder with weighted edges, build and algorithms, computes CC and MST",
	"[static_graph][undirected]"
)
{
	// Given
	mclo::static_undirected_graph_builder<int, int> builder;
	const auto n0 = builder.add_node( 0 );
	const auto n1 = builder.add_node( 1 );
	const auto n2 = builder.add_node( 2 );
	const auto n3 = builder.add_node( 3 );
	( void )builder.add_node( 4 ); // isolated component
	builder.add_edge( n0, n1, 1 );
	builder.add_edge( n1, n2, 2 );
	builder.add_edge( n0, n2, 10 );
	builder.add_edge( n2, n3, 3 );

	// When
	auto built = std::move( builder ).build();
	REQUIRE( built.has_value() );
	const auto& g = *built;

	std::size_t comp_count = 0;
	for ( const auto comp : g | mclo::connected_components )
	{
		( void )comp;
		++comp_count;
	}
	mclo::small_vector<decltype( builder )::edge_handle, 8> mst_edges;
	const auto mst = mclo::minimum_spanning_tree( g, std::back_inserter( mst_edges ) );

	// Then
	CHECK( g.node_count() == 5 );
	CHECK( g.edge_count() == 4 );
	CHECK( g.has_edge( g.node_at_index( 0 ), g.node_at_index( 1 ) ) );
	CHECK( g.has_edge( g.node_at_index( 1 ), g.node_at_index( 0 ) ) );
	CHECK( mclo::has_cycle( g ) );
	CHECK( comp_count == 2 );
	CHECK( mst_edges.size() == 3 );
	CHECK( mst.total_weight == 6 );
}

TEST_CASE(
	"forward-only static DAG without reverse edges, critical_path Dijkstra and DOT, run without reverse CSR",
	"[static_graph][algorithms]"
)
{
	// Given
	mclo::static_graph_builder<forward_only_dag_traits> builder;
	const auto a = builder.add_node( 4 );
	const auto b = builder.add_node( 3 );
	const auto c = builder.add_node( 5 );
	const auto d = builder.add_node( 2 );
	builder.add_edge( a, c, 1.0f );
	builder.add_edge( b, c, 2.5f );
	builder.add_edge( c, d, 1.5f );
	builder.add_edge( a, d, 9.0f );

	std::array<mclo::basic_static_graph<forward_only_dag_traits>::node_handle, 4> remapped{};
	auto built = std::move( builder ).build( remapped );
	REQUIRE( built.has_value() );
	const auto& dag = *built;

	// When
	mclo::small_vector<decltype( builder )::node_handle, 8> cp_path;
	const auto cp = mclo::critical_path( dag, std::back_inserter( cp_path ) );

	std::array<float, 4> distances{};
	std::array<std::uint32_t, 4> predecessors{};
	const auto sp = mclo::shortest_path_dijkstra( dag, remapped[ a.index ], distances, predecessors );

	const std::string dot = mclo::graph_to_dot( dag, "forward_dag" );

	// Then
	CHECK( cp.total_weight == 11 );
	CHECK_THAT( cp_path, RangeEquals( std::array{ remapped[ a.index ], remapped[ c.index ], remapped[ d.index ] } ) );
	REQUIRE( sp.distance( remapped[ d.index ] ).has_value() );
	CHECK( *sp.distance( remapped[ d.index ] ) == Catch::Approx( 2.5f ) );
	CHECK_THAT( dot, StartsWith( "digraph forward_dag {\n" ) );
}

TEST_CASE(
	"mutable directed_acyclic_graph with move-only payloads, freeze, produces equivalent static DAG",
	"[static_graph][freeze]"
)
{
	// Given
	mclo::directed_acyclic_graph<std::unique_ptr<int>, std::unique_ptr<std::string>> mutable_dag;
	const auto a = mutable_dag.emplace_node( std::make_unique<int>( 10 ) );
	const auto b = mutable_dag.emplace_node( std::make_unique<int>( 20 ) );
	const auto c = mutable_dag.emplace_node( std::make_unique<int>( 30 ) );
	( void )mutable_dag.emplace_edge( a, b, std::make_unique<std::string>( "ab" ) );
	( void )mutable_dag.emplace_edge( b, c, std::make_unique<std::string>( "bc" ) );

	// When
	const auto frozen = mclo::freeze( std::move( mutable_dag ) );

	// Then
	CHECK( mutable_dag.empty() );
	CHECK( frozen.node_count() == 3 );
	CHECK( frozen.edge_count() == 2 );
	CHECK( frozen.level_count() == 3 );
	CHECK( *frozen[ frozen.node_at_index( 0 ) ] == 10 );
	CHECK( *frozen[ frozen.node_at_index( 1 ) ] == 20 );
	CHECK( *frozen[ frozen.node_at_index( 2 ) ] == 30 );
	const auto e01 = frozen.find_edge( frozen.node_at_index( 0 ), frozen.node_at_index( 1 ) );
	REQUIRE( frozen.is_valid( e01 ) );
	CHECK( *frozen[ e01 ] == "ab" );
}

TEST_CASE(
	"static_directed_graph with cycle, SCC topological_sort and transpose, produce expected results",
	"[static_graph][algorithms]"
)
{
	// Given
	mclo::static_directed_graph_builder<int> builder;
	const auto a = builder.add_node( 0 );
	const auto b = builder.add_node( 1 );
	const auto c = builder.add_node( 2 );
	builder.add_edge( a, b );
	builder.add_edge( b, c );
	builder.add_edge( c, b );

	auto built = std::move( builder ).build();
	REQUIRE( built.has_value() );
	const auto& g = *built;

	// When
	std::array<decltype( builder )::node_handle, 3> sort_buf{};
	const auto sort_res = mclo::topological_sort( g, sort_buf.begin() );
	std::size_t scc_count = 0;
	for ( const auto scc : g | mclo::strongly_connected_components )
	{
		( void )scc;
		++scc_count;
	}
	const auto rev = mclo::transpose( g );

	// Then
	CHECK( mclo::has_cycle( g ) );
	REQUIRE_FALSE( sort_res.has_value() );
	CHECK( sort_res.error() == mclo::graph_error::cycle_detected );
	CHECK( scc_count == 2 );
	CHECK( rev.node_count() == 3 );
	CHECK( rev.edge_count() == 3 );
	CHECK( rev.has_edge( rev.node_at_index( 1 ), rev.node_at_index( 0 ) ) );
	CHECK_FALSE( rev.has_edge( rev.node_at_index( 0 ), rev.node_at_index( 1 ) ) );
}

TEST_CASE(
	"pmr static_directed_acyclic_graph_builder with monotonic buffer, build, allocates in buffer", "[static_graph][pmr]"
)
{
	// Given
	std::array<std::byte, 8192> buffer{};
	std::pmr::monotonic_buffer_resource pool( buffer.data(), buffer.size() );
	mclo::pmr::static_directed_acyclic_graph_builder<int, int> builder( &pool );
	const auto a = builder.add_node( 1 );
	const auto b = builder.add_node( 2 );
	builder.add_edge( a, b, 42 );

	// When
	const auto built = std::move( builder ).build();

	// Then
	REQUIRE( built.has_value() );
	CHECK( built->node_count() == 2 );
	CHECK( built->edge_count() == 1 );
	CHECK( ( *built )[ built->node_at_index( 0 ) ] == 1 );
	CHECK( ( *built )[ built->node_at_index( 1 ) ] == 2 );
}
