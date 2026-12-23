#pragma once

#include "mclo/container/graph/detail/storage.hpp"
#include "mclo/container/graph/ranges.hpp"
#include "mclo/container/graph/types.hpp"
#include "mclo/container/slot_map_handle.hpp"
#include "mclo/container/small_vector.hpp"
#include "mclo/container/span.hpp"
#include "mclo/debug/assert.hpp"
#include "mclo/platform/attributes.hpp"
#include "mclo/utility/expected.hpp"

#include <algorithm>
#include <climits>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <memory_resource>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

namespace mclo
{
	/// @brief Default traits configuration for @ref basic_graph.
	/// @details Provides sensible 32-bit generational handle defaults (24 index bits / 8 generation bits) and standard
	/// allocation. Custom traits may inherit from @c default_graph_traits and override individual fields.
	/// @tparam NodeData Payload type stored per node, or @c void to store no node data.
	/// @tparam EdgeData Payload type stored per edge, or @c void to store no edge data.
	/// @tparam Kind Topological kind of the graph.
	/// @tparam EdgePolicy Whether parallel edges and self-loops are permitted.
	/// @tparam Allocator Allocator type rebound internally for storage vectors.
	/// @tparam HandleTotalBits Total bit width of @c node_handle and @c edge_handle (at most 64).
	/// @tparam GenerationBits Number of handle bits reserved for generation checking.
	template <
		typename NodeData = void,
		typename EdgeData = void,
		graph_kind Kind = graph_kind::directed,
		graph_edge_policy EdgePolicy = graph_edge_policy::simple,
		typename Allocator = std::allocator<std::byte>,
		std::size_t HandleTotalBits = sizeof( std::uint32_t ) * CHAR_BIT,
		std::size_t GenerationBits = HandleTotalBits / 4>
	struct default_graph_traits
	{
		/// @brief Payload type stored per node (may be @c void).
		using node_data_type = NodeData;

		/// @brief Payload type stored per edge (may be @c void).
		using edge_data_type = EdgeData;

		/// @brief Allocator type supplied to the graph.
		using allocator_type = Allocator;

		/// @brief Topological kind of the graph.
		static constexpr graph_kind kind = Kind;

		/// @brief Edge multiplicity policy of the graph.
		static constexpr graph_edge_policy edge_policy = EdgePolicy;

		/// @brief Total bit width of node and edge handles.
		static constexpr std::size_t handle_total_bits = HandleTotalBits;

		/// @brief Number of generation bits in node and edge handles.
		static constexpr std::size_t generation_bits = GenerationBits;
	};

	/// @brief High-performance, type-safe graph container backed by dense SoA pools and index-linked adjacency lists.
	/// @details Stores node and edge topology metadata in flat contiguous arrays separate from optional node and edge
	/// payloads (Structure of Arrays), occupying zero payload bytes when @c node_data_type or @c edge_data_type is
	/// @c void. Active nodes and edges are packed densely at indices @c [0, count) for cache-friendly iteration and
	/// flat external property maps, while generational @ref slot_map_handle handles remain stable across insertions,
	/// removals, and @ref compact().
	///
	/// Edge insertion and removal are @c O(1) amortized (for @ref graph_kind::directed_acyclic, edge insertion uses
	/// Pearce-Kelly incremental topological ordering for @c O(1) fast-path validation and zero-allocation topological
	/// iteration). Calling @ref compact() groups edges by source node for CSR-like sequential traversal without
	/// invalidating any handles.
	/// @tparam Traits Traits type satisfying @ref graph_traits (defaults to @ref default_graph_traits).
	/// @see undirected_graph
	/// @see undirected_multigraph
	/// @see directed_graph
	/// @see directed_multigraph
	/// @see directed_acyclic_graph
	/// @see directed_acyclic_multigraph
	template <graph_traits Traits = default_graph_traits<>>
	class basic_graph
	{
	public:
		/// @brief Traits type configuring this graph.
		using traits_type = Traits;

		/// @brief Payload type stored per node (may be @c void).
		using node_data_type = typename Traits::node_data_type;

		/// @brief Payload type stored per edge (may be @c void).
		using edge_data_type = typename Traits::edge_data_type;

		/// @brief Allocator type supplied to the graph.
		using allocator_type = typename Traits::allocator_type;

		/// @brief Topological kind of this graph.
		static constexpr graph_kind kind = Traits::kind;

		/// @brief Edge multiplicity policy of this graph.
		static constexpr graph_edge_policy edge_policy = Traits::edge_policy;

		/// @brief @c true if edges are directed (@c directed or @c directed_acyclic).
		static constexpr bool is_directed = kind != graph_kind::undirected;

		/// @brief @c true if incoming edges (@c in_edges / @c in_neighbors) are available.
		static constexpr bool has_reverse_edges = is_directed;

		/// @brief @c true if the graph enforces acyclicity (@c directed_acyclic).
		static constexpr bool is_acyclic = kind == graph_kind::directed_acyclic;

		/// @brief @c true if parallel edges between the same endpoints are permitted.
		static constexpr bool allows_parallel_edges = edge_policy == graph_edge_policy::multigraph;

		/// @brief @c true if self-loops @c (u, u) are permitted.
		static constexpr bool allows_self_loops = !is_acyclic && edge_policy == graph_edge_policy::multigraph;

		/// @brief @c true if nodes store payload data (@c node_data_type is not @c void).
		static constexpr bool has_node_data = !std::is_void_v<node_data_type>;

		/// @brief @c true if edges store payload data (@c edge_data_type is not @c void).
		static constexpr bool has_edge_data = !std::is_void_v<edge_data_type>;

		/// @brief Generational type-safe handle identifying a node in this graph.
		using node_handle =
			slot_map_handle<detail::graph_node_tag<Traits>, Traits::handle_total_bits, Traits::generation_bits>;

		/// @brief Generational type-safe handle identifying an edge in this graph.
		using edge_handle =
			slot_map_handle<detail::graph_edge_tag<Traits>, Traits::handle_total_bits, Traits::generation_bits>;

		/// @brief Unsigned integer type used for dense indices, sizes, and degrees.
		using size_type = typename node_handle::representation_type;

		/// @brief Pair of endpoint node handles for an edge.
		struct edge_endpoints
		{
			/// @brief First endpoint (source for directed and acyclic graphs).
			node_handle first;

			/// @brief Second endpoint (target for directed and acyclic graphs).
			node_handle second;

			[[nodiscard]] constexpr bool operator==( const edge_endpoints& other ) const noexcept = default;
		};

		/// @brief Result returned by @ref emplace_node_and_get when @c node_data_type is non-@c void.
		using node_emplace_result = typename detail::graph_emplace_result_selector<node_data_type, node_handle>::type;

		/// @brief Result returned by @ref emplace_edge_and_get and @ref try_emplace_edge_and_get when
		/// @c edge_data_type is non-@c void.
		using edge_emplace_result = typename detail::graph_emplace_result_selector<edge_data_type, edge_handle>::type;

	private:
		template <typename Graph, bool IsNode>
		friend class graph_dense_handle_range;

		template <typename Graph, graph_adjacency_mode Mode>
		friend class graph_adjacency_range;

		template <typename Graph, bool FilterRoots>
		friend class graph_degree_zero_range;

		template <typename Graph>
		friend class graph_topological_order_range;

		using node_reference = std::add_lvalue_reference_t<node_data_type>;
		using const_node_reference =
			std::conditional_t<has_node_data, std::add_lvalue_reference_t<const node_data_type>, void>;
		using node_pointer = std::conditional_t<has_node_data, std::add_pointer_t<node_data_type>, void>;
		using const_node_pointer = std::conditional_t<has_node_data, std::add_pointer_t<const node_data_type>, void>;
		using node_span = mclo::span<std::conditional_t<has_node_data, node_data_type, std::byte>>;
		using const_node_span = mclo::span<const std::conditional_t<has_node_data, node_data_type, std::byte>>;

		using edge_reference = std::add_lvalue_reference_t<edge_data_type>;
		using const_edge_reference =
			std::conditional_t<has_edge_data, std::add_lvalue_reference_t<const edge_data_type>, void>;
		using edge_pointer = std::conditional_t<has_edge_data, std::add_pointer_t<edge_data_type>, void>;
		using const_edge_pointer = std::conditional_t<has_edge_data, std::add_pointer_t<const edge_data_type>, void>;
		using edge_span = mclo::span<std::conditional_t<has_edge_data, edge_data_type, std::byte>>;
		using const_edge_span = mclo::span<const std::conditional_t<has_edge_data, edge_data_type, std::byte>>;

		using index_type = size_type;
		static constexpr index_type invalid_index = std::numeric_limits<index_type>::max();
		static constexpr size_type max_handle_count = static_cast<size_type>( node_handle::max_index + 1 );

		template <typename T>
		using rebind_alloc_t = typename std::allocator_traits<allocator_type>::template rebind_alloc<T>;

		template <typename T>
		using rebind_vector_t = std::vector<T, rebind_alloc_t<T>>;

		using node_meta = std::conditional_t<
			is_directed,
			detail::directed_node_meta<index_type>,
			detail::undirected_node_meta<index_type>>;

		using edge_meta = std::conditional_t<
			is_directed,
			detail::directed_edge_meta<index_type>,
			detail::undirected_edge_meta<index_type>>;

		using node_pool_type = detail::graph_slot_pool<node_handle, allocator_type>;
		using edge_pool_type = detail::graph_slot_pool<edge_handle, allocator_type>;
		using node_storage_type = detail::graph_payload_storage<node_data_type, allocator_type>;
		using edge_storage_type = detail::graph_payload_storage<edge_data_type, allocator_type>;
		using topological_storage_type = detail::dag_topological_storage<index_type, allocator_type, is_acyclic>;

		using node_vector = rebind_vector_t<node_meta>;
		using edge_vector = rebind_vector_t<edge_meta>;
		using index_vector = rebind_vector_t<index_type>;
		using small_index_vector = mclo::small_vector<index_type, 64>;

	public:
		/// @brief Constructs an empty graph with a default-constructed allocator.
		basic_graph() noexcept( std::is_nothrow_default_constructible_v<allocator_type> )
			: basic_graph( allocator_type() )
		{
		}

		/// @brief Constructs an empty graph using @p alloc.
		/// @param alloc Allocator to use for all internal storage.
		explicit basic_graph( const allocator_type& alloc ) noexcept
			: m_nodes( rebind_alloc_t<node_meta>( alloc ) )
			, m_node_pool( alloc )
			, m_edges( rebind_alloc_t<edge_meta>( alloc ) )
			, m_edge_pool( alloc )
			, m_node_data( alloc )
			, m_edge_data( alloc )
			, m_topological_order( alloc )
		{
		}

		/// @brief Copy-constructs a graph.
		basic_graph( const basic_graph& other ) = default;

		/// @brief Allocator-extended copy constructor.
		/// @param other Graph to copy from.
		/// @param alloc Allocator to use for the new graph.
		basic_graph( const basic_graph& other, const allocator_type& alloc )
			: m_nodes( other.m_nodes, rebind_alloc_t<node_meta>( alloc ) )
			, m_node_pool( other.m_node_pool, alloc )
			, m_edges( other.m_edges, rebind_alloc_t<edge_meta>( alloc ) )
			, m_edge_pool( other.m_edge_pool, alloc )
			, m_node_data( other.m_node_data, alloc )
			, m_edge_data( other.m_edge_data, alloc )
			, m_topological_order( other.m_topological_order, alloc )
		{
		}

		/// @brief Move-constructs a graph.
		basic_graph( basic_graph&& other ) noexcept = default;

		/// @brief Allocator-extended move constructor.
		/// @param other Graph to move from.
		/// @param alloc Allocator to use for the new graph.
		basic_graph( basic_graph&& other, const allocator_type& alloc )
			: m_nodes( std::move( other.m_nodes ), rebind_alloc_t<node_meta>( alloc ) )
			, m_node_pool( std::move( other.m_node_pool ), alloc )
			, m_edges( std::move( other.m_edges ), rebind_alloc_t<edge_meta>( alloc ) )
			, m_edge_pool( std::move( other.m_edge_pool ), alloc )
			, m_node_data( std::move( other.m_node_data ), alloc )
			, m_edge_data( std::move( other.m_edge_data ), alloc )
			, m_topological_order( std::move( other.m_topological_order ), alloc )
		{
		}

		/// @brief Copy-assigns a graph.
		basic_graph& operator=( const basic_graph& other ) = default;

		/// @brief Move-assigns a graph.
		basic_graph& operator=( basic_graph&& other ) noexcept = default;

		/// @brief Returns the allocator associated with the graph.
		[[nodiscard]] allocator_type get_allocator() const noexcept
		{
			return allocator_type( m_nodes.get_allocator() );
		}

		// --- Counts & Capacity ---

		/// @brief Returns the number of active nodes in the graph.
		[[nodiscard]] size_type node_count() const noexcept
		{
			return static_cast<size_type>( m_nodes.size() );
		}

		/// @brief Returns the number of active edges in the graph.
		[[nodiscard]] size_type edge_count() const noexcept
		{
			return static_cast<size_type>( m_edges.size() );
		}

		/// @brief Returns the number of allocated node slots (always @c >= node_count()).
		[[nodiscard]] size_type node_slot_count() const noexcept
		{
			return m_node_pool.slot_count();
		}

		/// @brief Returns the number of allocated edge slots (always @c >= edge_count()).
		[[nodiscard]] size_type edge_slot_count() const noexcept
		{
			return m_edge_pool.slot_count();
		}

		/// @brief Returns the maximum number of nodes representable by @c node_handle.
		[[nodiscard]] size_type max_nodes() const noexcept
		{
			return static_cast<size_type>( std::min<std::size_t>( max_handle_count, m_nodes.max_size() ) );
		}

		/// @brief Returns the maximum number of edges representable by @c edge_handle.
		[[nodiscard]] size_type max_edges() const noexcept
		{
			return static_cast<size_type>( std::min<std::size_t>( max_handle_count, m_edges.max_size() ) );
		}

		/// @brief Returns @c true if the graph contains no nodes.
		[[nodiscard]] bool empty() const noexcept
		{
			return m_nodes.empty();
		}

		/// @brief Returns @c true if the graph contains at least one edge.
		[[nodiscard]] bool has_edges() const noexcept
		{
			return !m_edges.empty();
		}

		/// @brief Reserves storage capacity for at least @p count nodes.
		/// @param count Number of nodes to reserve space for.
		void reserve_nodes( const size_type count )
		{
			m_nodes.reserve( count );
			m_node_pool.reserve( count );
			if constexpr ( has_node_data )
			{
				m_node_data.data.reserve( count );
			}
			if constexpr ( is_acyclic )
			{
				m_topological_order.positions.reserve( count );
				m_topological_order.nodes.reserve( count );
			}
		}

		/// @brief Reserves storage capacity for at least @p count edges.
		/// @param count Number of edges to reserve space for.
		void reserve_edges( const size_type count )
		{
			m_edges.reserve( count );
			m_edge_pool.reserve( count );
			if constexpr ( has_edge_data )
			{
				m_edge_data.data.reserve( count );
			}
		}

		/// @brief Reserves storage capacity for at least @p nodes nodes and @p edges edges.
		/// @param nodes Number of nodes to reserve space for.
		/// @param edges Number of edges to reserve space for.
		void reserve( const size_type nodes, const size_type edges )
		{
			reserve_nodes( nodes );
			reserve_edges( edges );
		}

		/// @brief Removes all nodes and edges while incrementing slot generations so existing handles stay invalid.
		/// @details Retains allocated heap capacity so subsequent graph rebuilds avoid reallocations.
		/// @see reset
		void clear() noexcept
		{
			clear_edges();

			m_nodes.clear();
			if constexpr ( has_node_data )
			{
				m_node_data.data.clear();
			}
			if constexpr ( is_acyclic )
			{
				m_topological_order.positions.clear();
				m_topological_order.nodes.clear();
			}

			m_node_pool.clear();
		}

		/// @brief Removes all edges while keeping all nodes and incrementing edge slot generations.
		/// @details Retains allocated edge capacity.
		void clear_edges() noexcept
		{
			m_edges.clear();
			if constexpr ( has_edge_data )
			{
				m_edge_data.data.clear();
			}

			for ( node_meta& node : m_nodes )
			{
				if constexpr ( is_directed )
				{
					node.first_out = invalid_index;
					node.first_in = invalid_index;
					node.out_degree = 0;
					node.in_degree = 0;
				}
				else
				{
					node.first_edge = invalid_index;
					node.degree = 0;
				}
			}

			m_edge_pool.clear();
		}

		/// @brief Removes all nodes, edges, and slots, resetting generation counters while keeping buffer capacity.
		/// @details Ideal for per-frame rebuilds (such as render graphs) where no handles survive across frames.
		/// @warning Invalidates all existing handles by resetting generation counters; reusing old handles after
		/// @c reset() can collide with newly allocated nodes or edges.
		void reset() noexcept
		{
			m_nodes.clear();
			m_node_pool.reset();
			if constexpr ( has_node_data )
			{
				m_node_data.data.clear();
			}
			if constexpr ( is_acyclic )
			{
				m_topological_order.positions.clear();
				m_topological_order.nodes.clear();
			}

			m_edges.clear();
			m_edge_pool.reset();
			if constexpr ( has_edge_data )
			{
				m_edge_data.data.clear();
			}
		}

		/// @brief Reorders internal edge storage by source node for CSR-like sequential adjacency traversal and
		/// compacts DAG topological tombstones.
		/// @details Runs in @c O(V + E) time and preserves validity of every @c node_handle and @c edge_handle.
		void compact()
		{
			if constexpr ( is_acyclic )
			{
				compact_topological_order();
			}

			const size_type v_count = node_count();
			const size_type e_count = edge_count();
			if ( e_count <= 1 )
			{
				return;
			}

			const rebind_alloc_t<index_type> idx_alloc( get_allocator() );
			small_index_vector offsets( static_cast<std::uint32_t>( v_count ) + 1, 0 );
			for ( size_type i = 0; i < e_count; ++i )
			{
				++offsets[ static_cast<std::uint32_t>( compact_sort_key( m_edges[ i ] ) ) + 1 ];
			}
			for ( size_type i = 1; i <= v_count; ++i )
			{
				offsets[ i ] += offsets[ i - 1 ];
			}

			edge_vector new_edges( e_count, edge_meta{}, m_edges.get_allocator() );
			index_vector new_dense_to_slot( e_count, 0, idx_alloc );
			edge_storage_type new_edge_data( get_allocator() );
			if constexpr ( has_edge_data )
			{
				new_edge_data.data.reserve( e_count );
				small_index_vector old_for_new( static_cast<std::uint32_t>( e_count ), 0 );
				for ( size_type old_idx = 0; old_idx < e_count; ++old_idx )
				{
					const index_type new_idx = offsets[ compact_sort_key( m_edges[ old_idx ] ) ]++;
					old_for_new[ new_idx ] = old_idx;
					new_edges[ new_idx ] = m_edges[ old_idx ];
					new_dense_to_slot[ new_idx ] = m_edge_pool.dense_to_slot[ old_idx ];
				}
				for ( size_type new_idx = 0; new_idx < e_count; ++new_idx )
				{
					new_edge_data.data.push_back( std::move_if_noexcept( m_edge_data.data[ old_for_new[ new_idx ] ] ) );
				}
			}
			else
			{
				for ( size_type old_idx = 0; old_idx < e_count; ++old_idx )
				{
					const index_type new_idx = offsets[ compact_sort_key( m_edges[ old_idx ] ) ]++;
					new_edges[ new_idx ] = m_edges[ old_idx ];
					new_dense_to_slot[ new_idx ] = m_edge_pool.dense_to_slot[ old_idx ];
				}
			}

			m_edges.swap( new_edges );
			m_edge_pool.dense_to_slot.swap( new_dense_to_slot );
			if constexpr ( has_edge_data )
			{
				m_edge_data.swap( new_edge_data );
			}

			for ( size_type new_idx = 0; new_idx < e_count; ++new_idx )
			{
				m_edge_pool.slots[ m_edge_pool.dense_to_slot[ new_idx ] ].index = new_idx;
			}

			for ( node_meta& node : m_nodes )
			{
				if constexpr ( is_directed )
				{
					node.first_out = invalid_index;
					node.first_in = invalid_index;
					node.out_degree = 0;
					node.in_degree = 0;
				}
				else
				{
					node.first_edge = invalid_index;
					node.degree = 0;
				}
			}

			for ( size_type i = e_count; i-- > 0; )
			{
				edge_meta& edge = m_edges[ i ];
				if constexpr ( is_directed )
				{
					edge.next_out = invalid_index;
					edge.prev_out = invalid_index;
					edge.next_in = invalid_index;
					edge.prev_in = invalid_index;
					link_directed_edge( i, edge.source, edge.target );
				}
				else
				{
					edge.next_u = invalid_index;
					edge.prev_u = invalid_index;
					edge.next_v = invalid_index;
					edge.prev_v = invalid_index;
					link_undirected_edge( i, edge.u, edge.v );
				}
			}
		}

		// --- Handle Validation & Dense Indexing ---

		/// @brief Checks whether @p node refers to a live node in this graph.
		/// @param node Node handle to validate.
		/// @return @c true if @p node is valid, @c false otherwise.
		[[nodiscard]] bool is_valid( const node_handle node ) const noexcept
		{
			return m_node_pool.valid_index( node ) != node_count();
		}

		/// @brief Checks whether @p edge refers to a live edge in this graph.
		/// @param edge Edge handle to validate.
		/// @return @c true if @p edge is valid, @c false otherwise.
		[[nodiscard]] bool is_valid( const edge_handle edge ) const noexcept
		{
			return m_edge_pool.valid_index( edge ) != edge_count();
		}

		/// @brief Returns the dense index in @c [0, node_count()) for a valid @p node handle.
		/// @details Useful for indexing flat external arrays or @ref dynamic_bitset scratch buffers without hash maps.
		/// @param node Valid node handle.
		/// @return Dense index of @p node.
		/// @pre @c is_valid(node) is @c true.
		[[nodiscard]] size_type dense_index( const node_handle node ) const noexcept
		{
			const size_type idx = m_node_pool.valid_index( node );
			MCLO_ASSERT( idx < node_count(), "Invalid node handle" );
			return idx;
		}

		/// @brief Returns the dense index in @c [0, edge_count()) for a valid @p edge handle.
		/// @param edge Valid edge handle.
		/// @return Dense index of @p edge.
		/// @pre @c is_valid(edge) is @c true.
		[[nodiscard]] size_type dense_index( const edge_handle edge ) const noexcept
		{
			const size_type idx = m_edge_pool.valid_index( edge );
			MCLO_ASSERT( idx < edge_count(), "Invalid edge handle" );
			return idx;
		}

		/// @brief Returns the @c node_handle corresponding to dense index @p index.
		/// @param index Dense node index in @c [0, node_count()).
		/// @return Handle for the node at @p index.
		/// @pre @c index < node_count().
		[[nodiscard]] node_handle node_at_index( const size_type index ) const noexcept
		{
			MCLO_ASSERT( index < node_count(), "Node dense index out of range", index, node_count() );
			return m_node_pool.handle_for_dense( index );
		}

		/// @brief Returns the @c edge_handle corresponding to dense index @p index.
		/// @param index Dense edge index in @c [0, edge_count()).
		/// @return Handle for the edge at @p index.
		/// @pre @c index < edge_count().
		[[nodiscard]] edge_handle edge_at_index( const size_type index ) const noexcept
		{
			MCLO_ASSERT( index < edge_count(), "Edge dense index out of range", index, edge_count() );
			return m_edge_pool.handle_for_dense( index );
		}

		/// @brief Returns the current topological rank of @p node in a DAG.
		/// @details For every edge @c u -> v, @c topological_rank(u) < topological_rank(v). If
		/// @c topological_rank(a) >= topological_rank(b), @c a cannot reach @c b.
		/// @param node Valid node handle.
		/// @return Monotonic topological rank of @p node.
		/// @pre @c is_valid(node) is @c true.
		[[nodiscard]] size_type topological_rank( const node_handle node ) const noexcept
			requires is_acyclic
		{
			return m_topological_order.positions[ dense_index( node ) ];
		}

		// --- Node Mutation ---

		/// @brief Adds a node (with no payload if @c node_data_type is @c void, or default-constructed otherwise).
		/// @return Handle to the newly added node.
		/// @throws std::length_error If @c node_count() == max_nodes().
		[[nodiscard]] node_handle add_node()
			requires( !has_node_data || std::default_initializable<node_data_type> )
		{
			if constexpr ( has_node_data )
			{
				return emplace_node();
			}
			else
			{
				return emplace_node_impl();
			}
		}

		/// @brief Adds a node by copying @p value.
		/// @param value Node payload to copy.
		/// @return Handle to the newly added node.
		template <typename U = node_data_type>
			requires( has_node_data && std::same_as<U, node_data_type> && std::copy_constructible<U> )
		[[nodiscard]] node_handle add_node( const U& value )
		{
			return emplace_node( value );
		}

		/// @brief Adds a node by moving @p value.
		/// @param value Node payload to move.
		/// @return Handle to the newly added node.
		template <typename U = node_data_type>
			requires( has_node_data && std::same_as<U, node_data_type> && std::move_constructible<U> )
		[[nodiscard]] node_handle add_node( U&& value )
		{
			return emplace_node( std::move( value ) );
		}

		/// @brief Constructs a node payload in-place from @p args.
		/// @tparam Args Constructor argument types for @c node_data_type.
		/// @param args Arguments forwarded to @c node_data_type's constructor.
		/// @return Handle to the newly added node.
		/// @throws std::length_error If @c node_count() == max_nodes().
		template <typename... Args>
			requires( has_node_data && std::constructible_from<node_data_type, Args...> )
		[[nodiscard]] node_handle emplace_node( Args&&... args )
		{
			return emplace_node_and_get( std::forward<Args>( args )... ).handle;
		}

		/// @brief Constructs a node payload in-place and returns both a reference to it and its handle.
		/// @tparam Args Constructor argument types for @c node_data_type.
		/// @param args Arguments forwarded to @c node_data_type's constructor.
		/// @return @ref node_emplace_result containing a reference to the payload and the node handle.
		/// @throws std::length_error If @c node_count() == max_nodes().
		/// @note The returned reference may be invalidated by subsequent node insertions, removals, or @ref compact();
		/// the returned @c node_handle remains valid until the node is removed or cleared.
		template <typename... Args>
			requires( has_node_data && std::constructible_from<node_data_type, Args...> )
		[[nodiscard]] node_emplace_result emplace_node_and_get( Args&&... args )
		{
			const node_handle handle = emplace_node_impl( std::forward<Args>( args )... );
			return node_emplace_result{ m_node_data.data.back(), handle };
		}

		/// @brief Removes @p node and all edges incident to it.
		/// @param node Handle of the node to remove.
		/// @return @c true if @p node was valid and removed, @c false if @p node was invalid.
		bool remove_node(
			const node_handle node
		) noexcept( !has_node_data || std::is_nothrow_move_assignable_v<node_data_type> )
		{
			const size_type idx = m_node_pool.valid_index( node );
			if ( idx == node_count() ) [[unlikely]]
			{
				return false;
			}
			remove_node_at( idx );
			return true;
		}

		/// @brief Removes all edges incident to @p node without removing the node itself.
		/// @param node Handle of the node whose incident edges should be removed.
		/// @return Number of edges removed, or @c 0 if @p node is invalid.
		size_type clear_edges(
			const node_handle node
		) noexcept( !has_edge_data || std::is_nothrow_move_assignable_v<edge_data_type> )
		{
			const size_type idx = m_node_pool.valid_index( node );
			if ( idx == node_count() ) [[unlikely]]
			{
				return 0;
			}
			return clear_edges_at( idx );
		}

		// --- Edge Mutation (Checked: mclo::expected) ---

		/// @brief Attempts to add an edge between @p from and @p to, returning an error if any constraint fails.
		/// @param from Source (or first) node handle.
		/// @param to Target (or second) node handle.
		/// @return The new @c edge_handle on success, or a @ref graph_error describing why insertion failed.
		[[nodiscard]] expected<edge_handle, graph_error> try_add_edge( const node_handle from, const node_handle to )
			requires( !has_edge_data || std::default_initializable<edge_data_type> )
		{
			if constexpr ( has_edge_data )
			{
				return try_emplace_edge( from, to );
			}
			else
			{
				return try_emplace_edge_impl( from, to );
			}
		}

		/// @brief Attempts to add an edge with copied payload @p value.
		/// @param from Source (or first) node handle.
		/// @param to Target (or second) node handle.
		/// @param value Edge payload to copy.
		/// @return The new @c edge_handle on success, or a @ref graph_error on failure.
		template <typename U = edge_data_type>
			requires( has_edge_data && std::same_as<U, edge_data_type> && std::copy_constructible<U> )
		[[nodiscard]] expected<edge_handle, graph_error> try_add_edge(
			const node_handle from, const node_handle to, const U& value
		)
		{
			return try_emplace_edge( from, to, value );
		}

		/// @brief Attempts to add an edge with moved payload @p value.
		/// @param from Source (or first) node handle.
		/// @param to Target (or second) node handle.
		/// @param value Edge payload to move.
		/// @return The new @c edge_handle on success, or a @ref graph_error on failure.
		template <typename U = edge_data_type>
			requires( has_edge_data && std::same_as<U, edge_data_type> && std::move_constructible<U> )
		[[nodiscard]] expected<edge_handle, graph_error> try_add_edge(
			const node_handle from, const node_handle to, U&& value
		)
		{
			return try_emplace_edge( from, to, std::move( value ) );
		}

		/// @brief Attempts to construct an edge payload in-place between @p from and @p to.
		/// @tparam Args Constructor argument types for @c edge_data_type.
		/// @param from Source (or first) node handle.
		/// @param to Target (or second) node handle.
		/// @param args Arguments forwarded to @c edge_data_type's constructor.
		/// @return The new @c edge_handle on success, or a @ref graph_error on failure.
		template <typename... Args>
			requires( has_edge_data && std::constructible_from<edge_data_type, Args...> )
		[[nodiscard]] expected<edge_handle, graph_error> try_emplace_edge(
			const node_handle from, const node_handle to, Args&&... args
		)
		{
			return try_emplace_edge_impl( from, to, std::forward<Args>( args )... );
		}

		/// @brief Attempts to construct an edge payload in-place and return both its payload reference and handle.
		/// @tparam Args Constructor argument types for @c edge_data_type.
		/// @param from Source (or first) node handle.
		/// @param to Target (or second) node handle.
		/// @param args Arguments forwarded to @c edge_data_type's constructor.
		/// @return @ref edge_emplace_result on success, or a @ref graph_error on failure.
		/// @note The returned reference may be invalidated by subsequent edge insertions, removals, or @ref compact();
		/// the returned @c edge_handle remains valid until the edge is removed or cleared.
		template <typename... Args>
			requires( has_edge_data && std::constructible_from<edge_data_type, Args...> )
		[[nodiscard]] expected<edge_emplace_result, graph_error> try_emplace_edge_and_get(
			const node_handle from, const node_handle to, Args&&... args
		)
		{
			auto result = try_emplace_edge_impl( from, to, std::forward<Args>( args )... );
			if ( !result )
			{
				return unexpected( result.error() );
			}
			return edge_emplace_result{ m_edge_data.data.back(), *result };
		}

		// --- Edge Mutation (Asserting) ---

		/// @brief Adds an edge between @p from and @p to, asserting that all graph constraints hold.
		/// @param from Source (or first) node handle.
		/// @param to Target (or second) node handle.
		/// @return Handle to the newly added edge.
		/// @pre @p from and @p to are valid, and adding the edge obeys edge policy and acyclicity rules.
		[[nodiscard]] edge_handle add_edge( const node_handle from, const node_handle to )
			requires( !has_edge_data || std::default_initializable<edge_data_type> )
		{
			auto result = try_add_edge( from, to );
			MCLO_ASSERT( result.has_value(), "Failed to add edge", result.error() );
			return *result;
		}

		/// @brief Adds an edge with copied payload @p value, asserting that all graph constraints hold.
		/// @param from Source (or first) node handle.
		/// @param to Target (or second) node handle.
		/// @param value Edge payload to copy.
		/// @return Handle to the newly added edge.
		template <typename U = edge_data_type>
			requires( has_edge_data && std::same_as<U, edge_data_type> && std::copy_constructible<U> )
		[[nodiscard]] edge_handle add_edge( const node_handle from, const node_handle to, const U& value )
		{
			return emplace_edge( from, to, value );
		}

		/// @brief Adds an edge with moved payload @p value, asserting that all graph constraints hold.
		/// @param from Source (or first) node handle.
		/// @param to Target (or second) node handle.
		/// @param value Edge payload to move.
		/// @return Handle to the newly added edge.
		template <typename U = edge_data_type>
			requires( has_edge_data && std::same_as<U, edge_data_type> && std::move_constructible<U> )
		[[nodiscard]] edge_handle add_edge( const node_handle from, const node_handle to, U&& value )
		{
			return emplace_edge( from, to, std::move( value ) );
		}

		/// @brief Constructs an edge payload in-place between @p from and @p to, asserting that constraints hold.
		/// @tparam Args Constructor argument types for @c edge_data_type.
		/// @param from Source (or first) node handle.
		/// @param to Target (or second) node handle.
		/// @param args Arguments forwarded to @c edge_data_type's constructor.
		/// @return Handle to the newly added edge.
		template <typename... Args>
			requires( has_edge_data && std::constructible_from<edge_data_type, Args...> )
		[[nodiscard]] edge_handle emplace_edge( const node_handle from, const node_handle to, Args&&... args )
		{
			auto result = try_emplace_edge( from, to, std::forward<Args>( args )... );
			MCLO_ASSERT( result.has_value(), "Failed to emplace edge", result.error() );
			return *result;
		}

		/// @brief Constructs an edge payload in-place and returns both its payload reference and handle.
		/// @tparam Args Constructor argument types for @c edge_data_type.
		/// @param from Source (or first) node handle.
		/// @param to Target (or second) node handle.
		/// @param args Arguments forwarded to @c edge_data_type's constructor.
		/// @return @ref edge_emplace_result containing a reference to the payload and the edge handle.
		template <typename... Args>
			requires( has_edge_data && std::constructible_from<edge_data_type, Args...> )
		[[nodiscard]] edge_emplace_result emplace_edge_and_get(
			const node_handle from, const node_handle to, Args&&... args
		)
		{
			auto result = try_emplace_edge_and_get( from, to, std::forward<Args>( args )... );
			MCLO_ASSERT( result.has_value(), "Failed to emplace edge", result.error() );
			return *result;
		}

		/// @brief Checks without mutating the graph whether adding @c from -> to would create a cycle.
		/// @param from Candidate source node handle.
		/// @param to Candidate target node handle.
		/// @return @c true if @p from == @p to or @p from is reachable from @p to; @c false otherwise (including if
		/// either handle is invalid).
		[[nodiscard]] bool would_create_cycle( const node_handle from, const node_handle to ) const
			requires is_acyclic
		{
			const size_type from_idx = m_node_pool.valid_index( from );
			const size_type to_idx = m_node_pool.valid_index( to );
			if ( from_idx == node_count() || to_idx == node_count() )
			{
				return false;
			}
			if ( from_idx == to_idx )
			{
				return true;
			}
			const index_type upper_bound = m_topological_order.positions[ from_idx ];
			const index_type lower_bound = m_topological_order.positions[ to_idx ];
			if ( upper_bound < lower_bound )
			{
				return false;
			}
			return dag_can_reach_bounded( to_idx, from_idx, upper_bound );
		}

		/// @brief Removes @p edge from the graph in @c O(1) time.
		/// @param edge Handle of the edge to remove.
		/// @return @c true if @p edge was valid and removed, @c false otherwise.
		bool remove_edge(
			const edge_handle edge
		) noexcept( !has_edge_data || std::is_nothrow_move_assignable_v<edge_data_type> )
		{
			const size_type idx = m_edge_pool.valid_index( edge );
			if ( idx == edge_count() ) [[unlikely]]
			{
				return false;
			}
			remove_edge_at( idx );
			return true;
		}

		/// @brief Removes all edges connecting @p from and @p to.
		/// @param from Source (or first) node handle.
		/// @param to Target (or second) node handle.
		/// @return Number of edges removed.
		size_type remove_edges(
			const node_handle from, const node_handle to
		) noexcept( !has_edge_data || std::is_nothrow_move_assignable_v<edge_data_type> )
		{
			const size_type u = m_node_pool.valid_index( from );
			const size_type v = m_node_pool.valid_index( to );
			if ( u == node_count() || v == node_count() ) [[unlikely]]
			{
				return 0;
			}

			size_type removed = 0;
			if constexpr ( is_directed )
			{
				index_type cur = m_nodes[ u ].first_out;
				while ( cur != invalid_index )
				{
					const index_type next = m_edges[ cur ].next_out;
					if ( m_edges[ cur ].target == v )
					{
						const index_type last = edge_count() - 1;
						remove_edge_at( cur );
						++removed;
						if constexpr ( !allows_parallel_edges )
						{
							return removed;
						}
						else
						{
							cur = next == last ? cur : next;
						}
					}
					else
					{
						cur = next;
					}
				}
			}
			else
			{
				const index_type scan = m_nodes[ u ].degree <= m_nodes[ v ].degree ? u : v;
				const index_type other = scan == u ? v : u;
				index_type cur = m_nodes[ scan ].first_edge;
				while ( cur != invalid_index )
				{
					const edge_meta& edge = m_edges[ cur ];
					const index_type next = edge.u == scan ? edge.next_u : edge.next_v;
					const index_type opp = edge.u == scan ? edge.v : edge.u;
					if ( opp == other )
					{
						const index_type last = edge_count() - 1;
						remove_edge_at( cur );
						++removed;
						if constexpr ( !allows_parallel_edges )
						{
							return removed;
						}
						else
						{
							cur = next == last ? cur : next;
						}
					}
					else
					{
						cur = next;
					}
				}
			}
			return removed;
		}

		// --- Payload Access ---

		/// @brief Returns a mutable reference to the payload of @p node.
		/// @param node Valid node handle.
		/// @pre @c is_valid(node) is @c true.
		[[nodiscard]] node_reference operator[]( const node_handle node ) noexcept
			requires has_node_data
		{
			return m_node_data.data[ dense_index( node ) ];
		}

		/// @brief Returns a const reference to the payload of @p node.
		/// @param node Valid node handle.
		/// @pre @c is_valid(node) is @c true.
		[[nodiscard]] const_node_reference operator[]( const node_handle node ) const noexcept
			requires has_node_data
		{
			return m_node_data.data[ dense_index( node ) ];
		}

		/// @brief Looks up the payload of @p node, returning @c nullptr if the handle is invalid.
		/// @param node Node handle to look up.
		/// @return Pointer to the node payload, or @c nullptr if @p node is invalid.
		[[nodiscard]] node_pointer lookup( const node_handle node ) noexcept
			requires has_node_data
		{
			const size_type idx = m_node_pool.valid_index( node );
			if ( idx == node_count() ) [[unlikely]]
			{
				return nullptr;
			}
			return std::addressof( m_node_data.data[ idx ] );
		}

		/// @brief Looks up the payload of @p node, returning @c nullptr if the handle is invalid.
		/// @param node Node handle to look up.
		/// @return Const pointer to the node payload, or @c nullptr if @p node is invalid.
		[[nodiscard]] const_node_pointer lookup( const node_handle node ) const noexcept
			requires has_node_data
		{
			const size_type idx = m_node_pool.valid_index( node );
			if ( idx == node_count() ) [[unlikely]]
			{
				return nullptr;
			}
			return std::addressof( m_node_data.data[ idx ] );
		}

		/// @brief Returns a contiguous span over all active node payloads in dense index order.
		[[nodiscard]] node_span node_data() noexcept
			requires has_node_data
		{
			return node_span( m_node_data.data.data(), m_node_data.data.size() );
		}

		/// @brief Returns a contiguous const span over all active node payloads in dense index order.
		[[nodiscard]] const_node_span node_data() const noexcept
			requires has_node_data
		{
			return const_node_span( m_node_data.data.data(), m_node_data.data.size() );
		}

		/// @brief Returns a mutable reference to the payload of @p edge.
		/// @param edge Valid edge handle.
		/// @pre @c is_valid(edge) is @c true.
		[[nodiscard]] edge_reference operator[]( const edge_handle edge ) noexcept
			requires has_edge_data
		{
			return m_edge_data.data[ dense_index( edge ) ];
		}

		/// @brief Returns a const reference to the payload of @p edge.
		/// @param edge Valid edge handle.
		/// @pre @c is_valid(edge) is @c true.
		[[nodiscard]] const_edge_reference operator[]( const edge_handle edge ) const noexcept
			requires has_edge_data
		{
			return m_edge_data.data[ dense_index( edge ) ];
		}

		/// @brief Looks up the payload of @p edge, returning @c nullptr if the handle is invalid.
		/// @param edge Edge handle to look up.
		/// @return Pointer to the edge payload, or @c nullptr if @p edge is invalid.
		[[nodiscard]] edge_pointer lookup( const edge_handle edge ) noexcept
			requires has_edge_data
		{
			const size_type idx = m_edge_pool.valid_index( edge );
			if ( idx == edge_count() ) [[unlikely]]
			{
				return nullptr;
			}
			return std::addressof( m_edge_data.data[ idx ] );
		}

		/// @brief Looks up the payload of @p edge, returning @c nullptr if the handle is invalid.
		/// @param edge Edge handle to look up.
		/// @return Const pointer to the edge payload, or @c nullptr if @p edge is invalid.
		[[nodiscard]] const_edge_pointer lookup( const edge_handle edge ) const noexcept
			requires has_edge_data
		{
			const size_type idx = m_edge_pool.valid_index( edge );
			if ( idx == edge_count() ) [[unlikely]]
			{
				return nullptr;
			}
			return std::addressof( m_edge_data.data[ idx ] );
		}

		/// @brief Returns a contiguous span over all active edge payloads in dense index order.
		[[nodiscard]] edge_span edge_data() noexcept
			requires has_edge_data
		{
			return edge_span( m_edge_data.data.data(), m_edge_data.data.size() );
		}

		/// @brief Returns a contiguous const span over all active edge payloads in dense index order.
		[[nodiscard]] const_edge_span edge_data() const noexcept
			requires has_edge_data
		{
			return const_edge_span( m_edge_data.data.data(), m_edge_data.data.size() );
		}

		// --- Topology Queries ---

		/// @brief Returns both endpoint handles of @p edge.
		/// @param edge Valid edge handle.
		/// @return Endpoint pair (@c first = source, @c second = target for directed graphs).
		/// @pre @c is_valid(edge) is @c true.
		[[nodiscard]] edge_endpoints endpoints( const edge_handle edge ) const noexcept
		{
			const edge_meta& meta = m_edges[ dense_index( edge ) ];
			if constexpr ( is_directed )
			{
				return edge_endpoints{
					m_node_pool.handle_for_dense( meta.source ),
					m_node_pool.handle_for_dense( meta.target ),
				};
			}
			else
			{
				return edge_endpoints{
					m_node_pool.handle_for_dense( meta.u ),
					m_node_pool.handle_for_dense( meta.v ),
				};
			}
		}

		/// @brief Returns the source node handle of directed @p edge.
		/// @param edge Valid edge handle.
		/// @pre @c is_valid(edge) is @c true.
		[[nodiscard]] node_handle source( const edge_handle edge ) const noexcept
			requires is_directed
		{
			return m_node_pool.handle_for_dense( m_edges[ dense_index( edge ) ].source );
		}

		/// @brief Returns the target node handle of directed @p edge.
		/// @param edge Valid edge handle.
		/// @pre @c is_valid(edge) is @c true.
		[[nodiscard]] node_handle target( const edge_handle edge ) const noexcept
			requires is_directed
		{
			return m_node_pool.handle_for_dense( m_edges[ dense_index( edge ) ].target );
		}

		/// @brief Returns the endpoint of @p edge opposite to @p node.
		/// @param edge Valid edge handle incident to @p node.
		/// @param node One of @p edge's endpoints.
		/// @return The other endpoint of @p edge (or @p node itself for a self-loop).
		/// @pre @p edge and @p node are valid, and @p node is an endpoint of @p edge.
		[[nodiscard]] node_handle opposite( const edge_handle edge, const node_handle node ) const noexcept
		{
			const edge_meta& meta = m_edges[ dense_index( edge ) ];
			const index_type idx = dense_index( node );
			if constexpr ( is_directed )
			{
				MCLO_ASSERT( meta.source == idx || meta.target == idx, "Node is not an endpoint of edge" );
				return m_node_pool.handle_for_dense( meta.source == idx ? meta.target : meta.source );
			}
			else
			{
				MCLO_ASSERT( meta.u == idx || meta.v == idx, "Node is not an endpoint of edge" );
				return m_node_pool.handle_for_dense( meta.u == idx ? meta.v : meta.u );
			}
		}

		/// @brief Finds an edge connecting @p from and @p to.
		/// @details Scans the shorter adjacency list in @c O(min(deg(from), deg(to))).
		/// @param from Source (or first) node handle.
		/// @param to Target (or second) node handle.
		/// @return Handle to a matching edge, or a null @c edge_handle if none exists or either node is invalid.
		[[nodiscard]] edge_handle find_edge( const node_handle from, const node_handle to ) const noexcept
		{
			const size_type u = m_node_pool.valid_index( from );
			const size_type v = m_node_pool.valid_index( to );
			if ( u == node_count() || v == node_count() ) [[unlikely]]
			{
				return {};
			}
			const index_type edge_idx = find_edge_index( u, v );
			if ( edge_idx == invalid_index )
			{
				return {};
			}
			return m_edge_pool.handle_for_dense( edge_idx );
		}

		/// @brief Checks whether at least one edge connects @p from and @p to.
		/// @param from Source (or first) node handle.
		/// @param to Target (or second) node handle.
		/// @return @c true if a connecting edge exists, @c false otherwise.
		[[nodiscard]] bool has_edge( const node_handle from, const node_handle to ) const noexcept
		{
			return !find_edge( from, to ).is_null();
		}

		/// @brief Returns the total degree of @p node (@c in_degree + out_degree for directed graphs).
		/// @param node Valid node handle.
		/// @pre @c is_valid(node) is @c true.
		[[nodiscard]] size_type degree( const node_handle node ) const noexcept
		{
			const node_meta& meta = m_nodes[ dense_index( node ) ];
			if constexpr ( is_directed )
			{
				return meta.out_degree + meta.in_degree;
			}
			else
			{
				return meta.degree;
			}
		}

		/// @brief Returns the number of outgoing edges from @p node.
		/// @param node Valid node handle.
		/// @pre @c is_valid(node) is @c true.
		[[nodiscard]] size_type out_degree( const node_handle node ) const noexcept
			requires is_directed
		{
			return m_nodes[ dense_index( node ) ].out_degree;
		}

		/// @brief Returns the number of incoming edges to @p node.
		/// @param node Valid node handle.
		/// @pre @c is_valid(node) is @c true.
		[[nodiscard]] size_type in_degree( const node_handle node ) const noexcept
			requires is_directed
		{
			return m_nodes[ dense_index( node ) ].in_degree;
		}

		// --- Ranges ---

		/// @brief Returns a random-access sized range of all active node handles.
		[[nodiscard]] graph_dense_handle_range<basic_graph, true> nodes() const noexcept
		{
			return { this, node_count() };
		}

		/// @brief Returns a random-access sized range of all active edge handles.
		[[nodiscard]] graph_dense_handle_range<basic_graph, false> edges() const noexcept
		{
			return { this, edge_count() };
		}

		/// @brief Returns a sized forward range of edges incident to @p node in an undirected graph.
		/// @param node Valid node handle.
		/// @pre @c is_valid(node) is @c true.
		[[nodiscard]] graph_adjacency_range<basic_graph, graph_adjacency_mode::undirected_edges> edges(
			const node_handle node
		) const noexcept
			requires( !is_directed )
		{
			const index_type idx = dense_index( node );
			return { this, idx, m_nodes[ idx ].first_edge, m_nodes[ idx ].degree };
		}

		/// @brief Returns a sized forward range of neighbor node handles adjacent to @p node in an undirected graph.
		/// @param node Valid node handle.
		/// @pre @c is_valid(node) is @c true.
		[[nodiscard]] graph_adjacency_range<basic_graph, graph_adjacency_mode::undirected_neighbors> neighbors(
			const node_handle node
		) const noexcept
			requires( !is_directed )
		{
			const index_type idx = dense_index( node );
			return { this, idx, m_nodes[ idx ].first_edge, m_nodes[ idx ].degree };
		}

		/// @brief Returns a sized forward range of outgoing edge handles from @p node.
		/// @param node Valid node handle.
		/// @pre @c is_valid(node) is @c true.
		[[nodiscard]] graph_adjacency_range<basic_graph, graph_adjacency_mode::out_edges> out_edges(
			const node_handle node
		) const noexcept
			requires is_directed
		{
			const index_type idx = dense_index( node );
			return { this, idx, m_nodes[ idx ].first_out, m_nodes[ idx ].out_degree };
		}

		/// @brief Returns a sized forward range of incoming edge handles to @p node.
		/// @param node Valid node handle.
		/// @pre @c is_valid(node) is @c true.
		[[nodiscard]] graph_adjacency_range<basic_graph, graph_adjacency_mode::in_edges> in_edges(
			const node_handle node
		) const noexcept
			requires is_directed
		{
			const index_type idx = dense_index( node );
			return { this, idx, m_nodes[ idx ].first_in, m_nodes[ idx ].in_degree };
		}

		/// @brief Returns a sized forward range of target node handles reachable via one outgoing edge from @p node.
		/// @param node Valid node handle.
		/// @pre @c is_valid(node) is @c true.
		[[nodiscard]] graph_adjacency_range<basic_graph, graph_adjacency_mode::out_neighbors> out_neighbors(
			const node_handle node
		) const noexcept
			requires is_directed
		{
			const index_type idx = dense_index( node );
			return { this, idx, m_nodes[ idx ].first_out, m_nodes[ idx ].out_degree };
		}

		/// @brief Returns a sized forward range of source node handles with an outgoing edge into @p node.
		/// @param node Valid node handle.
		/// @pre @c is_valid(node) is @c true.
		[[nodiscard]] graph_adjacency_range<basic_graph, graph_adjacency_mode::in_neighbors> in_neighbors(
			const node_handle node
		) const noexcept
			requires is_directed
		{
			const index_type idx = dense_index( node );
			return { this, idx, m_nodes[ idx ].first_in, m_nodes[ idx ].in_degree };
		}

		/// @brief Returns a forward range of source nodes (@c in_degree == 0) in a directed or acyclic graph.
		[[nodiscard]] graph_degree_zero_range<basic_graph, true> roots() const noexcept
			requires is_directed
		{
			return graph_degree_zero_range<basic_graph, true>( this );
		}

		/// @brief Returns a forward range of sink nodes (@c out_degree == 0) in a directed or acyclic graph.
		[[nodiscard]] graph_degree_zero_range<basic_graph, false> leaves() const noexcept
			requires is_directed
		{
			return graph_degree_zero_range<basic_graph, false>( this );
		}

		/// @brief Returns a zero-allocation sized forward range of all nodes in valid topological order.
		/// @details Maintained incrementally via Pearce-Kelly on edge insertion; every edge @c u -> v yields @c u
		/// before @c v.
		[[nodiscard]] graph_topological_order_range<basic_graph> topological_order() const noexcept
			requires is_acyclic
		{
			return graph_topological_order_range<basic_graph>( this );
		}

		/// @brief Swaps the contents of this graph with @p other.
		void swap( basic_graph& other ) noexcept
		{
			m_nodes.swap( other.m_nodes );
			m_node_pool.swap( other.m_node_pool );
			m_edges.swap( other.m_edges );
			m_edge_pool.swap( other.m_edge_pool );
			m_node_data.swap( other.m_node_data );
			m_edge_data.swap( other.m_edge_data );
			m_topological_order.swap( other.m_topological_order );
		}

		/// @brief ADL swap overload for @ref basic_graph.
		friend void swap( basic_graph& lhs, basic_graph& rhs ) noexcept
		{
			lhs.swap( rhs );
		}

	private:
		static index_type compact_sort_key( const edge_meta& edge ) noexcept
		{
			if constexpr ( is_directed )
			{
				return edge.source;
			}
			else
			{
				return std::min( edge.u, edge.v );
			}
		}

		static index_type& undirected_next_ref( edge_meta& edge, const index_type node_idx ) noexcept
			requires( !is_directed )
		{
			return edge.u == node_idx ? edge.next_u : edge.next_v;
		}

		static index_type& undirected_prev_ref( edge_meta& edge, const index_type node_idx ) noexcept
			requires( !is_directed )
		{
			return edge.u == node_idx ? edge.prev_u : edge.prev_v;
		}

		template <typename... Args>
		[[nodiscard]] node_handle emplace_node_impl( Args&&... args )
		{
			const size_type dense_idx = node_count();
			if ( dense_idx >= max_nodes() ) [[unlikely]]
			{
				throw std::length_error( "Graph node count exceeds maximum handle capacity" );
			}

			const auto pending = m_node_pool.prepare_allocate( dense_idx );
			try
			{
				if constexpr ( has_node_data )
				{
					m_node_data.data.emplace_back( std::forward<Args>( args )... );
				}
				m_nodes.emplace_back();
				m_node_pool.dense_to_slot.push_back( pending.slot_idx );
				if constexpr ( is_acyclic )
				{
					if ( m_topological_order.nodes.size() >= invalid_index ) [[unlikely]]
					{
						compact_topological_order();
					}
					const index_type order_pos = static_cast<index_type>( m_topological_order.nodes.size() );
					m_topological_order.positions.push_back( order_pos );
					m_topological_order.nodes.push_back( dense_idx );
				}
			}
			catch ( ... )
			{
				m_node_pool.rollback_allocate( pending, dense_idx );
				if ( m_nodes.size() > dense_idx )
				{
					m_nodes.pop_back();
				}
				if constexpr ( has_node_data )
				{
					if ( m_node_data.data.size() > dense_idx )
					{
						m_node_data.data.pop_back();
					}
				}
				if constexpr ( is_acyclic )
				{
					if ( m_topological_order.positions.size() > dense_idx )
					{
						m_topological_order.positions.pop_back();
					}
					if ( !m_topological_order.nodes.empty() && m_topological_order.nodes.back() == dense_idx )
					{
						m_topological_order.nodes.pop_back();
					}
				}
				throw;
			}

			return m_node_pool.commit_allocate( pending, dense_idx );
		}

		template <typename... Args>
		[[nodiscard]] expected<edge_handle, graph_error> try_emplace_edge_impl(
			const node_handle from, const node_handle to, Args&&... args
		)
		{
			const size_type u = m_node_pool.valid_index( from );
			const size_type v = m_node_pool.valid_index( to );
			if ( u == node_count() || v == node_count() ) [[unlikely]]
			{
				return unexpected( graph_error::invalid_node );
			}

			if constexpr ( !allows_self_loops )
			{
				if ( u == v ) [[unlikely]]
				{
					return unexpected( graph_error::self_loop );
				}
			}

			if constexpr ( !allows_parallel_edges )
			{
				if ( find_edge_index( u, v ) != invalid_index ) [[unlikely]]
				{
					return unexpected( graph_error::duplicate_edge );
				}
			}

			const size_type dense_idx = edge_count();
			if ( dense_idx >= max_edges() ) [[unlikely]]
			{
				return unexpected( graph_error::capacity_exceeded );
			}

			if constexpr ( is_acyclic )
			{
				if ( !dag_ensure_order_for_edge( u, v ) )
				{
					return unexpected( graph_error::cycle_detected );
				}
			}

			const auto pending = m_edge_pool.prepare_allocate( dense_idx );
			try
			{
				if constexpr ( has_edge_data )
				{
					m_edge_data.data.emplace_back( std::forward<Args>( args )... );
				}
				m_edges.emplace_back();
				m_edge_pool.dense_to_slot.push_back( pending.slot_idx );
			}
			catch ( ... )
			{
				m_edge_pool.rollback_allocate( pending, dense_idx );
				if ( m_edges.size() > dense_idx )
				{
					m_edges.pop_back();
				}
				if constexpr ( has_edge_data )
				{
					if ( m_edge_data.data.size() > dense_idx )
					{
						m_edge_data.data.pop_back();
					}
				}
				throw;
			}

			const edge_handle handle = m_edge_pool.commit_allocate( pending, dense_idx );
			if constexpr ( is_directed )
			{
				link_directed_edge( dense_idx, u, v );
			}
			else
			{
				link_undirected_edge( dense_idx, u, v );
			}
			return handle;
		}

		void link_directed_edge( const index_type edge_idx, const index_type src, const index_type dst ) noexcept
			requires is_directed
		{
			edge_meta& edge = m_edges[ edge_idx ];
			edge.source = src;
			edge.target = dst;

			const index_type old_out = m_nodes[ src ].first_out;
			edge.next_out = old_out;
			edge.prev_out = invalid_index;
			if ( old_out != invalid_index )
			{
				m_edges[ old_out ].prev_out = edge_idx;
			}
			m_nodes[ src ].first_out = edge_idx;
			++m_nodes[ src ].out_degree;

			const index_type old_in = m_nodes[ dst ].first_in;
			edge.next_in = old_in;
			edge.prev_in = invalid_index;
			if ( old_in != invalid_index )
			{
				m_edges[ old_in ].prev_in = edge_idx;
			}
			m_nodes[ dst ].first_in = edge_idx;
			++m_nodes[ dst ].in_degree;
		}

		void link_undirected_edge( const index_type edge_idx, const index_type u, const index_type v ) noexcept
			requires( !is_directed )
		{
			edge_meta& edge = m_edges[ edge_idx ];
			edge.u = u;
			edge.v = v;

			const index_type old_u = m_nodes[ u ].first_edge;
			edge.next_u = old_u;
			edge.prev_u = invalid_index;
			if ( old_u != invalid_index )
			{
				undirected_prev_ref( m_edges[ old_u ], u ) = edge_idx;
			}
			m_nodes[ u ].first_edge = edge_idx;
			++m_nodes[ u ].degree;

			if ( u != v )
			{
				const index_type old_v = m_nodes[ v ].first_edge;
				edge.next_v = old_v;
				edge.prev_v = invalid_index;
				if ( old_v != invalid_index )
				{
					undirected_prev_ref( m_edges[ old_v ], v ) = edge_idx;
				}
				m_nodes[ v ].first_edge = edge_idx;
				++m_nodes[ v ].degree;
			}
			else
			{
				edge.next_v = invalid_index;
				edge.prev_v = invalid_index;
			}
		}

		void unlink_edge( const index_type edge_idx ) noexcept
		{
			const edge_meta& edge = m_edges[ edge_idx ];
			if constexpr ( is_directed )
			{
				if ( edge.prev_out != invalid_index )
				{
					m_edges[ edge.prev_out ].next_out = edge.next_out;
				}
				else
				{
					m_nodes[ edge.source ].first_out = edge.next_out;
				}
				if ( edge.next_out != invalid_index )
				{
					m_edges[ edge.next_out ].prev_out = edge.prev_out;
				}
				--m_nodes[ edge.source ].out_degree;

				if ( edge.prev_in != invalid_index )
				{
					m_edges[ edge.prev_in ].next_in = edge.next_in;
				}
				else
				{
					m_nodes[ edge.target ].first_in = edge.next_in;
				}
				if ( edge.next_in != invalid_index )
				{
					m_edges[ edge.next_in ].prev_in = edge.prev_in;
				}
				--m_nodes[ edge.target ].in_degree;
			}
			else
			{
				if ( edge.prev_u != invalid_index )
				{
					undirected_next_ref( m_edges[ edge.prev_u ], edge.u ) = edge.next_u;
				}
				else
				{
					m_nodes[ edge.u ].first_edge = edge.next_u;
				}
				if ( edge.next_u != invalid_index )
				{
					undirected_prev_ref( m_edges[ edge.next_u ], edge.u ) = edge.prev_u;
				}
				--m_nodes[ edge.u ].degree;

				if ( edge.u != edge.v )
				{
					if ( edge.prev_v != invalid_index )
					{
						undirected_next_ref( m_edges[ edge.prev_v ], edge.v ) = edge.next_v;
					}
					else
					{
						m_nodes[ edge.v ].first_edge = edge.next_v;
					}
					if ( edge.next_v != invalid_index )
					{
						undirected_prev_ref( m_edges[ edge.next_v ], edge.v ) = edge.prev_v;
					}
					--m_nodes[ edge.v ].degree;
				}
			}
		}

		void relink_moved_edge( const index_type new_idx ) noexcept
		{
			const edge_meta& edge = m_edges[ new_idx ];
			if constexpr ( is_directed )
			{
				if ( edge.prev_out != invalid_index )
				{
					m_edges[ edge.prev_out ].next_out = new_idx;
				}
				else
				{
					m_nodes[ edge.source ].first_out = new_idx;
				}
				if ( edge.next_out != invalid_index )
				{
					m_edges[ edge.next_out ].prev_out = new_idx;
				}

				if ( edge.prev_in != invalid_index )
				{
					m_edges[ edge.prev_in ].next_in = new_idx;
				}
				else
				{
					m_nodes[ edge.target ].first_in = new_idx;
				}
				if ( edge.next_in != invalid_index )
				{
					m_edges[ edge.next_in ].prev_in = new_idx;
				}
			}
			else
			{
				if ( edge.prev_u != invalid_index )
				{
					undirected_next_ref( m_edges[ edge.prev_u ], edge.u ) = new_idx;
				}
				else
				{
					m_nodes[ edge.u ].first_edge = new_idx;
				}
				if ( edge.next_u != invalid_index )
				{
					undirected_prev_ref( m_edges[ edge.next_u ], edge.u ) = new_idx;
				}

				if ( edge.u != edge.v )
				{
					if ( edge.prev_v != invalid_index )
					{
						undirected_next_ref( m_edges[ edge.prev_v ], edge.v ) = new_idx;
					}
					else
					{
						m_nodes[ edge.v ].first_edge = new_idx;
					}
					if ( edge.next_v != invalid_index )
					{
						undirected_prev_ref( m_edges[ edge.next_v ], edge.v ) = new_idx;
					}
				}
			}
		}

		void remove_edge_at(
			const index_type edge_idx
		) noexcept( !has_edge_data || std::is_nothrow_move_assignable_v<edge_data_type> )
		{
			const index_type last_idx = edge_count() - 1;
			if ( edge_idx != last_idx ) [[likely]]
			{
				if constexpr ( has_edge_data )
				{
					m_edge_data.data[ edge_idx ] = std::move( m_edge_data.data[ last_idx ] );
				}
			}

			unlink_edge( edge_idx );

			if ( edge_idx != last_idx ) [[likely]]
			{
				m_edges[ edge_idx ] = m_edges[ last_idx ];
				relink_moved_edge( edge_idx );
			}

			m_edges.pop_back();
			if constexpr ( has_edge_data )
			{
				m_edge_data.data.pop_back();
			}
			m_edge_pool.swap_pop( edge_idx, last_idx );
		}

		size_type clear_edges_at(
			const index_type node_idx
		) noexcept( !has_edge_data || std::is_nothrow_move_assignable_v<edge_data_type> )
		{
			size_type removed = 0;
			if constexpr ( is_directed )
			{
				while ( m_nodes[ node_idx ].first_out != invalid_index )
				{
					remove_edge_at( m_nodes[ node_idx ].first_out );
					++removed;
				}
				while ( m_nodes[ node_idx ].first_in != invalid_index )
				{
					remove_edge_at( m_nodes[ node_idx ].first_in );
					++removed;
				}
			}
			else
			{
				while ( m_nodes[ node_idx ].first_edge != invalid_index )
				{
					remove_edge_at( m_nodes[ node_idx ].first_edge );
					++removed;
				}
			}
			return removed;
		}

		void remove_node_at(
			const index_type node_idx
		) noexcept( !has_node_data || std::is_nothrow_move_assignable_v<node_data_type> )
		{
			( void )clear_edges_at( node_idx );

			const index_type last_idx = node_count() - 1;
			if ( node_idx != last_idx ) [[likely]]
			{
				if constexpr ( has_node_data )
				{
					m_node_data.data[ node_idx ] = std::move( m_node_data.data[ last_idx ] );
				}

				m_nodes[ node_idx ] = m_nodes[ last_idx ];

				if constexpr ( is_directed )
				{
					for ( index_type e = m_nodes[ node_idx ].first_out; e != invalid_index; e = m_edges[ e ].next_out )
					{
						m_edges[ e ].source = node_idx;
					}
					for ( index_type e = m_nodes[ node_idx ].first_in; e != invalid_index; e = m_edges[ e ].next_in )
					{
						m_edges[ e ].target = node_idx;
					}
				}
				else
				{
					index_type e = m_nodes[ node_idx ].first_edge;
					while ( e != invalid_index )
					{
						edge_meta& edge = m_edges[ e ];
						const index_type next = edge.u == last_idx ? edge.next_u : edge.next_v;
						if ( edge.u == last_idx )
						{
							edge.u = node_idx;
						}
						if ( edge.v == last_idx )
						{
							edge.v = node_idx;
						}
						e = next;
					}
				}

				if constexpr ( is_acyclic )
				{
					m_topological_order.nodes[ m_topological_order.positions[ node_idx ] ] = invalid_index;
					const index_type moved_order_pos = m_topological_order.positions[ last_idx ];
					m_topological_order.positions[ node_idx ] = moved_order_pos;
					m_topological_order.nodes[ moved_order_pos ] = node_idx;
				}
			}
			else if constexpr ( is_acyclic )
			{
				m_topological_order.nodes[ m_topological_order.positions[ node_idx ] ] = invalid_index;
			}

			m_nodes.pop_back();
			if constexpr ( has_node_data )
			{
				m_node_data.data.pop_back();
			}
			m_node_pool.swap_pop( node_idx, last_idx );

			if constexpr ( is_acyclic )
			{
				m_topological_order.positions.pop_back();
				if ( m_topological_order.nodes.size() > 64
					 && m_topological_order.nodes.size() > static_cast<std::size_t>( node_count() ) * 2 )
				{
					compact_topological_order();
				}
			}
		}

		[[nodiscard]] index_type find_edge_index( const index_type u, const index_type v ) const noexcept
		{
			if constexpr ( is_directed )
			{
				if ( m_nodes[ u ].out_degree <= m_nodes[ v ].in_degree )
				{
					for ( index_type e = m_nodes[ u ].first_out; e != invalid_index; e = m_edges[ e ].next_out )
					{
						if ( m_edges[ e ].target == v )
						{
							return e;
						}
					}
				}
				else
				{
					for ( index_type e = m_nodes[ v ].first_in; e != invalid_index; e = m_edges[ e ].next_in )
					{
						if ( m_edges[ e ].source == u )
						{
							return e;
						}
					}
				}
			}
			else
			{
				const index_type scan = m_nodes[ u ].degree <= m_nodes[ v ].degree ? u : v;
				const index_type other = scan == u ? v : u;
				for ( index_type e = m_nodes[ scan ].first_edge; e != invalid_index; )
				{
					const edge_meta& edge = m_edges[ e ];
					const index_type opp = edge.u == scan ? edge.v : edge.u;
					if ( opp == other )
					{
						return e;
					}
					e = edge.u == scan ? edge.next_u : edge.next_v;
				}
			}
			return invalid_index;
		}

		// --- DAG Pearce-Kelly Incremental Topological Ordering ---

		void compact_topological_order() noexcept
			requires is_acyclic
		{
			index_type write = 0;
			for ( const index_type node : m_topological_order.nodes )
			{
				if ( node != invalid_index )
				{
					m_topological_order.nodes[ write ] = node;
					m_topological_order.positions[ node ] = write;
					++write;
				}
			}
			m_topological_order.nodes.resize( write );
		}

		[[nodiscard]] bool dag_can_reach_bounded(
			const index_type start, const index_type goal, const index_type upper_bound
		) const
			requires is_acyclic
		{
			detail::small_graph_bitset visited( node_count() );
			small_index_vector stack;
			visited.set( start );
			stack.push_back( start );

			while ( !stack.empty() )
			{
				const index_type cur = stack.back();
				stack.pop_back();
				for ( index_type e = m_nodes[ cur ].first_out; e != invalid_index; e = m_edges[ e ].next_out )
				{
					const index_type nxt = m_edges[ e ].target;
					if ( nxt == goal )
					{
						return true;
					}
					if ( m_topological_order.positions[ nxt ] < upper_bound && !visited.test( nxt ) )
					{
						visited.set( nxt );
						stack.push_back( nxt );
					}
				}
			}
			return false;
		}

		[[nodiscard]] bool dag_ensure_order_for_edge( const index_type u, const index_type v )
			requires is_acyclic
		{
			const index_type upper_bound = m_topological_order.positions[ u ];
			const index_type lower_bound = m_topological_order.positions[ v ];
			if ( upper_bound < lower_bound ) [[likely]]
			{
				return true;
			}

			detail::small_graph_bitset visited( node_count() );
			small_index_vector forward_region;
			small_index_vector stack;

			visited.set( v );
			forward_region.push_back( v );
			stack.push_back( v );

			while ( !stack.empty() )
			{
				const index_type cur = stack.back();
				stack.pop_back();
				for ( index_type e = m_nodes[ cur ].first_out; e != invalid_index; e = m_edges[ e ].next_out )
				{
					const index_type nxt = m_edges[ e ].target;
					if ( nxt == u )
					{
						return false;
					}
					if ( m_topological_order.positions[ nxt ] < upper_bound && !visited.test( nxt ) )
					{
						visited.set( nxt );
						forward_region.push_back( nxt );
						stack.push_back( nxt );
					}
				}
			}

			small_index_vector backward_region;
			visited.set( u );
			backward_region.push_back( u );
			stack.push_back( u );

			while ( !stack.empty() )
			{
				const index_type cur = stack.back();
				stack.pop_back();
				for ( index_type e = m_nodes[ cur ].first_in; e != invalid_index; e = m_edges[ e ].next_in )
				{
					const index_type prev = m_edges[ e ].source;
					if ( m_topological_order.positions[ prev ] > lower_bound && !visited.test( prev ) )
					{
						visited.set( prev );
						backward_region.push_back( prev );
						stack.push_back( prev );
					}
				}
			}

			const auto by_rank = [ this ]( const index_type a, const index_type b ) noexcept {
				return m_topological_order.positions[ a ] < m_topological_order.positions[ b ];
			};
			std::sort( backward_region.begin(), backward_region.end(), by_rank );
			std::sort( forward_region.begin(), forward_region.end(), by_rank );

			small_index_vector positions;
			positions.reserve( backward_region.size() + forward_region.size() );
			for ( const index_type node : backward_region )
			{
				positions.push_back( m_topological_order.positions[ node ] );
			}
			for ( const index_type node : forward_region )
			{
				positions.push_back( m_topological_order.positions[ node ] );
			}
			std::sort( positions.begin(), positions.end() );

			std::uint32_t pos_cursor = 0;
			for ( const index_type node : backward_region )
			{
				const index_type new_pos = positions[ pos_cursor++ ];
				m_topological_order.positions[ node ] = new_pos;
				m_topological_order.nodes[ new_pos ] = node;
			}
			for ( const index_type node : forward_region )
			{
				const index_type new_pos = positions[ pos_cursor++ ];
				m_topological_order.positions[ node ] = new_pos;
				m_topological_order.nodes[ new_pos ] = node;
			}

			MCLO_DEBUG_ASSERT(
				m_topological_order.positions[ u ] < m_topological_order.positions[ v ],
				"Pearce-Kelly invariant violated"
			);
			return true;
		}

		node_vector m_nodes;
		node_pool_type m_node_pool;
		edge_vector m_edges;
		edge_pool_type m_edge_pool;

		MCLO_NO_UNIQUE_ADDRESS node_storage_type m_node_data;
		MCLO_NO_UNIQUE_ADDRESS edge_storage_type m_edge_data;
		MCLO_NO_UNIQUE_ADDRESS topological_storage_type m_topological_order;
	};

	/// @brief Simple undirected graph (no parallel edges, no self-loops).
	template <typename NodeData = void, typename EdgeData = void, typename Allocator = std::allocator<std::byte>>
	using undirected_graph = basic_graph<
		default_graph_traits<NodeData, EdgeData, graph_kind::undirected, graph_edge_policy::simple, Allocator>>;

	/// @brief Undirected multigraph (allows parallel edges and self-loops).
	template <typename NodeData = void, typename EdgeData = void, typename Allocator = std::allocator<std::byte>>
	using undirected_multigraph = basic_graph<
		default_graph_traits<NodeData, EdgeData, graph_kind::undirected, graph_edge_policy::multigraph, Allocator>>;

	/// @brief Simple directed graph (no parallel edges, no self-loops).
	template <typename NodeData = void, typename EdgeData = void, typename Allocator = std::allocator<std::byte>>
	using directed_graph = basic_graph<
		default_graph_traits<NodeData, EdgeData, graph_kind::directed, graph_edge_policy::simple, Allocator>>;

	/// @brief Directed multigraph (allows parallel edges and self-loops).
	template <typename NodeData = void, typename EdgeData = void, typename Allocator = std::allocator<std::byte>>
	using directed_multigraph = basic_graph<
		default_graph_traits<NodeData, EdgeData, graph_kind::directed, graph_edge_policy::multigraph, Allocator>>;

	/// @brief Simple directed acyclic graph (no cycles, no self-loops, no parallel edges).
	template <typename NodeData = void, typename EdgeData = void, typename Allocator = std::allocator<std::byte>>
	using directed_acyclic_graph = basic_graph<
		default_graph_traits<NodeData, EdgeData, graph_kind::directed_acyclic, graph_edge_policy::simple, Allocator>>;

	/// @brief Directed acyclic multigraph (no cycles, no self-loops, parallel edges allowed).
	template <typename NodeData = void, typename EdgeData = void, typename Allocator = std::allocator<std::byte>>
	using directed_acyclic_multigraph = basic_graph<default_graph_traits<
		NodeData,
		EdgeData,
		graph_kind::directed_acyclic,
		graph_edge_policy::multigraph,
		Allocator>>;

	namespace pmr
	{
		/// @brief Polymorphic-allocator alias for @ref mclo::undirected_graph.
		template <typename NodeData = void, typename EdgeData = void>
		using undirected_graph = mclo::undirected_graph<NodeData, EdgeData, std::pmr::polymorphic_allocator<std::byte>>;

		/// @brief Polymorphic-allocator alias for @ref mclo::undirected_multigraph.
		template <typename NodeData = void, typename EdgeData = void>
		using undirected_multigraph =
			mclo::undirected_multigraph<NodeData, EdgeData, std::pmr::polymorphic_allocator<std::byte>>;

		/// @brief Polymorphic-allocator alias for @ref mclo::directed_graph.
		template <typename NodeData = void, typename EdgeData = void>
		using directed_graph = mclo::directed_graph<NodeData, EdgeData, std::pmr::polymorphic_allocator<std::byte>>;

		/// @brief Polymorphic-allocator alias for @ref mclo::directed_multigraph.
		template <typename NodeData = void, typename EdgeData = void>
		using directed_multigraph =
			mclo::directed_multigraph<NodeData, EdgeData, std::pmr::polymorphic_allocator<std::byte>>;

		/// @brief Polymorphic-allocator alias for @ref mclo::directed_acyclic_graph.
		template <typename NodeData = void, typename EdgeData = void>
		using directed_acyclic_graph =
			mclo::directed_acyclic_graph<NodeData, EdgeData, std::pmr::polymorphic_allocator<std::byte>>;

		/// @brief Polymorphic-allocator alias for @ref mclo::directed_acyclic_multigraph.
		template <typename NodeData = void, typename EdgeData = void>
		using directed_acyclic_multigraph =
			mclo::directed_acyclic_multigraph<NodeData, EdgeData, std::pmr::polymorphic_allocator<std::byte>>;
	}
}
