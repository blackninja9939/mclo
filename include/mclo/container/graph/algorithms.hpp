#pragma once

#include "mclo/container/dynamic_bitset.hpp"
#include "mclo/container/graph/detail/storage.hpp"
#include "mclo/container/graph/types.hpp"
#include "mclo/container/small_vector.hpp"
#include "mclo/container/span.hpp"
#include "mclo/debug/assert.hpp"
#include "mclo/utility/expected.hpp"
#include "mclo/utility/pipeable.hpp"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <numeric>
#include <optional>
#include <queue>
#include <ranges>
#include <type_traits>
#include <utility>

namespace mclo
{
	/// @brief Concept matching any @ref basic_graph or @ref basic_static_graph container.
	template <typename T>
	concept graph_container = requires( const std::remove_cvref_t<T>& g ) {
		typename std::remove_cvref_t<T>::node_handle;
		typename std::remove_cvref_t<T>::edge_handle;
		typename std::remove_cvref_t<T>::size_type;
		{ std::remove_cvref_t<T>::kind } -> std::convertible_to<graph_kind>;
		{ std::remove_cvref_t<T>::is_directed } -> std::convertible_to<bool>;
		{ std::remove_cvref_t<T>::is_acyclic } -> std::convertible_to<bool>;
		{ std::remove_cvref_t<T>::has_reverse_edges } -> std::convertible_to<bool>;
		{ g.node_count() } -> std::convertible_to<typename std::remove_cvref_t<T>::size_type>;
		{ g.edge_count() } -> std::convertible_to<typename std::remove_cvref_t<T>::size_type>;
		{ g.nodes() } -> std::ranges::range;
		{ g.edges() } -> std::ranges::range;
	};

	/// @brief Concept matching a directed or directed-acyclic graph container.
	template <typename T>
	concept directed_graph_container = graph_container<T> && std::remove_cvref_t<T>::is_directed;

	/// @brief Concept matching a directed graph container that stores reverse (@c in_neighbors / @c in_edges)
	/// adjacency.
	template <typename T>
	concept reverse_directed_graph_container = directed_graph_container<T> && std::remove_cvref_t<T>::has_reverse_edges;

	/// @brief Concept matching a non-acyclic directed graph container.
	template <typename T>
	concept non_acyclic_directed_graph_container = directed_graph_container<T> && !std::remove_cvref_t<T>::is_acyclic;

	/// @brief Concept matching an undirected graph container.
	template <typename T>
	concept undirected_graph_container = graph_container<T> && !std::remove_cvref_t<T>::is_directed;

	/// @brief Concept matching a directed acyclic graph container.
	template <typename T>
	concept dag_graph_container = graph_container<T> && std::remove_cvref_t<T>::is_acyclic;

	/// @brief Concept matching a mutable directed acyclic graph supporting edge removal.
	template <typename T>
	concept mutable_dag_graph_container = dag_graph_container<T>
		&& requires( std::remove_cvref_t<T>& g, typename std::remove_cvref_t<T>::edge_handle e ) {
			   g.remove_edge( e );
		   };

	/// @brief Concept matching a mutable directed graph supporting dynamic node/edge insertion.
	template <typename T>
	concept mutable_directed_graph_container =
		directed_graph_container<T> && requires( std::remove_cvref_t<T>& g ) { g.clear(); };

	/// @brief Control flow directive returned by graph traversal visitors.
	enum class traversal_control : std::uint8_t
	{
		/// @brief Continue traversing normally, exploring the current node's neighbors.
		continue_,

		/// @brief Do not expand the current node's neighbors, but continue visiting other queued nodes.
		skip_children,

		/// @brief Stop the entire traversal immediately.
		stop,
	};

	namespace detail
	{
		template <typename Visitor, typename NodeHandle>
		[[nodiscard]] traversal_control invoke_traversal_visitor( Visitor& visitor, const NodeHandle node )
		{
			if constexpr ( std::same_as<std::invoke_result_t<Visitor&, NodeHandle>, traversal_control> )
			{
				return std::invoke( visitor, node );
			}
			else
			{
				std::invoke( visitor, node );
				return traversal_control::continue_;
			}
		}

		template <graph_container Graph>
		[[nodiscard]] auto forward_neighbors( const Graph& graph, const typename Graph::node_handle node ) noexcept
		{
			if constexpr ( Graph::is_directed )
			{
				return graph.out_neighbors( node );
			}
			else
			{
				return graph.neighbors( node );
			}
		}

		template <graph_container Graph>
		[[nodiscard]] auto forward_edges( const Graph& graph, const typename Graph::node_handle node ) noexcept
		{
			if constexpr ( Graph::is_directed )
			{
				return graph.out_edges( node );
			}
			else
			{
				return graph.edges( node );
			}
		}
	}

	/// @brief Lazy single-pass @c std::ranges::view yielding every node reachable backwards (ancestors) or forwards
	/// (descendants) from a seed set in a directed or acyclic graph.
	/// @details Models @c std::ranges::input_range and @c std::ranges::view. Owns inline @ref small_vector scratch
	/// buffers and therefore does not model @c std::ranges::borrowed_range.
	/// @tparam Graph Directed or acyclic graph container specialization.
	/// @tparam Reverse @c true to traverse incoming edges (ancestors), @c false to traverse outgoing edges
	/// (descendants).
	/// @see ancestors
	/// @see descendants
	template <directed_graph_container Graph, bool Reverse>
		requires( !Reverse || reverse_directed_graph_container<Graph> )
	class graph_reachability_view : public std::ranges::view_interface<graph_reachability_view<Graph, Reverse>>
	{
	public:
		using node_handle = typename Graph::node_handle;
		using size_type = typename Graph::size_type;

		class iterator
		{
		public:
			using iterator_concept = std::input_iterator_tag;
			using value_type = node_handle;
			using difference_type = std::ptrdiff_t;

			constexpr iterator() noexcept = default;

			explicit constexpr iterator( graph_reachability_view* const view ) noexcept
				: m_view( view )
			{
			}

			[[nodiscard]] node_handle operator*() const noexcept
			{
				return m_view->m_graph->node_at_index( m_view->m_queue[ m_view->m_head ] );
			}

			iterator& operator++()
			{
				m_view->advance();
				return *this;
			}

			void operator++( int )
			{
				++( *this );
			}

			[[nodiscard]] bool operator==( std::default_sentinel_t ) const noexcept
			{
				return !m_view || m_view->m_head >= m_view->m_queue.size();
			}

		private:
			graph_reachability_view* m_view = nullptr;
		};

		graph_reachability_view() = default;

		graph_reachability_view( const Graph& graph, const mclo::span<const node_handle> seeds )
			: m_graph( &graph )
			, m_visited( graph.node_count() )
		{
			for ( const node_handle seed : seeds )
			{
				if ( graph.is_valid( seed ) )
				{
					const size_type idx = graph.dense_index( seed );
					if ( !m_visited.test_set( idx ) )
					{
						m_queue.push_back( idx );
					}
				}
			}
		}

		graph_reachability_view( const graph_reachability_view& ) = delete;
		graph_reachability_view& operator=( const graph_reachability_view& ) = delete;
		graph_reachability_view( graph_reachability_view&& ) noexcept = default;
		graph_reachability_view& operator=( graph_reachability_view&& ) noexcept = default;

		[[nodiscard]] iterator begin() noexcept
		{
			return iterator( this );
		}

		[[nodiscard]] std::default_sentinel_t end() const noexcept
		{
			return std::default_sentinel;
		}

	private:
		void advance()
		{
			const size_type cur_idx = m_queue[ m_head++ ];
			const node_handle cur = m_graph->node_at_index( cur_idx );

			if constexpr ( Reverse )
			{
				for ( const node_handle prev : m_graph->in_neighbors( cur ) )
				{
					const size_type prev_idx = m_graph->dense_index( prev );
					if ( !m_visited.test_set( prev_idx ) )
					{
						m_queue.push_back( prev_idx );
					}
				}
			}
			else
			{
				for ( const node_handle nxt : m_graph->out_neighbors( cur ) )
				{
					const size_type nxt_idx = m_graph->dense_index( nxt );
					if ( !m_visited.test_set( nxt_idx ) )
					{
						m_queue.push_back( nxt_idx );
					}
				}
			}
		}

		const Graph* m_graph = nullptr;
		detail::small_graph_bitset m_visited;
		mclo::small_vector<size_type, 64> m_queue;
		std::uint32_t m_head = 0;
	};

	// --- Callback-Based Traversals ---

	/// @brief Performs an iterative breadth-first search starting at @p start.
	/// @tparam Graph Graph container specialization.
	/// @tparam Visitor Callable invoked with each visited @c node_handle; may return @c void or @ref traversal_control.
	/// @param graph Graph to traverse.
	/// @param start Valid starting node handle.
	/// @param visitor Visitor invoked once per visited node in BFS order.
	/// @pre @c graph.is_valid(start) is @c true.
	template <graph_container Graph, typename Visitor>
		requires std::invocable<Visitor&, typename Graph::node_handle>
	void breadth_first_search( const Graph& graph, const typename Graph::node_handle start, Visitor&& visitor )
	{
		using size_type = typename Graph::size_type;
		const size_type start_idx = graph.dense_index( start );

		detail::small_graph_bitset visited( graph.node_count() );
		mclo::small_vector<size_type, 64> queue;
		std::uint32_t head = 0;

		visited.set( start_idx );
		queue.push_back( start_idx );

		while ( head < queue.size() )
		{
			const size_type cur_idx = queue[ head++ ];
			const auto cur = graph.node_at_index( cur_idx );

			const traversal_control ctrl = detail::invoke_traversal_visitor( visitor, cur );
			if ( ctrl == traversal_control::stop )
			{
				return;
			}
			if ( ctrl == traversal_control::skip_children )
			{
				continue;
			}

			for ( const auto nxt : detail::forward_neighbors( graph, cur ) )
			{
				const size_type nxt_idx = graph.dense_index( nxt );
				if ( !visited.test_set( nxt_idx ) )
				{
					queue.push_back( nxt_idx );
				}
			}
		}
	}

	/// @brief Performs a reverse breadth-first search following incoming edges starting at @p start.
	/// @details Useful for reverse reachability and dead-pass culling in render or task graphs.
	/// @tparam Graph Directed or acyclic graph container specialization.
	/// @tparam Visitor Callable invoked with each visited @c node_handle; may return @c void or @ref traversal_control.
	/// @param graph Directed graph to traverse backwards.
	/// @param start Valid starting node handle.
	/// @param visitor Visitor invoked once per visited node in reverse BFS order.
	/// @pre @c graph.is_valid(start) is @c true.
	template <reverse_directed_graph_container Graph, typename Visitor>
		requires std::invocable<Visitor&, typename Graph::node_handle>
	void reverse_breadth_first_search( const Graph& graph, const typename Graph::node_handle start, Visitor&& visitor )
	{
		using size_type = typename Graph::size_type;
		const size_type start_idx = graph.dense_index( start );

		detail::small_graph_bitset visited( graph.node_count() );
		mclo::small_vector<size_type, 64> queue;
		std::uint32_t head = 0;

		visited.set( start_idx );
		queue.push_back( start_idx );

		while ( head < queue.size() )
		{
			const size_type cur_idx = queue[ head++ ];
			const auto cur = graph.node_at_index( cur_idx );

			const traversal_control ctrl = detail::invoke_traversal_visitor( visitor, cur );
			if ( ctrl == traversal_control::stop )
			{
				return;
			}
			if ( ctrl == traversal_control::skip_children )
			{
				continue;
			}

			for ( const auto prev : graph.in_neighbors( cur ) )
			{
				const size_type prev_idx = graph.dense_index( prev );
				if ( !visited.test_set( prev_idx ) )
				{
					queue.push_back( prev_idx );
				}
			}
		}
	}

	/// @brief Performs an iterative pre-order depth-first search starting at @p start.
	/// @tparam Graph Graph container specialization.
	/// @tparam Visitor Callable invoked with each visited @c node_handle; may return @c void or @ref traversal_control.
	/// @param graph Graph to traverse.
	/// @param start Valid starting node handle.
	/// @param visitor Visitor invoked once per visited node in pre-order DFS.
	/// @pre @c graph.is_valid(start) is @c true.
	template <graph_container Graph, typename Visitor>
		requires std::invocable<Visitor&, typename Graph::node_handle>
	void depth_first_search( const Graph& graph, const typename Graph::node_handle start, Visitor&& visitor )
	{
		using size_type = typename Graph::size_type;
		const size_type start_idx = graph.dense_index( start );

		detail::small_graph_bitset visited( graph.node_count() );
		mclo::small_vector<size_type, 64> stack;

		visited.set( start_idx );
		stack.push_back( start_idx );

		while ( !stack.empty() )
		{
			const size_type cur_idx = stack.back();
			stack.pop_back();
			const auto cur = graph.node_at_index( cur_idx );

			const traversal_control ctrl = detail::invoke_traversal_visitor( visitor, cur );
			if ( ctrl == traversal_control::stop )
			{
				return;
			}
			if ( ctrl == traversal_control::skip_children )
			{
				continue;
			}

			for ( const auto nxt : detail::forward_neighbors( graph, cur ) )
			{
				const size_type nxt_idx = graph.dense_index( nxt );
				if ( !visited.test_set( nxt_idx ) )
				{
					stack.push_back( nxt_idx );
				}
			}
		}
	}

	/// @brief Performs an iterative depth-first search with both pre-order and post-order visitor hooks.
	/// @tparam Graph Graph container specialization.
	/// @tparam PreVisitor Callable invoked when first entering a node; may return @c void or @ref traversal_control.
	/// @tparam PostVisitor Callable invoked after all descendants of a node have finished.
	/// @param graph Graph to traverse.
	/// @param start Valid starting node handle.
	/// @param pre_visitor Pre-order callback.
	/// @param post_visitor Post-order callback.
	/// @pre @c graph.is_valid(start) is @c true.
	template <graph_container Graph, typename PreVisitor, typename PostVisitor>
		requires(
			std::invocable<PreVisitor&, typename Graph::node_handle>
			&& std::invocable<PostVisitor&, typename Graph::node_handle>
		)
	void depth_first_search(
		const Graph& graph,
		const typename Graph::node_handle start,
		PreVisitor&& pre_visitor,
		PostVisitor&& post_visitor
	)
	{
		using size_type = typename Graph::size_type;
		using neighbor_range = decltype( detail::forward_neighbors( graph, start ) );
		using neighbor_iter = decltype( std::declval<neighbor_range>().begin() );

		struct frame
		{
			size_type node_idx;
			neighbor_iter it;
			neighbor_iter end;
		};

		const size_type start_idx = graph.dense_index( start );
		detail::small_graph_bitset visited( graph.node_count() );
		mclo::small_vector<frame, 32> stack;

		visited.set( start_idx );
		const traversal_control start_ctrl = detail::invoke_traversal_visitor( pre_visitor, start );
		if ( start_ctrl == traversal_control::stop )
		{
			return;
		}
		if ( start_ctrl == traversal_control::skip_children )
		{
			std::invoke( post_visitor, start );
			return;
		}

		auto start_nbrs = detail::forward_neighbors( graph, start );
		stack.push_back( frame{ start_idx, start_nbrs.begin(), start_nbrs.end() } );

		while ( !stack.empty() )
		{
			frame& top = stack.back();
			if ( top.it != top.end )
			{
				const auto nxt = *top.it;
				++top.it;
				const size_type nxt_idx = graph.dense_index( nxt );
				if ( !visited.test_set( nxt_idx ) )
				{
					const traversal_control ctrl = detail::invoke_traversal_visitor( pre_visitor, nxt );
					if ( ctrl == traversal_control::stop )
					{
						return;
					}
					if ( ctrl == traversal_control::skip_children )
					{
						std::invoke( post_visitor, nxt );
						continue;
					}
					auto nbrs = detail::forward_neighbors( graph, nxt );
					stack.push_back( frame{ nxt_idx, nbrs.begin(), nbrs.end() } );
				}
			}
			else
			{
				const auto finished = graph.node_at_index( top.node_idx );
				stack.pop_back();
				std::invoke( post_visitor, finished );
			}
		}
	}

	// --- Lazy Input-Range Views & Pipeable Adaptors ---

	/// @brief Lazy single-pass @c std::ranges::view yielding every node able to reach any sink node in a directed or
	/// acyclic graph (including the valid sinks themselves).
	/// @tparam Graph Directed or acyclic graph specialization with reverse adjacency enabled.
	/// @see ancestors
	template <reverse_directed_graph_container Graph>
	using ancestors_view = graph_reachability_view<Graph, true>;

	/// @brief Lazy single-pass @c std::ranges::view yielding every node reachable from any source node in a directed or
	/// acyclic graph (including the valid sources themselves).
	/// @tparam Graph Directed or acyclic graph specialization.
	/// @see descendants
	template <directed_graph_container Graph>
	using descendants_view = graph_reachability_view<Graph, false>;

	/// @brief Lazy single-pass @c std::ranges::view that yields parallel execution wavefronts (topological levels) of a
	/// directed acyclic graph one level at a time.
	/// @details Level @c 0 contains all root nodes (@c in_degree == 0); level @c k contains nodes whose predecessors
	/// all reside in earlier levels. Each dereference returns an @ref mclo::span over the current level's node handles.
	/// @note The returned span borrows an internal reusable buffer and is invalidated on the next increment.
	/// @tparam Graph Directed acyclic graph specialization.
	template <dag_graph_container Graph>
	class topological_levels_view : public std::ranges::view_interface<topological_levels_view<Graph>>
	{
	public:
		using node_handle = typename Graph::node_handle;
		using size_type = typename Graph::size_type;

		class iterator
		{
		public:
			using iterator_concept = std::input_iterator_tag;
			using value_type = mclo::span<const node_handle>;
			using difference_type = std::ptrdiff_t;

			constexpr iterator() noexcept = default;

			explicit constexpr iterator( topological_levels_view* const view ) noexcept
				: m_view( view )
			{
			}

			[[nodiscard]] mclo::span<const node_handle> operator*() const noexcept
			{
				return mclo::span<const node_handle>( m_view->m_current_level.data(), m_view->m_current_level.size() );
			}

			iterator& operator++()
			{
				m_view->advance();
				return *this;
			}

			void operator++( int )
			{
				++( *this );
			}

			[[nodiscard]] bool operator==( std::default_sentinel_t ) const noexcept
			{
				return !m_view || m_view->m_current_level.empty();
			}

		private:
			topological_levels_view* m_view = nullptr;
		};

		topological_levels_view() = default;

		explicit topological_levels_view( const Graph& dag )
			: m_graph( &dag )
			, m_remaining_in( static_cast<std::uint32_t>( dag.node_count() ), 0 )
		{
			const size_type v_count = dag.node_count();
			if constexpr ( Graph::has_reverse_edges )
			{
				for ( size_type i = 0; i < v_count; ++i )
				{
					const node_handle node = dag.node_at_index( i );
					const size_type deg = dag.in_degree( node );
					m_remaining_in[ i ] = deg;
					if ( deg == 0 )
					{
						m_current_level.push_back( node );
					}
				}
			}
			else
			{
				for ( size_type i = 0; i < v_count; ++i )
				{
					for ( const node_handle nxt : dag.out_neighbors( dag.node_at_index( i ) ) )
					{
						++m_remaining_in[ dag.dense_index( nxt ) ];
					}
				}
				for ( size_type i = 0; i < v_count; ++i )
				{
					if ( m_remaining_in[ i ] == 0 )
					{
						m_current_level.push_back( dag.node_at_index( i ) );
					}
				}
			}
		}

		topological_levels_view( const topological_levels_view& ) = delete;
		topological_levels_view& operator=( const topological_levels_view& ) = delete;
		topological_levels_view( topological_levels_view&& ) noexcept = default;
		topological_levels_view& operator=( topological_levels_view&& ) noexcept = default;

		[[nodiscard]] iterator begin() noexcept
		{
			return iterator( this );
		}

		[[nodiscard]] std::default_sentinel_t end() const noexcept
		{
			return std::default_sentinel;
		}

	private:
		void advance()
		{
			m_next_level.clear();
			for ( const node_handle u : m_current_level )
			{
				for ( const node_handle v : m_graph->out_neighbors( u ) )
				{
					const size_type v_idx = m_graph->dense_index( v );
					if ( --m_remaining_in[ v_idx ] == 0 )
					{
						m_next_level.push_back( v );
					}
				}
			}
			m_current_level.swap( m_next_level );
		}

		const Graph* m_graph = nullptr;
		mclo::small_vector<size_type, 64> m_remaining_in;
		mclo::small_vector<node_handle, 64> m_current_level;
		mclo::small_vector<node_handle, 64> m_next_level;
	};

	/// @brief Lazy single-pass @c std::ranges::view yielding each connected component of an undirected graph as a span.
	/// @note The returned span borrows an internal reusable buffer and is invalidated on the next increment.
	/// @tparam Graph Undirected graph specialization.
	template <undirected_graph_container Graph>
	class connected_components_view : public std::ranges::view_interface<connected_components_view<Graph>>
	{
	public:
		using node_handle = typename Graph::node_handle;
		using size_type = typename Graph::size_type;

		class iterator
		{
		public:
			using iterator_concept = std::input_iterator_tag;
			using value_type = mclo::span<const node_handle>;
			using difference_type = std::ptrdiff_t;

			constexpr iterator() noexcept = default;

			explicit constexpr iterator( connected_components_view* const view ) noexcept
				: m_view( view )
			{
			}

			[[nodiscard]] mclo::span<const node_handle> operator*() const noexcept
			{
				return mclo::span<const node_handle>( m_view->m_component.data(), m_view->m_component.size() );
			}

			iterator& operator++()
			{
				m_view->advance();
				return *this;
			}

			void operator++( int )
			{
				++( *this );
			}

			[[nodiscard]] bool operator==( std::default_sentinel_t ) const noexcept
			{
				return !m_view || m_view->m_component.empty();
			}

		private:
			connected_components_view* m_view = nullptr;
		};

		connected_components_view() = default;

		explicit connected_components_view( const Graph& graph )
			: m_graph( &graph )
			, m_visited( graph.node_count() )
		{
			advance();
		}

		connected_components_view( const connected_components_view& ) = delete;
		connected_components_view& operator=( const connected_components_view& ) = delete;
		connected_components_view( connected_components_view&& ) noexcept = default;
		connected_components_view& operator=( connected_components_view&& ) noexcept = default;

		[[nodiscard]] iterator begin() noexcept
		{
			return iterator( this );
		}

		[[nodiscard]] std::default_sentinel_t end() const noexcept
		{
			return std::default_sentinel;
		}

	private:
		void advance()
		{
			m_component.clear();
			const size_type v_count = m_graph->node_count();
			while ( m_next_start < v_count && m_visited.test_set( m_next_start ) )
			{
				++m_next_start;
			}
			if ( m_next_start >= v_count )
			{
				return;
			}

			m_stack.push_back( m_next_start++ );
			while ( !m_stack.empty() )
			{
				const size_type cur_idx = m_stack.back();
				m_stack.pop_back();
				const node_handle cur = m_graph->node_at_index( cur_idx );
				m_component.push_back( cur );

				for ( const node_handle nxt : m_graph->neighbors( cur ) )
				{
					const size_type nxt_idx = m_graph->dense_index( nxt );
					if ( !m_visited.test_set( nxt_idx ) )
					{
						m_stack.push_back( nxt_idx );
					}
				}
			}
		}

		const Graph* m_graph = nullptr;
		detail::small_graph_bitset m_visited;
		mclo::small_vector<size_type, 64> m_stack;
		mclo::small_vector<node_handle, 64> m_component;
		size_type m_next_start = 0;
	};

	/// @brief Lazy single-pass @c std::ranges::view yielding strongly connected components of a directed graph in
	/// reverse topological order using iterative Tarjan's algorithm.
	/// @note The returned span borrows an internal reusable buffer and is invalidated on the next increment.
	/// @tparam Graph Directed or acyclic graph specialization.
	template <directed_graph_container Graph>
	class strongly_connected_components_view
		: public std::ranges::view_interface<strongly_connected_components_view<Graph>>
	{
	public:
		using node_handle = typename Graph::node_handle;
		using size_type = typename Graph::size_type;

		class iterator
		{
		public:
			using iterator_concept = std::input_iterator_tag;
			using value_type = mclo::span<const node_handle>;
			using difference_type = std::ptrdiff_t;

			constexpr iterator() noexcept = default;

			explicit constexpr iterator( strongly_connected_components_view* const view ) noexcept
				: m_view( view )
			{
			}

			[[nodiscard]] mclo::span<const node_handle> operator*() const noexcept
			{
				return mclo::span<const node_handle>( m_view->m_component.data(), m_view->m_component.size() );
			}

			iterator& operator++()
			{
				m_view->advance();
				return *this;
			}

			void operator++( int )
			{
				++( *this );
			}

			[[nodiscard]] bool operator==( std::default_sentinel_t ) const noexcept
			{
				return !m_view || m_view->m_component.empty();
			}

		private:
			strongly_connected_components_view* m_view = nullptr;
		};

		strongly_connected_components_view() = default;

		explicit strongly_connected_components_view( const Graph& graph )
			: m_graph( &graph )
			, m_disc( static_cast<std::uint32_t>( graph.node_count() ), unvisited )
			, m_low( static_cast<std::uint32_t>( graph.node_count() ), 0 )
			, m_on_stack( graph.node_count() )
		{
			advance();
		}

		strongly_connected_components_view( const strongly_connected_components_view& ) = delete;
		strongly_connected_components_view& operator=( const strongly_connected_components_view& ) = delete;
		strongly_connected_components_view( strongly_connected_components_view&& ) noexcept = default;
		strongly_connected_components_view& operator=( strongly_connected_components_view&& ) noexcept = default;

		[[nodiscard]] iterator begin() noexcept
		{
			return iterator( this );
		}

		[[nodiscard]] std::default_sentinel_t end() const noexcept
		{
			return std::default_sentinel;
		}

	private:
		using neighbor_range = decltype( std::declval<const Graph&>().out_neighbors( node_handle{} ) );
		using neighbor_iterator = decltype( std::declval<neighbor_range>().begin() );

		static constexpr size_type unvisited = std::numeric_limits<size_type>::max();

		struct frame
		{
			size_type node_idx;
			neighbor_iterator it;
			neighbor_iterator end;
		};

		void advance()
		{
			m_component.clear();
			const size_type v_count = m_graph->node_count();

			while ( true )
			{
				if ( m_call_stack.empty() )
				{
					while ( m_next_start < v_count && m_disc[ m_next_start ] != unvisited )
					{
						++m_next_start;
					}
					if ( m_next_start >= v_count )
					{
						return;
					}
					const size_type start = m_next_start++;
					m_disc[ start ] = m_low[ start ] = m_next_disc++;
					m_tarjan_stack.push_back( start );
					m_on_stack.set( start );
					auto start_nbrs = m_graph->out_neighbors( m_graph->node_at_index( start ) );
					m_call_stack.push_back( frame{ start, start_nbrs.begin(), start_nbrs.end() } );
				}

				frame& top = m_call_stack.back();
				if ( top.it != top.end )
				{
					const node_handle v_handle = *top.it;
					++top.it;
					const size_type v = m_graph->dense_index( v_handle );
					if ( m_disc[ v ] == unvisited )
					{
						m_disc[ v ] = m_low[ v ] = m_next_disc++;
						m_tarjan_stack.push_back( v );
						m_on_stack.set( v );
						auto v_nbrs = m_graph->out_neighbors( v_handle );
						m_call_stack.push_back( frame{ v, v_nbrs.begin(), v_nbrs.end() } );
					}
					else if ( m_on_stack.test( v ) )
					{
						m_low[ top.node_idx ] = std::min( m_low[ top.node_idx ], m_disc[ v ] );
					}
				}
				else
				{
					const size_type u = top.node_idx;
					m_call_stack.pop_back();
					if ( !m_call_stack.empty() )
					{
						const size_type parent = m_call_stack.back().node_idx;
						m_low[ parent ] = std::min( m_low[ parent ], m_low[ u ] );
					}
					if ( m_low[ u ] == m_disc[ u ] )
					{
						while ( true )
						{
							const size_type member = m_tarjan_stack.back();
							m_tarjan_stack.pop_back();
							m_on_stack.reset( member );
							m_component.push_back( m_graph->node_at_index( member ) );
							if ( member == u )
							{
								break;
							}
						}
						return;
					}
				}
			}
		}

		const Graph* m_graph = nullptr;
		mclo::small_vector<size_type, 64> m_disc;
		mclo::small_vector<size_type, 64> m_low;
		detail::small_graph_bitset m_on_stack;
		mclo::small_vector<size_type, 64> m_tarjan_stack;
		mclo::small_vector<frame, 32> m_call_stack;
		mclo::small_vector<node_handle, 64> m_component;
		size_type m_next_start = 0;
		size_type m_next_disc = 0;
	};

	namespace detail
	{
		template <typename NodeHandle, bool Reverse>
		struct graph_reachability_closure : pipeable_closure<graph_reachability_closure<NodeHandle, Reverse>>
		{
			mclo::span<const NodeHandle> seeds;

			template <directed_graph_container Graph>
				requires(
					std::same_as<typename Graph::node_handle, NodeHandle>
					&& ( !Reverse || reverse_directed_graph_container<Graph> )
				)
			[[nodiscard]] graph_reachability_view<Graph, Reverse> operator()( const Graph& graph ) const
			{
				return graph_reachability_view<Graph, Reverse>( graph, seeds );
			}
		};

		template <bool Reverse>
		struct graph_reachability_fn
		{
			template <directed_graph_container Graph>
				requires( !Reverse || reverse_directed_graph_container<Graph> )
			[[nodiscard]] graph_reachability_view<Graph, Reverse> operator()(
				const Graph& graph, const mclo::span<const typename Graph::node_handle> seeds
			) const
			{
				return graph_reachability_view<Graph, Reverse>( graph, seeds );
			}

			template <typename NodeHandle>
			[[nodiscard]] constexpr graph_reachability_closure<NodeHandle, Reverse> operator()(
				const std::initializer_list<NodeHandle> seeds
			) const noexcept
			{
				return { {}, mclo::span<const NodeHandle>( seeds ) };
			}

			template <std::ranges::contiguous_range Range>
				requires std::ranges::sized_range<Range>
			[[nodiscard]] constexpr auto operator()( const Range& seeds ) const noexcept
			{
				using node_handle = std::remove_const_t<std::ranges::range_value_t<Range>>;
				return graph_reachability_closure<node_handle, Reverse>{
					{}, mclo::span<const node_handle>( std::ranges::data( seeds ), std::ranges::size( seeds ) )
				};
			}
		};

		struct topological_levels_fn : pipeable_closure<topological_levels_fn>
		{
			template <dag_graph_container Graph>
			[[nodiscard]] auto operator()( const Graph& dag ) const
			{
				if constexpr ( requires { dag.levels(); } )
				{
					return dag.levels();
				}
				else
				{
					return topological_levels_view<Graph>( dag );
				}
			}
		};

		struct connected_components_fn : pipeable_closure<connected_components_fn>
		{
			template <undirected_graph_container Graph>
			[[nodiscard]] connected_components_view<Graph> operator()( const Graph& graph ) const
			{
				return connected_components_view<Graph>( graph );
			}
		};

		struct strongly_connected_components_fn : pipeable_closure<strongly_connected_components_fn>
		{
			template <directed_graph_container Graph>
			[[nodiscard]] strongly_connected_components_view<Graph> operator()( const Graph& graph ) const
			{
				return strongly_connected_components_view<Graph>( graph );
			}
		};
	}

	/// @brief Pipeable range adaptor object producing an @ref ancestors_view over a directed or acyclic graph.
	/// @details Supports both direct invocation @c mclo::ancestors(graph, {sink}) and pipe syntax
	/// @c graph | mclo::ancestors({sink}). Accepts any contiguous range or braced initializer list of node handles.
	/// @note When using pipe syntax with a braced initializer list, consume the piped expression within the same full
	/// expression so the temporary initializer list does not dangle.
	inline constexpr detail::graph_reachability_fn<true> ancestors{};

	/// @brief Pipeable range adaptor object producing a @ref descendants_view over a directed or acyclic graph.
	/// @details Supports both direct invocation @c mclo::descendants(graph, {source}) and pipe syntax
	/// @c graph | mclo::descendants({source}). Accepts any contiguous range or braced initializer list of node handles.
	/// @note When using pipe syntax with a braced initializer list, consume the piped expression within the same full
	/// expression so the temporary initializer list does not dangle.
	inline constexpr detail::graph_reachability_fn<false> descendants{};

	/// @brief Pipeable range adaptor object producing a @ref topological_levels_view over a directed acyclic graph.
	/// @details Supports both @c mclo::topological_levels(dag) and @c dag | mclo::topological_levels.
	inline constexpr detail::topological_levels_fn topological_levels{};

	/// @brief Pipeable range adaptor object producing a @ref connected_components_view over an undirected graph.
	/// @details Supports both @c mclo::connected_components(graph) and @c graph | mclo::connected_components.
	inline constexpr detail::connected_components_fn connected_components{};

	/// @brief Pipeable range adaptor object producing a @ref strongly_connected_components_view over a directed graph.
	/// @details Supports both @c mclo::strongly_connected_components(graph) and
	/// @c graph | mclo::strongly_connected_components.
	inline constexpr detail::strongly_connected_components_fn strongly_connected_components{};

	// --- Scalar Queries ---

	/// @brief Checks whether @p to is reachable from @p from along zero or more edges.
	/// @details On directed acyclic graphs, uses topological rank pruning for @c O(1) negative answers whenever
	/// @c topological_rank(from) >= topological_rank(to).
	/// @param graph Graph to query.
	/// @param from Source node handle.
	/// @param to Destination node handle.
	/// @return @c true if a path exists from @p from to @p to, @c false otherwise (or if either handle is invalid).
	template <graph_container Graph>
	[[nodiscard]] bool is_reachable(
		const Graph& graph, const typename Graph::node_handle from, const typename Graph::node_handle to
	)
	{
		if ( !graph.is_valid( from ) || !graph.is_valid( to ) )
		{
			return false;
		}
		if ( from == to )
		{
			return true;
		}
		if constexpr ( Graph::is_acyclic )
		{
			const auto target_rank = graph.topological_rank( to );
			if ( graph.topological_rank( from ) >= target_rank )
			{
				return false;
			}

			using size_type = typename Graph::size_type;
			const size_type start_idx = graph.dense_index( from );
			const size_type goal_idx = graph.dense_index( to );
			detail::small_graph_bitset visited( graph.node_count() );
			mclo::small_vector<size_type, 64> stack;

			visited.set( start_idx );
			stack.push_back( start_idx );
			while ( !stack.empty() )
			{
				const auto cur = graph.node_at_index( stack.back() );
				stack.pop_back();
				for ( const auto nxt : graph.out_neighbors( cur ) )
				{
					const size_type nxt_idx = graph.dense_index( nxt );
					if ( nxt_idx == goal_idx )
					{
						return true;
					}
					if ( graph.topological_rank( nxt ) < target_rank && !visited.test_set( nxt_idx ) )
					{
						stack.push_back( nxt_idx );
					}
				}
			}
			return false;
		}
		else
		{
			bool found = false;
			breadth_first_search( graph, from, [ & ]( const typename Graph::node_handle node ) {
				if ( node == to )
				{
					found = true;
					return traversal_control::stop;
				}
				return traversal_control::continue_;
			} );
			return found;
		}
	}

	/// @brief Checks whether @p graph contains any cycle.
	/// @details Always returns @c false in @c O(1) time for directed acyclic graphs. Handles self-loops and parallel
	/// edges accurately on both directed and undirected multigraphs.
	/// @param graph Graph to check.
	/// @return @c true if @p graph contains at least one cycle, @c false otherwise.
	template <graph_container Graph>
	[[nodiscard]] bool has_cycle( const Graph& graph )
	{
		if constexpr ( Graph::is_acyclic )
		{
			return false;
		}
		else if constexpr ( Graph::is_directed )
		{
			using size_type = typename Graph::size_type;
			const size_type v_count = graph.node_count();
			if ( v_count == 0 || !graph.has_edges() )
			{
				return false;
			}

			using neighbor_range = decltype( graph.out_neighbors( graph.node_at_index( 0 ) ) );
			using neighbor_iterator = decltype( std::declval<neighbor_range>().begin() );
			struct frame
			{
				size_type node_idx;
				neighbor_iterator it;
				neighbor_iterator end;
			};

			// 0 = unvisited, 1 = on current DFS stack, 2 = completely explored
			mclo::small_vector<std::uint8_t, 64> color( static_cast<std::uint32_t>( v_count ), 0 );
			mclo::small_vector<frame, 32> stack;

			for ( size_type start = 0; start < v_count; ++start )
			{
				if ( color[ start ] != 0 )
				{
					continue;
				}
				color[ start ] = 1;
				auto start_nbrs = graph.out_neighbors( graph.node_at_index( start ) );
				stack.push_back( frame{ start, start_nbrs.begin(), start_nbrs.end() } );

				while ( !stack.empty() )
				{
					frame& top = stack.back();
					if ( top.it != top.end )
					{
						const auto nxt = *top.it;
						++top.it;
						const size_type nxt_idx = graph.dense_index( nxt );
						if ( color[ nxt_idx ] == 1 )
						{
							return true;
						}
						if ( color[ nxt_idx ] == 0 )
						{
							color[ nxt_idx ] = 1;
							auto nbrs = graph.out_neighbors( nxt );
							stack.push_back( frame{ nxt_idx, nbrs.begin(), nbrs.end() } );
						}
					}
					else
					{
						color[ top.node_idx ] = 2;
						stack.pop_back();
					}
				}
			}
			return false;
		}
		else
		{
			using size_type = typename Graph::size_type;
			using edge_handle = typename Graph::edge_handle;
			const size_type v_count = graph.node_count();
			if ( v_count == 0 || !graph.has_edges() )
			{
				return false;
			}

			using edge_range = decltype( graph.edges( graph.node_at_index( 0 ) ) );
			using edge_iter = decltype( std::declval<edge_range>().begin() );
			struct frame
			{
				size_type node_idx;
				edge_handle parent_edge;
				edge_iter it;
				edge_iter end;
			};

			detail::small_graph_bitset visited( v_count );
			mclo::small_vector<frame, 32> stack;

			for ( size_type start = 0; start < v_count; ++start )
			{
				if ( visited.test( start ) )
				{
					continue;
				}
				visited.set( start );
				auto start_edges = graph.edges( graph.node_at_index( start ) );
				stack.push_back( frame{ start, edge_handle{}, start_edges.begin(), start_edges.end() } );

				while ( !stack.empty() )
				{
					frame& top = stack.back();
					if ( top.it != top.end )
					{
						const edge_handle e = *top.it;
						++top.it;
						if ( e == top.parent_edge )
						{
							continue;
						}
						const auto cur_handle = graph.node_at_index( top.node_idx );
						const auto nxt_handle = graph.opposite( e, cur_handle );
						const size_type nxt_idx = graph.dense_index( nxt_handle );
						if ( visited.test( nxt_idx ) )
						{
							return true;
						}
						visited.set( nxt_idx );
						auto nxt_edges = graph.edges( nxt_handle );
						stack.push_back( frame{ nxt_idx, e, nxt_edges.begin(), nxt_edges.end() } );
					}
					else
					{
						stack.pop_back();
					}
				}
			}
			return false;
		}
	}

	// --- Output-Iterator & Caller-Buffer Algorithms ---

	/// @brief Computes a topological ordering of a non-acyclic directed graph using Kahn's algorithm and writes it to
	/// @p out.
	/// @details Constrained to non-DAG directed graphs because @ref directed_acyclic_graph already maintains its
	/// topological order incrementally via @ref basic_graph::topological_order. Nothing is written to @p out if a cycle
	/// is detected.
	/// @tparam Graph Non-acyclic directed graph specialization.
	/// @tparam Out Output iterator accepting @c node_handle values.
	/// @param graph Directed graph to topologically sort.
	/// @param out Output iterator receiving the sorted @c node_handle sequence.
	/// @return Past-the-end output iterator on success, or @ref graph_error::cycle_detected if @p graph has a cycle.
	/// @see basic_graph::topological_order
	template <non_acyclic_directed_graph_container Graph, std::output_iterator<typename Graph::node_handle> Out>
	[[nodiscard]] expected<Out, graph_error> topological_sort( const Graph& graph, Out out )
	{
		using node_handle = typename Graph::node_handle;
		using size_type = typename Graph::size_type;

		const size_type v_count = graph.node_count();
		mclo::small_vector<size_type, 64> remaining_in( static_cast<std::uint32_t>( v_count ), 0 );
		mclo::small_vector<size_type, 64> ready;
		ready.reserve( static_cast<std::uint32_t>( v_count ) );
		std::uint32_t ready_head = 0;

		if constexpr ( Graph::has_reverse_edges )
		{
			for ( size_type i = 0; i < v_count; ++i )
			{
				const node_handle h = graph.node_at_index( i );
				const size_type deg = graph.in_degree( h );
				remaining_in[ i ] = deg;
				if ( deg == 0 )
				{
					ready.push_back( i );
				}
			}
		}
		else
		{
			for ( size_type i = 0; i < v_count; ++i )
			{
				for ( const node_handle nxt : graph.out_neighbors( graph.node_at_index( i ) ) )
				{
					++remaining_in[ graph.dense_index( nxt ) ];
				}
			}
			for ( size_type i = 0; i < v_count; ++i )
			{
				if ( remaining_in[ i ] == 0 )
				{
					ready.push_back( i );
				}
			}
		}

		while ( ready_head < ready.size() )
		{
			const size_type cur_idx = ready[ ready_head++ ];
			const node_handle cur = graph.node_at_index( cur_idx );

			for ( const node_handle nxt : graph.out_neighbors( cur ) )
			{
				const size_type nxt_idx = graph.dense_index( nxt );
				if ( --remaining_in[ nxt_idx ] == 0 )
				{
					ready.push_back( nxt_idx );
				}
			}
		}

		if ( ready.size() != v_count )
		{
			return unexpected( graph_error::cycle_detected );
		}

		for ( const size_type idx : ready )
		{
			*out++ = graph.node_at_index( idx );
		}
		return out;
	}

	/// @brief Result returned by @ref critical_path.
	/// @tparam Out Output iterator type written to.
	/// @tparam Weight Arithmetic weight type accumulated along the critical path.
	template <typename Out, typename Weight>
	struct critical_path_result
	{
		/// @brief Total accumulated weight along the critical path.
		Weight total_weight{};

		/// @brief Past-the-end output iterator after writing the critical path nodes from root to sink.
		Out out;
	};

	/// @brief Computes the critical (maximum-weight) path through a DAG using node weights from @p node_weight_fn and
	/// writes the path to @p path_out.
	/// @details Runs in @c O(V + E) in a single pass over @c dag.topological_order(). Optionally fills caller-provided
	/// @p earliest_finish_out (indexed by @c dag.dense_index(node)) without allocating.
	/// @tparam Graph Directed acyclic graph specialization.
	/// @tparam NodeWeightFn Callable invoked with @c node_handle returning a non-negative arithmetic weight.
	/// @tparam Out Output iterator accepting @c node_handle values.
	/// @param dag Directed acyclic graph.
	/// @param node_weight_fn Function returning the execution weight/cost of each node.
	/// @param path_out Output iterator receiving the critical path from root to sink.
	/// @param earliest_finish_out Optional caller-owned span of size @c >= dag.node_count() to receive per-node
	/// earliest finish weights.
	/// @return @ref critical_path_result containing the total weight and past-the-end output iterator.
	template <dag_graph_container Graph, typename NodeWeightFn, std::output_iterator<typename Graph::node_handle> Out>
		requires(
			std::invocable<NodeWeightFn&, typename Graph::node_handle>
			&& std::is_arithmetic_v<
				std::remove_cvref_t<std::invoke_result_t<NodeWeightFn&, typename Graph::node_handle>>>
		)
	[[nodiscard]] auto critical_path(
		const Graph& dag,
		NodeWeightFn&& node_weight_fn,
		Out path_out,
		const mclo::span<std::remove_cvref_t<std::invoke_result_t<NodeWeightFn&, typename Graph::node_handle>>>
			earliest_finish_out = {}
	)
	{
		using node_handle = typename Graph::node_handle;
		using size_type = typename Graph::size_type;
		using weight_type = std::remove_cvref_t<std::invoke_result_t<NodeWeightFn&, node_handle>>;

		const size_type v_count = dag.node_count();
		if ( v_count == 0 )
		{
			return critical_path_result<Out, weight_type>{ weight_type{}, std::move( path_out ) };
		}

		mclo::small_vector<weight_type, 64> internal_finish;
		mclo::span<weight_type> earliest_finish = earliest_finish_out;
		if ( earliest_finish.empty() )
		{
			internal_finish.assign( static_cast<std::uint32_t>( v_count ), weight_type{} );
			earliest_finish = mclo::span<weight_type>( internal_finish.data(), internal_finish.size() );
		}
		else
		{
			MCLO_ASSERT(
				earliest_finish.size() >= v_count,
				"earliest_finish_out span smaller than node_count()",
				earliest_finish.size(),
				v_count
			);
			std::fill_n( earliest_finish.begin(), v_count, weight_type{} );
		}

		constexpr size_type no_pred = std::numeric_limits<size_type>::max();
		mclo::small_vector<size_type, 64> predecessor( static_cast<std::uint32_t>( v_count ), no_pred );
		mclo::small_vector<weight_type, 64> best_pred_finish( static_cast<std::uint32_t>( v_count ), weight_type{} );

		size_type best_end = 0;
		weight_type total_weight{};
		bool has_best = false;

		// Forward topological DP: works identically even on forward-only static DAGs without reverse edges.
		for ( const node_handle u : dag.topological_order() )
		{
			const size_type u_idx = dag.dense_index( u );
			const weight_type w = std::invoke( node_weight_fn, u );
			MCLO_ASSERT( w >= weight_type{}, "Node weight must be non-negative" );

			const weight_type finish = best_pred_finish[ u_idx ] + w;
			earliest_finish[ u_idx ] = finish;

			if ( !has_best || finish > total_weight )
			{
				has_best = true;
				total_weight = finish;
				best_end = u_idx;
			}

			for ( const node_handle v : dag.out_neighbors( u ) )
			{
				const size_type v_idx = dag.dense_index( v );
				if ( predecessor[ v_idx ] == no_pred || finish > best_pred_finish[ v_idx ] )
				{
					best_pred_finish[ v_idx ] = finish;
					predecessor[ v_idx ] = u_idx;
				}
			}
		}

		mclo::small_vector<node_handle, 64> reversed_path;
		for ( size_type cur = best_end; cur != no_pred; cur = predecessor[ cur ] )
		{
			reversed_path.push_back( dag.node_at_index( cur ) );
		}
		for ( std::uint32_t i = reversed_path.size(); i-- > 0; )
		{
			*path_out++ = reversed_path[ i ];
		}
		return critical_path_result<Out, weight_type>{ total_weight, std::move( path_out ) };
	}

	/// @brief Computes the critical path through a DAG whose @c node_data_type is arithmetic and writes it to
	/// @p path_out.
	/// @param dag Directed acyclic graph with arithmetic node weights.
	/// @param path_out Output iterator receiving the critical path from root to sink.
	/// @param earliest_finish_out Optional caller-owned span of size @c >= dag.node_count() to receive per-node
	/// earliest finish weights.
	/// @return @ref critical_path_result using @c dag[node] as each node's weight.
	template <dag_graph_container Graph, std::output_iterator<typename Graph::node_handle> Out>
		requires( Graph::has_node_data && std::is_arithmetic_v<typename Graph::node_data_type> )
	[[nodiscard]] auto critical_path(
		const Graph& dag, Out path_out, const mclo::span<typename Graph::node_data_type> earliest_finish_out = {}
	)
	{
		return critical_path(
			dag,
			[ &dag ]( const typename Graph::node_handle node ) noexcept { return dag[ node ]; },
			std::move( path_out ),
			earliest_finish_out
		);
	}

	/// @brief Removes all transitively redundant edges from @p dag in-place.
	/// @details An edge @c u -> v is transitively redundant if there exists an indirect path of length @c >= 2 from
	/// @c u to @c v. Removing redundant edges preserves exact reachability while minimizing dependency edges (e.g.,
	/// redundant barriers in a render graph). Uses bitset reachability propagation in reverse topological order.
	/// @param dag Directed acyclic graph to reduce in-place.
	/// @return Number of redundant edges removed.
	template <mutable_dag_graph_container Graph>
	typename Graph::size_type transitive_reduction( Graph& dag )
	{
		using node_handle = typename Graph::node_handle;
		using edge_handle = typename Graph::edge_handle;
		using size_type = typename Graph::size_type;

		const size_type v_count = dag.node_count();
		if ( v_count <= 2 || dag.edge_count() <= 1 )
		{
			return 0;
		}

		mclo::small_vector<node_handle, 64> ordered_nodes;
		ordered_nodes.reserve( static_cast<std::uint32_t>( v_count ) );
		for ( const node_handle node : dag.topological_order() )
		{
			ordered_nodes.push_back( node );
		}

		// reach[u] contains every strict descendant reachable from u via paths of length >= 1.
		mclo::small_vector<detail::small_graph_bitset, 64> reach(
			static_cast<std::uint32_t>( v_count ), detail::small_graph_bitset( v_count )
		);
		for ( std::uint32_t i = ordered_nodes.size(); i-- > 0; )
		{
			const node_handle u = ordered_nodes[ i ];
			const size_type u_idx = dag.dense_index( u );
			for ( const node_handle v : dag.out_neighbors( u ) )
			{
				const size_type v_idx = dag.dense_index( v );
				reach[ u_idx ].set( v_idx );
				reach[ u_idx ] |= reach[ v_idx ];
			}
		}

		mclo::small_vector<edge_handle, 64> redundant;
		detail::small_graph_bitset indirect( v_count );

		for ( const node_handle u : ordered_nodes )
		{
			indirect.reset();
			for ( const node_handle w : dag.out_neighbors( u ) )
			{
				indirect |= reach[ dag.dense_index( w ) ];
			}

			for ( const edge_handle e : dag.out_edges( u ) )
			{
				const size_type v_idx = dag.dense_index( dag.target( e ) );
				if ( indirect.test( v_idx ) )
				{
					redundant.push_back( e );
				}
			}
		}

		size_type removed = 0;
		for ( const edge_handle e : redundant )
		{
			if ( dag.remove_edge( e ) )
			{
				++removed;
			}
		}
		return removed;
	}

	/// @brief Finds an unweighted shortest path (minimum edge count) from @p from to @p to via BFS and writes it to
	/// @p out.
	/// @tparam Graph Graph container specialization.
	/// @tparam Out Output iterator accepting @c node_handle values.
	/// @param graph Graph to search.
	/// @param from Starting node handle.
	/// @param to Target node handle.
	/// @param out Output iterator receiving the path from @p from to @p to inclusive.
	/// @return Past-the-end output iterator (equal to @p out if unreachable or invalid).
	template <graph_container Graph, std::output_iterator<typename Graph::node_handle> Out>
	[[nodiscard]] Out shortest_path(
		const Graph& graph, const typename Graph::node_handle from, const typename Graph::node_handle to, Out out
	)
	{
		using node_handle = typename Graph::node_handle;
		using size_type = typename Graph::size_type;

		if ( !graph.is_valid( from ) || !graph.is_valid( to ) )
		{
			return out;
		}
		if ( from == to )
		{
			*out++ = from;
			return out;
		}

		const size_type v_count = graph.node_count();
		constexpr size_type no_pred = std::numeric_limits<size_type>::max();
		const size_type start_idx = graph.dense_index( from );
		const size_type goal_idx = graph.dense_index( to );

		detail::small_graph_bitset visited( v_count );
		mclo::small_vector<size_type, 64> predecessor( static_cast<std::uint32_t>( v_count ), no_pred );
		mclo::small_vector<size_type, 64> queue;
		std::uint32_t head = 0;

		visited.set( start_idx );
		queue.push_back( start_idx );

		bool found = false;
		while ( head < queue.size() && !found )
		{
			const size_type cur_idx = queue[ head++ ];
			const node_handle cur = graph.node_at_index( cur_idx );

			for ( const node_handle nxt : detail::forward_neighbors( graph, cur ) )
			{
				const size_type nxt_idx = graph.dense_index( nxt );
				if ( !visited.test_set( nxt_idx ) )
				{
					predecessor[ nxt_idx ] = cur_idx;
					if ( nxt_idx == goal_idx )
					{
						found = true;
						break;
					}
					queue.push_back( nxt_idx );
				}
			}
		}

		if ( !found )
		{
			return out;
		}

		mclo::small_vector<node_handle, 64> reversed_path;
		for ( size_type cur = goal_idx; cur != no_pred; cur = predecessor[ cur ] )
		{
			reversed_path.push_back( graph.node_at_index( cur ) );
		}
		for ( std::uint32_t i = reversed_path.size(); i-- > 0; )
		{
			*out++ = reversed_path[ i ];
		}
		return out;
	}

	/// @brief Non-owning query view over caller-supplied buffers populated by @ref shortest_path_dijkstra.
	/// @details Holds no heap allocations; the caller owns and may reuse the @p distances and @p predecessors spans.
	/// @tparam Graph Graph container specialization.
	/// @tparam Weight Arithmetic edge weight type.
	template <graph_container Graph, typename Weight>
	class dijkstra_view
	{
	public:
		using node_handle = typename Graph::node_handle;
		using size_type = typename Graph::size_type;
		using weight_type = Weight;

		static constexpr size_type no_predecessor = std::numeric_limits<size_type>::max();

		constexpr dijkstra_view(
			const Graph& graph,
			const node_handle source,
			const size_type source_index,
			const mclo::span<const weight_type> distances,
			const mclo::span<const size_type> predecessors
		) noexcept
			: m_graph( &graph )
			, m_source( source )
			, m_source_index( source_index )
			, m_distances( distances )
			, m_predecessors( predecessors )
		{
		}

		/// @brief Returns the source node handle from which shortest paths were computed.
		[[nodiscard]] constexpr node_handle source() const noexcept
		{
			return m_source;
		}

		/// @brief Returns @c true if @p target was reachable from the source.
		[[nodiscard]] bool is_reachable( const node_handle target ) const noexcept
		{
			if ( !m_graph->is_valid( target ) )
			{
				return false;
			}
			const size_type idx = m_graph->dense_index( target );
			return idx < m_predecessors.size() && ( idx == m_source_index || m_predecessors[ idx ] != no_predecessor );
		}

		/// @brief Returns the shortest-path distance to @p target, or @c std::nullopt if unreachable.
		[[nodiscard]] std::optional<weight_type> distance( const node_handle target ) const noexcept
		{
			if ( !is_reachable( target ) )
			{
				return std::nullopt;
			}
			return m_distances[ m_graph->dense_index( target ) ];
		}

		/// @brief Writes the shortest path from the source to @p target into @p out.
		/// @tparam Out Output iterator accepting @c node_handle values.
		/// @param target Destination node handle.
		/// @param out Output iterator receiving the path from source to @p target inclusive.
		/// @return Past-the-end output iterator (equal to @p out if @p target is unreachable).
		template <std::output_iterator<node_handle> Out>
		[[nodiscard]] Out write_path_to( const node_handle target, Out out ) const
		{
			if ( !is_reachable( target ) )
			{
				return out;
			}
			mclo::small_vector<node_handle, 64> reversed_path;
			for ( size_type cur = m_graph->dense_index( target ); cur != no_predecessor; cur = m_predecessors[ cur ] )
			{
				reversed_path.push_back( m_graph->node_at_index( cur ) );
			}
			for ( std::uint32_t i = reversed_path.size(); i-- > 0; )
			{
				*out++ = reversed_path[ i ];
			}
			return out;
		}

	private:
		const Graph* m_graph = nullptr;
		node_handle m_source{};
		size_type m_source_index = 0;
		mclo::span<const weight_type> m_distances;
		mclo::span<const size_type> m_predecessors;
	};

	/// @brief Computes single-source shortest paths using Dijkstra's algorithm into caller-supplied spans.
	/// @tparam Graph Graph container specialization.
	/// @tparam WeightFn Callable invoked with @c edge_handle returning a non-negative arithmetic weight.
	/// @param graph Graph to search.
	/// @param start Valid starting node handle.
	/// @param weight_fn Edge weight projection.
	/// @param distances Caller-owned buffer of size @c >= graph.node_count() to store distances.
	/// @param predecessors Caller-owned buffer of size @c >= graph.node_count() to store dense predecessor indices.
	/// @return Non-owning @ref dijkstra_view over @p distances and @p predecessors.
	/// @pre @c graph.is_valid(start) is @c true, spans have size @c >= graph.node_count(), and edge weights are
	/// non-negative.
	template <graph_container Graph, typename WeightFn>
		requires(
			std::invocable<WeightFn&, typename Graph::edge_handle>
			&& std::is_arithmetic_v<std::remove_cvref_t<std::invoke_result_t<WeightFn&, typename Graph::edge_handle>>>
		)
	[[nodiscard]] auto shortest_path_dijkstra(
		const Graph& graph,
		const typename Graph::node_handle start,
		WeightFn&& weight_fn,
		const mclo::span<std::remove_cvref_t<std::invoke_result_t<WeightFn&, typename Graph::edge_handle>>> distances,
		const mclo::span<typename Graph::size_type> predecessors
	)
	{
		using size_type = typename Graph::size_type;
		using weight_type = std::remove_cvref_t<std::invoke_result_t<WeightFn&, typename Graph::edge_handle>>;

		const size_type v_count = graph.node_count();
		MCLO_ASSERT(
			distances.size() >= v_count, "distances span smaller than node_count()", distances.size(), v_count
		);
		MCLO_ASSERT(
			predecessors.size() >= v_count, "predecessors span smaller than node_count()", predecessors.size(), v_count
		);

		const size_type start_idx = graph.dense_index( start );
		constexpr size_type no_pred = dijkstra_view<Graph, weight_type>::no_predecessor;

		std::fill_n( distances.begin(), v_count, std::numeric_limits<weight_type>::max() );
		std::fill_n( predecessors.begin(), v_count, no_pred );

		struct queue_entry
		{
			weight_type dist;
			size_type node_idx;

			[[nodiscard]] constexpr bool operator>( const queue_entry& other ) const noexcept
			{
				return dist > other.dist;
			}
		};

		std::priority_queue<queue_entry, mclo::small_vector<queue_entry, 64>, std::greater<queue_entry>> pq;
		distances[ start_idx ] = weight_type{};
		pq.push( queue_entry{ weight_type{}, start_idx } );

		while ( !pq.empty() )
		{
			const queue_entry top = pq.top();
			pq.pop();
			if ( top.dist > distances[ top.node_idx ] )
			{
				continue;
			}

			const auto cur_handle = graph.node_at_index( top.node_idx );
			for ( const auto edge : detail::forward_edges( graph, cur_handle ) )
			{
				const weight_type w = std::invoke( weight_fn, edge );
				MCLO_ASSERT( w >= weight_type{}, "Dijkstra edge weight must be non-negative" );

				const auto nxt_handle = graph.opposite( edge, cur_handle );
				const size_type nxt_idx = graph.dense_index( nxt_handle );
				const bool nxt_reached = nxt_idx == start_idx || predecessors[ nxt_idx ] != no_pred;
				const weight_type candidate = top.dist + w;
				if ( !nxt_reached || candidate < distances[ nxt_idx ] )
				{
					distances[ nxt_idx ] = candidate;
					predecessors[ nxt_idx ] = top.node_idx;
					pq.push( queue_entry{ candidate, nxt_idx } );
				}
			}
		}

		return dijkstra_view<Graph, weight_type>(
			graph,
			start,
			start_idx,
			mclo::span<const weight_type>( distances.data(), v_count ),
			mclo::span<const size_type>( predecessors.data(), v_count )
		);
	}

	/// @brief Computes single-source shortest paths using Dijkstra's algorithm when @c edge_data_type is arithmetic.
	/// @param graph Graph whose edge payload is an arithmetic weight type.
	/// @param start Valid starting node handle.
	/// @param distances Caller-owned buffer of size @c >= graph.node_count() to store distances.
	/// @param predecessors Caller-owned buffer of size @c >= graph.node_count() to store dense predecessor indices.
	/// @return Non-owning @ref dijkstra_view using @c graph[edge] as each edge's weight.
	template <graph_container Graph>
		requires( Graph::has_edge_data && std::is_arithmetic_v<typename Graph::edge_data_type> )
	[[nodiscard]] auto shortest_path_dijkstra(
		const Graph& graph,
		const typename Graph::node_handle start,
		const mclo::span<typename Graph::edge_data_type> distances,
		const mclo::span<typename Graph::size_type> predecessors
	)
	{
		return shortest_path_dijkstra(
			graph,
			start,
			[ &graph ]( const typename Graph::edge_handle edge ) noexcept { return graph[ edge ]; },
			distances,
			predecessors
		);
	}

	/// @brief Result returned by @ref minimum_spanning_tree.
	/// @tparam Out Output iterator type written to.
	/// @tparam Weight Arithmetic weight type.
	template <typename Out, typename Weight>
	struct mst_result
	{
		/// @brief Sum of weights of the selected edges.
		Weight total_weight{};

		/// @brief Past-the-end output iterator after writing the selected MST edges.
		Out out;
	};

	/// @brief Computes a minimum spanning forest (or tree if connected) of an undirected graph using Kruskal's
	/// algorithm and writes selected edges to @p edge_out.
	/// @tparam Graph Undirected graph container specialization.
	/// @tparam WeightFn Callable invoked with @c edge_handle returning an arithmetic weight.
	/// @tparam Out Output iterator accepting @c edge_handle values.
	/// @param graph Undirected graph.
	/// @param weight_fn Edge weight projection.
	/// @param edge_out Output iterator receiving the chosen @c edge_handle values.
	/// @return @ref mst_result containing the total weight and past-the-end output iterator.
	template <
		undirected_graph_container Graph,
		typename WeightFn,
		std::output_iterator<typename Graph::edge_handle> Out>
		requires(
			std::invocable<WeightFn&, typename Graph::edge_handle>
			&& std::is_arithmetic_v<std::remove_cvref_t<std::invoke_result_t<WeightFn&, typename Graph::edge_handle>>>
		)
	[[nodiscard]] auto minimum_spanning_tree( const Graph& graph, WeightFn&& weight_fn, Out edge_out )
	{
		using edge_handle = typename Graph::edge_handle;
		using size_type = typename Graph::size_type;
		using weight_type = std::remove_cvref_t<std::invoke_result_t<WeightFn&, edge_handle>>;

		const size_type v_count = graph.node_count();
		const size_type e_count = graph.edge_count();
		if ( v_count <= 1 || e_count == 0 )
		{
			return mst_result<Out, weight_type>{ weight_type{}, std::move( edge_out ) };
		}

		struct weighted_edge
		{
			weight_type weight;
			size_type u;
			size_type v;
			edge_handle handle;
		};

		mclo::small_vector<weighted_edge, 64> sorted_edges;
		sorted_edges.reserve( static_cast<std::uint32_t>( e_count ) );
		for ( const edge_handle e : graph.edges() )
		{
			const auto [ u_h, v_h ] = graph.endpoints( e );
			const size_type u = graph.dense_index( u_h );
			const size_type v = graph.dense_index( v_h );
			if ( u != v )
			{
				sorted_edges.push_back( weighted_edge{ std::invoke( weight_fn, e ), u, v, e } );
			}
		}

		std::sort( sorted_edges.begin(), sorted_edges.end(), []( const weighted_edge& a, const weighted_edge& b ) {
			return a.weight < b.weight;
		} );

		// Disjoint-set union with path halving and union by rank
		mclo::small_vector<size_type, 64> parent( static_cast<std::uint32_t>( v_count ) );
		std::iota( parent.begin(), parent.end(), size_type{ 0 } );
		mclo::small_vector<std::uint8_t, 64> rank( static_cast<std::uint32_t>( v_count ), 0 );

		const auto find_root = [ &parent ]( size_type x ) noexcept {
			while ( parent[ x ] != x )
			{
				parent[ x ] = parent[ parent[ x ] ];
				x = parent[ x ];
			}
			return x;
		};

		weight_type total_weight{};
		size_type selected = 0;
		for ( const weighted_edge& item : sorted_edges )
		{
			size_type ru = find_root( item.u );
			size_type rv = find_root( item.v );
			if ( ru == rv )
			{
				continue;
			}
			if ( rank[ ru ] < rank[ rv ] )
			{
				std::swap( ru, rv );
			}
			parent[ rv ] = ru;
			if ( rank[ ru ] == rank[ rv ] )
			{
				++rank[ ru ];
			}

			*edge_out++ = item.handle;
			total_weight += item.weight;
			if ( ++selected == v_count - 1 )
			{
				break;
			}
		}

		return mst_result<Out, weight_type>{ total_weight, std::move( edge_out ) };
	}

	/// @brief Computes a minimum spanning forest of an undirected graph whose @c edge_data_type is arithmetic and
	/// writes selected edges to @p edge_out.
	/// @param graph Undirected graph with arithmetic edge weights.
	/// @param edge_out Output iterator receiving the chosen @c edge_handle values.
	/// @return @ref mst_result using @c graph[edge] as each edge's weight.
	template <undirected_graph_container Graph, std::output_iterator<typename Graph::edge_handle> Out>
		requires( Graph::has_edge_data && std::is_arithmetic_v<typename Graph::edge_data_type> )
	[[nodiscard]] auto minimum_spanning_tree( const Graph& graph, Out edge_out )
	{
		return minimum_spanning_tree(
			graph,
			[ &graph ]( const typename Graph::edge_handle edge ) noexcept { return graph[ edge ]; },
			std::move( edge_out )
		);
	}

	/// @brief Constructs a transposed copy of a directed or acyclic graph with every edge reversed (@c u -> v becomes
	/// @c v -> u).
	/// @details Preserves dense node ordering and copies node and edge payloads when present.
	/// @param graph Source directed or acyclic graph.
	/// @return New graph of the same type with all edges reversed.
	template <mutable_directed_graph_container Graph>
		requires(
			( !Graph::has_node_data || std::copy_constructible<typename Graph::node_data_type> )
			&& ( !Graph::has_edge_data || std::copy_constructible<typename Graph::edge_data_type> )
		)
	[[nodiscard]] Graph transpose( const Graph& graph )
	{
		using node_handle = typename Graph::node_handle;
		using size_type = typename Graph::size_type;

		Graph result( graph.get_allocator() );
		result.reserve( graph.node_count(), graph.edge_count() );

		mclo::small_vector<node_handle, 64> mapping;
		mapping.reserve( static_cast<std::uint32_t>( graph.node_count() ) );
		for ( size_type i = 0; i < graph.node_count(); ++i )
		{
			const node_handle old_node = graph.node_at_index( i );
			if constexpr ( Graph::has_node_data )
			{
				mapping.push_back( result.add_node( graph[ old_node ] ) );
			}
			else
			{
				mapping.push_back( result.add_node() );
			}
		}

		for ( const auto edge : graph.edges() )
		{
			const size_type src_idx = graph.dense_index( graph.source( edge ) );
			const size_type dst_idx = graph.dense_index( graph.target( edge ) );
			if constexpr ( Graph::has_edge_data )
			{
				( void )result.add_edge( mapping[ dst_idx ], mapping[ src_idx ], graph[ edge ] );
			}
			else
			{
				( void )result.add_edge( mapping[ dst_idx ], mapping[ src_idx ] );
			}
		}

		return result;
	}
}
