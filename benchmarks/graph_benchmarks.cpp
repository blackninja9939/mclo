#include <benchmark/benchmark.h>

#include "mclo/container/graph/algorithms.hpp"
#include "mclo/container/graph/graph.hpp"
#include "mclo/container/graph/static_graph.hpp"
#include "mclo/random/random_generator.hpp"
#include "mclo/random/xoshiro256plusplus.hpp"

#include <cstdint>
#include <deque>
#include <utility>
#include <vector>

namespace
{
	struct edge_pair
	{
		std::uint32_t u;
		std::uint32_t v;
		float weight;
	};

	std::vector<edge_pair> make_random_dag_edges( const std::uint32_t node_count, const std::uint32_t avg_degree )
	{
		mclo::random_generator<mclo::xoshiro256plusplus> rng( 42 );
		std::vector<edge_pair> edges;
		edges.reserve( static_cast<std::size_t>( node_count ) * avg_degree );
		for ( std::uint32_t u = 0; u + 1 < node_count; ++u )
		{
			for ( std::uint32_t k = 0; k < avg_degree; ++k )
			{
				const std::uint32_t max_span = std::min<std::uint32_t>( node_count - 1, u + 32 );
				const std::uint32_t v = rng.uniform( u + 1, max_span );
				edges.push_back( edge_pair{ u, v, rng.uniform( 0.5f, 10.0f ) } );
			}
		}
		return edges;
	}

	void graph_build_directed( benchmark::State& state )
	{
		const auto n = static_cast<std::uint32_t>( state.range( 0 ) );
		const auto edges = make_random_dag_edges( n, 4 );

		for ( auto _ : state )
		{
			mclo::directed_multigraph<std::uint32_t, float> g;
			g.reserve( n, static_cast<std::uint32_t>( edges.size() ) );
			std::vector<decltype( g )::node_handle> handles;
			handles.reserve( n );
			for ( std::uint32_t i = 0; i < n; ++i )
			{
				handles.push_back( g.add_node( i ) );
			}
			for ( const auto& e : edges )
			{
				( void )g.add_edge( handles[ e.u ], handles[ e.v ], e.weight );
			}
			auto count = g.edge_count();
			benchmark::DoNotOptimize( count );
		}
	}
	BENCHMARK( graph_build_directed )->Arg( 256 )->Arg( 2048 )->Arg( 16384 );

	void graph_build_std_vector_adjacency( benchmark::State& state )
	{
		const auto n = static_cast<std::uint32_t>( state.range( 0 ) );
		const auto edges = make_random_dag_edges( n, 4 );

		for ( auto _ : state )
		{
			std::vector<std::vector<std::pair<std::uint32_t, float>>> adj( n );
			for ( const auto& e : edges )
			{
				adj[ e.u ].emplace_back( e.v, e.weight );
			}
			auto size = adj.size();
			benchmark::DoNotOptimize( size );
		}
	}
	BENCHMARK( graph_build_std_vector_adjacency )->Arg( 256 )->Arg( 2048 )->Arg( 16384 );

	void graph_directed_edge_add_remove_churn( benchmark::State& state )
	{
		const auto n = static_cast<std::uint32_t>( state.range( 0 ) );
		mclo::directed_multigraph<void, void> g;
		g.reserve( n, n * 4 );
		std::vector<decltype( g )::node_handle> handles;
		handles.reserve( n );
		for ( std::uint32_t i = 0; i < n; ++i )
		{
			handles.push_back( g.add_node() );
		}

		mclo::random_generator<mclo::xoshiro256plusplus> rng( 99 );
		std::vector<decltype( g )::edge_handle> active;
		active.reserve( n * 2 );
		for ( std::uint32_t i = 0; i < n * 2; ++i )
		{
			const auto u = handles[ rng.uniform<std::uint32_t>( 0, n - 1 ) ];
			const auto v = handles[ rng.uniform<std::uint32_t>( 0, n - 1 ) ];
			active.push_back( g.add_edge( u, v ) );
		}

		std::size_t cursor = 0;
		for ( auto _ : state )
		{
			const auto idx = cursor++ % active.size();
			( void )g.remove_edge( active[ idx ] );
			const auto u = handles[ idx % n ];
			const auto v = handles[ ( idx * 7 + 3 ) % n ];
			active[ idx ] = g.add_edge( u, v );
			benchmark::DoNotOptimize( active[ idx ] );
		}
	}
	BENCHMARK( graph_directed_edge_add_remove_churn )->Arg( 1024 )->Arg( 8192 );

	void graph_bfs_uncompacted( benchmark::State& state )
	{
		const auto n = static_cast<std::uint32_t>( state.range( 0 ) );
		const auto edges = make_random_dag_edges( n, 4 );

		mclo::directed_multigraph<std::uint32_t, void> g;
		g.reserve( n, static_cast<std::uint32_t>( edges.size() ) );
		std::vector<decltype( g )::node_handle> handles;
		handles.reserve( n );
		for ( std::uint32_t i = 0; i < n; ++i )
		{
			handles.push_back( g.add_node( i ) );
		}
		// Interleave edge insertion order to scatter adjacency links
		for ( std::size_t stride = 0; stride < 4; ++stride )
		{
			for ( std::size_t i = stride; i < edges.size(); i += 4 )
			{
				( void )g.add_edge( handles[ edges[ i ].u ], handles[ edges[ i ].v ] );
			}
		}

		for ( auto _ : state )
		{
			std::uint64_t sum = 0;
			mclo::breadth_first_search( g, handles[ 0 ], [ & ]( const auto node ) { sum += g[ node ]; } );
			benchmark::DoNotOptimize( sum );
		}
	}
	BENCHMARK( graph_bfs_uncompacted )->Arg( 1024 )->Arg( 8192 );

	void graph_bfs_compacted( benchmark::State& state )
	{
		const auto n = static_cast<std::uint32_t>( state.range( 0 ) );
		const auto edges = make_random_dag_edges( n, 4 );

		mclo::directed_multigraph<std::uint32_t, void> g;
		g.reserve( n, static_cast<std::uint32_t>( edges.size() ) );
		std::vector<decltype( g )::node_handle> handles;
		handles.reserve( n );
		for ( std::uint32_t i = 0; i < n; ++i )
		{
			handles.push_back( g.add_node( i ) );
		}
		for ( std::size_t stride = 0; stride < 4; ++stride )
		{
			for ( std::size_t i = stride; i < edges.size(); i += 4 )
			{
				( void )g.add_edge( handles[ edges[ i ].u ], handles[ edges[ i ].v ] );
			}
		}
		g.compact();

		for ( auto _ : state )
		{
			std::uint64_t sum = 0;
			mclo::breadth_first_search( g, handles[ 0 ], [ & ]( const auto node ) { sum += g[ node ]; } );
			benchmark::DoNotOptimize( sum );
		}
	}
	BENCHMARK( graph_bfs_compacted )->Arg( 1024 )->Arg( 8192 );

	void graph_dijkstra_compacted( benchmark::State& state )
	{
		const auto n = static_cast<std::uint32_t>( state.range( 0 ) );
		const auto edges = make_random_dag_edges( n, 4 );

		mclo::directed_multigraph<void, float> g;
		g.reserve( n, static_cast<std::uint32_t>( edges.size() ) );
		std::vector<decltype( g )::node_handle> handles;
		handles.reserve( n );
		for ( std::uint32_t i = 0; i < n; ++i )
		{
			handles.push_back( g.add_node() );
		}
		for ( const auto& e : edges )
		{
			( void )g.add_edge( handles[ e.u ], handles[ e.v ], e.weight );
		}
		g.compact();

		std::vector<float> distances( n );
		std::vector<std::uint32_t> predecessors( n );

		for ( auto _ : state )
		{
			auto result = mclo::shortest_path_dijkstra( g, handles[ 0 ], distances, predecessors );
			auto dist = result.distance( handles.back() );
			benchmark::DoNotOptimize( dist );
		}
	}
	BENCHMARK( graph_dijkstra_compacted )->Arg( 512 )->Arg( 4096 );

	void graph_render_frame_rebuild_and_schedule( benchmark::State& state )
	{
		const auto passes = static_cast<std::uint32_t>( state.range( 0 ) );
		const auto edges = make_random_dag_edges( passes, 3 );

		mclo::directed_acyclic_multigraph<std::uint32_t, void> dag;
		dag.reserve( passes, static_cast<std::uint32_t>( edges.size() ) );
		std::vector<decltype( dag )::node_handle> handles;
		handles.reserve( passes );

		for ( auto _ : state )
		{
			dag.reset();
			handles.clear();
			for ( std::uint32_t i = 0; i < passes; ++i )
			{
				handles.push_back( dag.add_node( i ) );
			}
			for ( const auto& e : edges )
			{
				( void )dag.add_edge( handles[ e.u ], handles[ e.v ] );
			}
			auto reduced = mclo::transitive_reduction( dag );
			std::size_t level_count = 0;
			for ( const auto level : dag | mclo::topological_levels )
			{
				level_count += !level.empty();
			}
			benchmark::DoNotOptimize( reduced );
			benchmark::DoNotOptimize( level_count );
		}
	}
	BENCHMARK( graph_render_frame_rebuild_and_schedule )->Arg( 64 )->Arg( 256 );

	void static_graph_build_unsorted_dag( benchmark::State& state )
	{
		const auto n = static_cast<std::uint32_t>( state.range( 0 ) );
		// Insert edges in reverse topological order to compare against incremental Pearce-Kelly
		auto edges = make_random_dag_edges( n, 4 );
		std::reverse( edges.begin(), edges.end() );

		mclo::static_directed_acyclic_multigraph_builder<std::uint32_t, float> builder;
		for ( auto _ : state )
		{
			builder.clear();
			builder.reserve( n, static_cast<std::uint32_t>( edges.size() ) );
			for ( std::uint32_t i = 0; i < n; ++i )
			{
				( void )builder.add_node( i );
			}
			for ( const auto& e : edges )
			{
				builder.add_edge( decltype( builder )::node_id{ e.u }, decltype( builder )::node_id{ e.v }, e.weight );
			}
			auto dag = std::move( builder ).build();
			auto levels = dag->level_count();
			benchmark::DoNotOptimize( levels );
		}
	}
	BENCHMARK( static_graph_build_unsorted_dag )->Arg( 256 )->Arg( 2048 );

	void static_graph_bfs( benchmark::State& state )
	{
		const auto n = static_cast<std::uint32_t>( state.range( 0 ) );
		const auto edges = make_random_dag_edges( n, 4 );

		mclo::static_directed_multigraph_builder<std::uint32_t, void> builder;
		builder.reserve( n, static_cast<std::uint32_t>( edges.size() ) );
		for ( std::uint32_t i = 0; i < n; ++i )
		{
			( void )builder.add_node( i );
		}
		for ( const auto& e : edges )
		{
			builder.add_edge( decltype( builder )::node_id{ e.u }, decltype( builder )::node_id{ e.v } );
		}
		const auto g = *std::move( builder ).build();
		const auto start = g.node_at_index( 0 );

		for ( auto _ : state )
		{
			std::uint64_t sum = 0;
			mclo::breadth_first_search( g, start, [ & ]( const auto node ) { sum += g[ node ]; } );
			benchmark::DoNotOptimize( sum );
		}
	}
	BENCHMARK( static_graph_bfs )->Arg( 1024 )->Arg( 8192 );

	void static_graph_dijkstra( benchmark::State& state )
	{
		const auto n = static_cast<std::uint32_t>( state.range( 0 ) );
		const auto edges = make_random_dag_edges( n, 4 );

		mclo::static_directed_multigraph_builder<void, float> builder;
		builder.reserve( n, static_cast<std::uint32_t>( edges.size() ) );
		for ( std::uint32_t i = 0; i < n; ++i )
		{
			( void )builder.add_node();
		}
		for ( const auto& e : edges )
		{
			builder.add_edge( decltype( builder )::node_id{ e.u }, decltype( builder )::node_id{ e.v }, e.weight );
		}
		const auto g = *std::move( builder ).build();
		const auto start = g.node_at_index( 0 );
		const auto goal = g.node_at_index( n - 1 );

		std::vector<float> distances( n );
		std::vector<std::uint32_t> predecessors( n );

		for ( auto _ : state )
		{
			auto result = mclo::shortest_path_dijkstra( g, start, distances, predecessors );
			auto dist = result.distance( goal );
			benchmark::DoNotOptimize( dist );
		}
	}
	BENCHMARK( static_graph_dijkstra )->Arg( 512 )->Arg( 4096 );
}
