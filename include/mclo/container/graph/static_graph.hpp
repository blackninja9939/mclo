#pragma once

#include "mclo/container/graph/detail/storage.hpp"
#include "mclo/container/graph/ranges.hpp"
#include "mclo/container/graph/types.hpp"
#include "mclo/container/small_vector.hpp"
#include "mclo/container/span.hpp"
#include "mclo/debug/assert.hpp"
#include "mclo/platform/attributes.hpp"
#include "mclo/utility/expected.hpp"

#include <algorithm>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <limits>
#include <memory>
#include <memory_resource>
#include <ranges>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

namespace mclo
{
	namespace detail
	{
		template <typename Traits>
		struct static_node_tag
		{
		};

		template <typename Traits>
		struct static_edge_tag
		{
		};

		template <typename Traits>
		struct static_builder_node_tag
		{
		};

		template <typename IndexType, typename NodeHandle, typename EdgeHandle, typename Allocator, bool Enabled>
		struct static_reverse_csr_storage
		{
			static_reverse_csr_storage() noexcept = default;
			explicit static_reverse_csr_storage( const Allocator& ) noexcept
			{
			}
			static_reverse_csr_storage( const static_reverse_csr_storage&, const Allocator& ) noexcept
			{
			}
			static_reverse_csr_storage( static_reverse_csr_storage&&, const Allocator& ) noexcept
			{
			}
			void swap( static_reverse_csr_storage& ) noexcept
			{
			}
		};

		template <typename IndexType, typename NodeHandle, typename EdgeHandle, typename Allocator>
		struct static_reverse_csr_storage<IndexType, NodeHandle, EdgeHandle, Allocator, true>
		{
			template <typename T>
			using vec_t = std::vector<T, typename std::allocator_traits<Allocator>::template rebind_alloc<T>>;

			vec_t<IndexType> offsets;
			vec_t<NodeHandle> sources;
			vec_t<EdgeHandle> edge_ids;

			static_reverse_csr_storage() noexcept(
				std::is_nothrow_default_constructible_v<vec_t<IndexType>>
				&& std::is_nothrow_default_constructible_v<vec_t<NodeHandle>>
				&& std::is_nothrow_default_constructible_v<vec_t<EdgeHandle>>
			) = default;

			explicit static_reverse_csr_storage( const Allocator& alloc ) noexcept
				: offsets( typename std::allocator_traits<Allocator>::template rebind_alloc<IndexType>( alloc ) )
				, sources( typename std::allocator_traits<Allocator>::template rebind_alloc<NodeHandle>( alloc ) )
				, edge_ids( typename std::allocator_traits<Allocator>::template rebind_alloc<EdgeHandle>( alloc ) )
			{
			}

			static_reverse_csr_storage( const static_reverse_csr_storage& other, const Allocator& alloc )
				: offsets(
					  other.offsets,
					  typename std::allocator_traits<Allocator>::template rebind_alloc<IndexType>( alloc )
				  )
				, sources(
					  other.sources,
					  typename std::allocator_traits<Allocator>::template rebind_alloc<NodeHandle>( alloc )
				  )
				, edge_ids(
					  other.edge_ids,
					  typename std::allocator_traits<Allocator>::template rebind_alloc<EdgeHandle>( alloc )
				  )
			{
			}

			static_reverse_csr_storage( static_reverse_csr_storage&& other, const Allocator& alloc )
				: offsets(
					  std::move( other.offsets ),
					  typename std::allocator_traits<Allocator>::template rebind_alloc<IndexType>( alloc )
				  )
				, sources(
					  std::move( other.sources ),
					  typename std::allocator_traits<Allocator>::template rebind_alloc<NodeHandle>( alloc )
				  )
				, edge_ids(
					  std::move( other.edge_ids ),
					  typename std::allocator_traits<Allocator>::template rebind_alloc<EdgeHandle>( alloc )
				  )
			{
			}

			void swap( static_reverse_csr_storage& other ) noexcept
			{
				offsets.swap( other.offsets );
				sources.swap( other.sources );
				edge_ids.swap( other.edge_ids );
			}
		};

		template <typename EdgeEndpoints, typename EdgeHandle, typename Allocator, bool IsUndirected>
		struct static_undirected_edge_storage
		{
			static_undirected_edge_storage() noexcept = default;
			explicit static_undirected_edge_storage( const Allocator& ) noexcept
			{
			}
			static_undirected_edge_storage( const static_undirected_edge_storage&, const Allocator& ) noexcept
			{
			}
			static_undirected_edge_storage( static_undirected_edge_storage&&, const Allocator& ) noexcept
			{
			}
			void swap( static_undirected_edge_storage& ) noexcept
			{
			}
		};

		template <typename EdgeEndpoints, typename EdgeHandle, typename Allocator>
		struct static_undirected_edge_storage<EdgeEndpoints, EdgeHandle, Allocator, true>
		{
			template <typename T>
			using vec_t = std::vector<T, typename std::allocator_traits<Allocator>::template rebind_alloc<T>>;

			vec_t<EdgeHandle> half_edge_ids;
			vec_t<EdgeEndpoints> endpoints;

			static_undirected_edge_storage() noexcept(
				std::is_nothrow_default_constructible_v<vec_t<EdgeHandle>>
				&& std::is_nothrow_default_constructible_v<vec_t<EdgeEndpoints>>
			) = default;

			explicit static_undirected_edge_storage( const Allocator& alloc ) noexcept
				: half_edge_ids( typename std::allocator_traits<Allocator>::template rebind_alloc<EdgeHandle>( alloc ) )
				, endpoints( typename std::allocator_traits<Allocator>::template rebind_alloc<EdgeEndpoints>( alloc ) )
			{
			}

			static_undirected_edge_storage( const static_undirected_edge_storage& other, const Allocator& alloc )
				: half_edge_ids(
					  other.half_edge_ids,
					  typename std::allocator_traits<Allocator>::template rebind_alloc<EdgeHandle>( alloc )
				  )
				, endpoints(
					  other.endpoints,
					  typename std::allocator_traits<Allocator>::template rebind_alloc<EdgeEndpoints>( alloc )
				  )
			{
			}

			static_undirected_edge_storage( static_undirected_edge_storage&& other, const Allocator& alloc )
				: half_edge_ids(
					  std::move( other.half_edge_ids ),
					  typename std::allocator_traits<Allocator>::template rebind_alloc<EdgeHandle>( alloc )
				  )
				, endpoints(
					  std::move( other.endpoints ),
					  typename std::allocator_traits<Allocator>::template rebind_alloc<EdgeEndpoints>( alloc )
				  )
			{
			}

			void swap( static_undirected_edge_storage& other ) noexcept
			{
				half_edge_ids.swap( other.half_edge_ids );
				endpoints.swap( other.endpoints );
			}
		};

		template <typename IndexType, typename Allocator, bool IsAcyclic>
		struct static_level_storage
		{
			static_level_storage() noexcept = default;
			explicit static_level_storage( const Allocator& ) noexcept
			{
			}
			static_level_storage( const static_level_storage&, const Allocator& ) noexcept
			{
			}
			static_level_storage( static_level_storage&&, const Allocator& ) noexcept
			{
			}
			void swap( static_level_storage& ) noexcept
			{
			}
		};

		template <typename IndexType, typename Allocator>
		struct static_level_storage<IndexType, Allocator, true>
		{
			using alloc_type = typename std::allocator_traits<Allocator>::template rebind_alloc<IndexType>;
			std::vector<IndexType, alloc_type> offsets;

			static_level_storage() noexcept(
				std::is_nothrow_default_constructible_v<std::vector<IndexType, alloc_type>>
			) = default;

			explicit static_level_storage( const Allocator& alloc ) noexcept
				: offsets( alloc_type( alloc ) )
			{
			}

			static_level_storage( const static_level_storage& other, const Allocator& alloc )
				: offsets( other.offsets, alloc_type( alloc ) )
			{
			}

			static_level_storage( static_level_storage&& other, const Allocator& alloc )
				: offsets( std::move( other.offsets ), alloc_type( alloc ) )
			{
			}

			void swap( static_level_storage& other ) noexcept
			{
				offsets.swap( other.offsets );
			}
		};
	}

	/// @brief Concept validating a traits type passed to @ref basic_static_graph and @ref static_graph_builder.
	/// @tparam Traits The traits type to validate.
	template <typename Traits>
	concept static_graph_traits =
		requires {
			typename Traits::node_data_type;
			typename Traits::edge_data_type;
			typename Traits::index_type;
			typename Traits::allocator_type;
			{ Traits::kind } -> std::convertible_to<graph_kind>;
			{ Traits::edge_policy } -> std::convertible_to<graph_edge_policy>;
			{ Traits::store_reverse_edges } -> std::convertible_to<bool>;
		} && std::unsigned_integral<typename Traits::index_type> && !std::same_as<typename Traits::index_type, bool>
		&& ( std::is_void_v<typename Traits::node_data_type> || std::is_object_v<typename Traits::node_data_type> )
		&& ( std::is_void_v<typename Traits::edge_data_type> || std::is_object_v<typename Traits::edge_data_type> );

	/// @brief Default traits configuration for @ref basic_static_graph and @ref static_graph_builder.
	/// @tparam NodeData Payload type stored per node, or @c void to store no node data.
	/// @tparam EdgeData Payload type stored per edge, or @c void to store no edge data.
	/// @tparam Kind Topological kind of the graph.
	/// @tparam EdgePolicy Whether parallel edges and self-loops are permitted.
	/// @tparam StoreReverseEdges Whether directed/DAG static graphs store reverse CSC adjacency for @c in_neighbors and
	/// @c in_edges (ignored for undirected graphs).
	/// @tparam IndexType Unsigned integer index type used for CSR offsets and handles.
	/// @tparam Allocator Allocator type rebound internally for storage vectors.
	template <
		typename NodeData = void,
		typename EdgeData = void,
		graph_kind Kind = graph_kind::directed,
		graph_edge_policy EdgePolicy = graph_edge_policy::simple,
		bool StoreReverseEdges = Kind != graph_kind::undirected,
		std::unsigned_integral IndexType = std::uint32_t,
		typename Allocator = std::allocator<std::byte>>
	struct default_static_graph_traits
	{
		/// @brief Payload type stored per node (may be @c void).
		using node_data_type = NodeData;

		/// @brief Payload type stored per edge (may be @c void).
		using edge_data_type = EdgeData;

		/// @brief Unsigned integer index type used for CSR storage and handles.
		using index_type = IndexType;

		/// @brief Allocator type supplied to the graph.
		using allocator_type = Allocator;

		/// @brief Topological kind of the graph.
		static constexpr graph_kind kind = Kind;

		/// @brief Edge multiplicity policy of the graph.
		static constexpr graph_edge_policy edge_policy = EdgePolicy;

		/// @brief Whether reverse CSC adjacency arrays are stored for directed/DAG graphs.
		static constexpr bool store_reverse_edges = StoreReverseEdges;
	};

	template <static_graph_traits Traits = default_static_graph_traits<>>
	class static_graph_builder;

	/// @brief Immutable Compressed Sparse Row (CSR) graph container optimized for minimal memory and cache-dense
	/// traversal.
	/// @details Constructed once via @ref static_graph_builder or @ref freeze from a mutable @ref basic_graph. Topology
	/// cannot be modified after construction (payloads remain mutable), eliminating slot indirection, generation
	/// counters, and linked-list pointers. Adjacency queries return contiguous @ref mclo::span views directly over CSR
	/// buffers.
	///
	/// For @ref graph_kind::directed_acyclic, nodes are physically reordered in memory by topological wavefront level
	/// during @c build(), making dense indices @c 0..V-1 a valid topological order, @ref topological_rank @c O(1) with
	/// zero extra memory, and @ref levels precomputed for @c O(1) parallel stage dispatch.
	/// @tparam Traits Traits type satisfying @ref static_graph_traits.
	/// @see static_graph_builder
	/// @see freeze
	template <static_graph_traits Traits = default_static_graph_traits<>>
	class basic_static_graph
	{
		friend class static_graph_builder<Traits>;

	public:
		/// @brief Traits type configuring this graph.
		using traits_type = Traits;

		/// @brief Payload type stored per node (may be @c void).
		using node_data_type = typename Traits::node_data_type;

		/// @brief Payload type stored per edge (may be @c void).
		using edge_data_type = typename Traits::edge_data_type;

		/// @brief Unsigned integer type used for dense indices, sizes, and degrees.
		using size_type = typename Traits::index_type;

		/// @brief Allocator type supplied to the graph.
		using allocator_type = typename Traits::allocator_type;

		/// @brief Topological kind of this graph.
		static constexpr graph_kind kind = Traits::kind;

		/// @brief Edge multiplicity policy of this graph.
		static constexpr graph_edge_policy edge_policy = Traits::edge_policy;

		/// @brief @c true if edges are directed (@c directed or @c directed_acyclic).
		static constexpr bool is_directed = kind != graph_kind::undirected;

		/// @brief @c true if the graph enforces acyclicity (@c directed_acyclic).
		static constexpr bool is_acyclic = kind == graph_kind::directed_acyclic;

		/// @brief @c true if incoming edges (@c in_edges / @c in_neighbors / @c in_degree) are stored.
		static constexpr bool has_reverse_edges = is_directed && Traits::store_reverse_edges;

		/// @brief @c true if parallel edges between the same endpoints are permitted.
		static constexpr bool allows_parallel_edges = edge_policy == graph_edge_policy::multigraph;

		/// @brief @c true if self-loops @c (u, u) are permitted.
		static constexpr bool allows_self_loops = !is_acyclic && edge_policy == graph_edge_policy::multigraph;

		/// @brief @c true if nodes store payload data (@c node_data_type is not @c void).
		static constexpr bool has_node_data = !std::is_void_v<node_data_type>;

		/// @brief @c true if edges store payload data (@c edge_data_type is not @c void).
		static constexpr bool has_edge_data = !std::is_void_v<edge_data_type>;

		/// @brief Lightweight non-generational strongly typed handle identifying a node in this static graph.
		using node_handle = static_graph_handle<detail::static_node_tag<Traits>, size_type>;

		/// @brief Lightweight non-generational strongly typed handle identifying an edge in this static graph.
		using edge_handle = static_graph_handle<detail::static_edge_tag<Traits>, size_type>;

		/// @brief Pair of endpoint node handles for an edge.
		struct edge_endpoints
		{
			/// @brief First endpoint (source for directed and acyclic graphs).
			node_handle first;

			/// @brief Second endpoint (target for directed and acyclic graphs).
			node_handle second;

			[[nodiscard]] constexpr bool operator==( const edge_endpoints& other ) const noexcept = default;
		};

	private:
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

		template <typename T>
		using rebind_alloc_t = typename std::allocator_traits<allocator_type>::template rebind_alloc<T>;

		template <typename T>
		using rebind_vector_t = std::vector<T, rebind_alloc_t<T>>;

		using node_storage_type = detail::graph_payload_storage<node_data_type, allocator_type>;
		using edge_storage_type = detail::graph_payload_storage<edge_data_type, allocator_type>;
		using reverse_csr_type =
			detail::static_reverse_csr_storage<size_type, node_handle, edge_handle, allocator_type, has_reverse_edges>;
		using undirected_storage_type =
			detail::static_undirected_edge_storage<edge_endpoints, edge_handle, allocator_type, !is_directed>;
		using level_storage_type = detail::static_level_storage<size_type, allocator_type, is_acyclic>;

	public:
		/// @brief Constructs an empty static graph.
		basic_static_graph() noexcept( std::is_nothrow_default_constructible_v<allocator_type> )
			: basic_static_graph( allocator_type() )
		{
		}

		/// @brief Constructs an empty static graph using @p alloc.
		/// @param alloc Allocator to use for internal storage.
		explicit basic_static_graph( const allocator_type& alloc ) noexcept
			: m_offsets( rebind_alloc_t<size_type>( alloc ) )
			, m_targets( rebind_alloc_t<node_handle>( alloc ) )
			, m_reverse( alloc )
			, m_undirected( alloc )
			, m_levels( alloc )
			, m_node_data( alloc )
			, m_edge_data( alloc )
		{
		}

		/// @brief Copy-constructs a static graph.
		basic_static_graph( const basic_static_graph& ) = default;

		/// @brief Allocator-extended copy constructor.
		basic_static_graph( const basic_static_graph& other, const allocator_type& alloc )
			: m_offsets( other.m_offsets, rebind_alloc_t<size_type>( alloc ) )
			, m_targets( other.m_targets, rebind_alloc_t<node_handle>( alloc ) )
			, m_node_count( other.m_node_count )
			, m_edge_count( other.m_edge_count )
			, m_reverse( other.m_reverse, alloc )
			, m_undirected( other.m_undirected, alloc )
			, m_levels( other.m_levels, alloc )
			, m_node_data( other.m_node_data, alloc )
			, m_edge_data( other.m_edge_data, alloc )
		{
		}

		/// @brief Move-constructs a static graph.
		basic_static_graph( basic_static_graph&& ) noexcept = default;

		/// @brief Allocator-extended move constructor.
		basic_static_graph( basic_static_graph&& other, const allocator_type& alloc )
			: m_offsets( std::move( other.m_offsets ), rebind_alloc_t<size_type>( alloc ) )
			, m_targets( std::move( other.m_targets ), rebind_alloc_t<node_handle>( alloc ) )
			, m_node_count( std::exchange( other.m_node_count, 0 ) )
			, m_edge_count( std::exchange( other.m_edge_count, 0 ) )
			, m_reverse( std::move( other.m_reverse ), alloc )
			, m_undirected( std::move( other.m_undirected ), alloc )
			, m_levels( std::move( other.m_levels ), alloc )
			, m_node_data( std::move( other.m_node_data ), alloc )
			, m_edge_data( std::move( other.m_edge_data ), alloc )
		{
		}

		/// @brief Copy-assigns a static graph.
		basic_static_graph& operator=( const basic_static_graph& ) = default;

		/// @brief Move-assigns a static graph.
		basic_static_graph& operator=( basic_static_graph&& ) noexcept = default;

		/// @brief Returns the allocator associated with this graph.
		[[nodiscard]] allocator_type get_allocator() const noexcept
		{
			return allocator_type( m_offsets.get_allocator() );
		}

		// --- Counts & Validation ---

		/// @brief Returns the number of nodes in the graph.
		[[nodiscard]] size_type node_count() const noexcept
		{
			return m_node_count;
		}

		/// @brief Returns the number of edges in the graph.
		[[nodiscard]] size_type edge_count() const noexcept
		{
			return m_edge_count;
		}

		/// @brief Returns @c true if the graph contains no nodes.
		[[nodiscard]] bool empty() const noexcept
		{
			return m_node_count == 0;
		}

		/// @brief Returns @c true if the graph contains at least one edge.
		[[nodiscard]] bool has_edges() const noexcept
		{
			return m_edge_count != 0;
		}

		/// @brief Checks whether @p node is a valid handle for this graph.
		[[nodiscard]] bool is_valid( const node_handle node ) const noexcept
		{
			return node.index < m_node_count;
		}

		/// @brief Checks whether @p edge is a valid handle for this graph.
		[[nodiscard]] bool is_valid( const edge_handle edge ) const noexcept
		{
			return edge.index < m_edge_count;
		}

		/// @brief Returns the dense index in @c [0, node_count()) for valid @p node.
		/// @pre @c is_valid(node) is @c true.
		[[nodiscard]] size_type dense_index( const node_handle node ) const noexcept
		{
			MCLO_ASSERT( is_valid( node ), "Invalid static graph node handle", node.index, m_node_count );
			return node.index;
		}

		/// @brief Returns the dense index in @c [0, edge_count()) for valid @p edge.
		/// @pre @c is_valid(edge) is @c true.
		[[nodiscard]] size_type dense_index( const edge_handle edge ) const noexcept
		{
			MCLO_ASSERT( is_valid( edge ), "Invalid static graph edge handle", edge.index, m_edge_count );
			return edge.index;
		}

		/// @brief Returns the @c node_handle at dense index @p index.
		/// @pre @c index < node_count().
		[[nodiscard]] node_handle node_at_index( const size_type index ) const noexcept
		{
			MCLO_ASSERT( index < m_node_count, "Node dense index out of range", index, m_node_count );
			return node_handle{ index };
		}

		/// @brief Returns the @c edge_handle at dense index @p index.
		/// @pre @c index < edge_count().
		[[nodiscard]] edge_handle edge_at_index( const size_type index ) const noexcept
		{
			MCLO_ASSERT( index < m_edge_count, "Edge dense index out of range", index, m_edge_count );
			return edge_handle{ index };
		}

		/// @brief Returns the topological rank of @p node in a static DAG (equal to its dense index in @c O(1)).
		/// @pre @c is_valid(node) is @c true.
		[[nodiscard]] size_type topological_rank( const node_handle node ) const noexcept
			requires is_acyclic
		{
			return dense_index( node );
		}

		// --- Payload Access ---

		/// @brief Returns a mutable reference to the payload of @p node.
		/// @pre @c is_valid(node) is @c true.
		[[nodiscard]] node_reference operator[]( const node_handle node ) noexcept
			requires has_node_data
		{
			return m_node_data.data[ dense_index( node ) ];
		}

		/// @brief Returns a const reference to the payload of @p node.
		/// @pre @c is_valid(node) is @c true.
		[[nodiscard]] const_node_reference operator[]( const node_handle node ) const noexcept
			requires has_node_data
		{
			return m_node_data.data[ dense_index( node ) ];
		}

		/// @brief Looks up the payload of @p node, returning @c nullptr if invalid.
		[[nodiscard]] node_pointer lookup( const node_handle node ) noexcept
			requires has_node_data
		{
			return is_valid( node ) ? std::addressof( m_node_data.data[ node.index ] ) : nullptr;
		}

		/// @brief Looks up the payload of @p node, returning @c nullptr if invalid.
		[[nodiscard]] const_node_pointer lookup( const node_handle node ) const noexcept
			requires has_node_data
		{
			return is_valid( node ) ? std::addressof( m_node_data.data[ node.index ] ) : nullptr;
		}

		/// @brief Returns a contiguous span over all node payloads in dense index order (topological order for DAGs).
		[[nodiscard]] node_span node_data() noexcept
			requires has_node_data
		{
			return node_span( m_node_data.data.data(), m_node_data.data.size() );
		}

		/// @brief Returns a contiguous const span over all node payloads in dense index order.
		[[nodiscard]] const_node_span node_data() const noexcept
			requires has_node_data
		{
			return const_node_span( m_node_data.data.data(), m_node_data.data.size() );
		}

		/// @brief Returns a mutable reference to the payload of @p edge.
		/// @pre @c is_valid(edge) is @c true.
		[[nodiscard]] edge_reference operator[]( const edge_handle edge ) noexcept
			requires has_edge_data
		{
			return m_edge_data.data[ dense_index( edge ) ];
		}

		/// @brief Returns a const reference to the payload of @p edge.
		/// @pre @c is_valid(edge) is @c true.
		[[nodiscard]] const_edge_reference operator[]( const edge_handle edge ) const noexcept
			requires has_edge_data
		{
			return m_edge_data.data[ dense_index( edge ) ];
		}

		/// @brief Looks up the payload of @p edge, returning @c nullptr if invalid.
		[[nodiscard]] edge_pointer lookup( const edge_handle edge ) noexcept
			requires has_edge_data
		{
			return is_valid( edge ) ? std::addressof( m_edge_data.data[ edge.index ] ) : nullptr;
		}

		/// @brief Looks up the payload of @p edge, returning @c nullptr if invalid.
		[[nodiscard]] const_edge_pointer lookup( const edge_handle edge ) const noexcept
			requires has_edge_data
		{
			return is_valid( edge ) ? std::addressof( m_edge_data.data[ edge.index ] ) : nullptr;
		}

		/// @brief Returns a contiguous span over all edge payloads in dense index order.
		[[nodiscard]] edge_span edge_data() noexcept
			requires has_edge_data
		{
			return edge_span( m_edge_data.data.data(), m_edge_data.data.size() );
		}

		/// @brief Returns a contiguous const span over all edge payloads in dense index order.
		[[nodiscard]] const_edge_span edge_data() const noexcept
			requires has_edge_data
		{
			return const_edge_span( m_edge_data.data.data(), m_edge_data.data.size() );
		}

		// --- Topology Queries ---

		/// @brief Returns both endpoints of @p edge.
		/// @pre @c is_valid(edge) is @c true.
		[[nodiscard]] edge_endpoints endpoints( const edge_handle edge ) const noexcept
		{
			if constexpr ( is_directed )
			{
				return edge_endpoints{ source( edge ), target( edge ) };
			}
			else
			{
				return m_undirected.endpoints[ dense_index( edge ) ];
			}
		}

		/// @brief Returns the source node handle of directed @p edge.
		/// @pre @c is_valid(edge) is @c true.
		[[nodiscard]] node_handle source( const edge_handle edge ) const noexcept
			requires is_directed
		{
			const size_type idx = dense_index( edge );
			const auto it = std::upper_bound( m_offsets.begin() + 1, m_offsets.end(), idx );
			return node_handle{ static_cast<size_type>( ( it - m_offsets.begin() ) - 1 ) };
		}

		/// @brief Returns the target node handle of directed @p edge in @c O(1).
		/// @pre @c is_valid(edge) is @c true.
		[[nodiscard]] node_handle target( const edge_handle edge ) const noexcept
			requires is_directed
		{
			return m_targets[ dense_index( edge ) ];
		}

		/// @brief Returns the endpoint of @p edge opposite to @p node.
		/// @pre @p edge and @p node are valid, and @p node is an endpoint of @p edge.
		[[nodiscard]] node_handle opposite( const edge_handle edge, const node_handle node ) const noexcept
		{
			MCLO_ASSERT( is_valid( node ), "Invalid node handle" );
			if constexpr ( is_directed )
			{
				const node_handle dst = m_targets[ dense_index( edge ) ];
				if ( dst != node )
				{
					MCLO_DEBUG_ASSERT( source( edge ) == node, "Node is not an endpoint of edge" );
					return dst;
				}
				return source( edge );
			}
			else
			{
				const edge_endpoints ep = m_undirected.endpoints[ dense_index( edge ) ];
				MCLO_ASSERT( ep.first == node || ep.second == node, "Node is not an endpoint of edge" );
				return ep.first == node ? ep.second : ep.first;
			}
		}

		/// @brief Finds an edge connecting @p from and @p to using binary search over sorted CSR neighbor slices.
		/// @return Matching @c edge_handle, or a null @c edge_handle if none exists or either node is invalid.
		[[nodiscard]] edge_handle find_edge( const node_handle from, const node_handle to ) const noexcept
		{
			if ( !is_valid( from ) || !is_valid( to ) ) [[unlikely]]
			{
				return {};
			}

			if constexpr ( is_directed )
			{
				const size_type start = m_offsets[ from.index ];
				const size_type stop = m_offsets[ from.index + 1 ];
				const auto begin_it = m_targets.begin() + start;
				const auto end_it = m_targets.begin() + stop;
				const auto it = std::lower_bound( begin_it, end_it, to );
				if ( it != end_it && *it == to )
				{
					return edge_handle{ static_cast<size_type>( it - m_targets.begin() ) };
				}
				return {};
			}
			else
			{
				const node_handle scan = degree( from ) <= degree( to ) ? from : to;
				const node_handle other = scan == from ? to : from;
				const size_type start = m_offsets[ scan.index ];
				const size_type stop = m_offsets[ scan.index + 1 ];
				const auto begin_it = m_targets.begin() + start;
				const auto end_it = m_targets.begin() + stop;
				const auto it = std::lower_bound( begin_it, end_it, other );
				if ( it != end_it && *it == other )
				{
					return m_undirected.half_edge_ids[ static_cast<std::size_t>( it - m_targets.begin() ) ];
				}
				return {};
			}
		}

		/// @brief Checks whether at least one edge connects @p from and @p to.
		[[nodiscard]] bool has_edge( const node_handle from, const node_handle to ) const noexcept
		{
			return !find_edge( from, to ).is_null();
		}

		/// @brief Returns the number of outgoing edges from @p node in @c O(1).
		[[nodiscard]] size_type out_degree( const node_handle node ) const noexcept
			requires is_directed
		{
			const size_type idx = dense_index( node );
			return m_offsets[ idx + 1 ] - m_offsets[ idx ];
		}

		/// @brief Returns the number of incoming edges to @p node in @c O(1).
		[[nodiscard]] size_type in_degree( const node_handle node ) const noexcept
			requires has_reverse_edges
		{
			const size_type idx = dense_index( node );
			return m_reverse.offsets[ idx + 1 ] - m_reverse.offsets[ idx ];
		}

		/// @brief Returns the total degree of @p node.
		[[nodiscard]] size_type degree( const node_handle node ) const noexcept
			requires( !is_directed || has_reverse_edges )
		{
			if constexpr ( is_directed )
			{
				return out_degree( node ) + in_degree( node );
			}
			else
			{
				const size_type idx = dense_index( node );
				return m_offsets[ idx + 1 ] - m_offsets[ idx ];
			}
		}

		// --- Contiguous & Borrowed Ranges ---

		/// @brief Returns a random-access borrowed view over all node handles @c [0, node_count()).
		[[nodiscard]] static_handle_range<node_handle> nodes() const noexcept
		{
			return { 0, m_node_count };
		}

		/// @brief Returns a random-access borrowed view over all edge handles @c [0, edge_count()).
		[[nodiscard]] static_handle_range<edge_handle> edges() const noexcept
		{
			return { 0, m_edge_count };
		}

		/// @brief Returns a contiguous span of outgoing neighbor node handles for @p node.
		[[nodiscard]] mclo::span<const node_handle> out_neighbors( const node_handle node ) const noexcept
			requires is_directed
		{
			const size_type idx = dense_index( node );
			const size_type start = m_offsets[ idx ];
			const size_type stop = m_offsets[ idx + 1 ];
			return mclo::span<const node_handle>( m_targets.data() + start, stop - start );
		}

		/// @brief Returns a random-access borrowed view of outgoing edge handles for @p node.
		[[nodiscard]] static_handle_range<edge_handle> out_edges( const node_handle node ) const noexcept
			requires is_directed
		{
			const size_type idx = dense_index( node );
			return { m_offsets[ idx ], m_offsets[ idx + 1 ] };
		}

		/// @brief Returns a contiguous span of incoming neighbor node handles for @p node.
		[[nodiscard]] mclo::span<const node_handle> in_neighbors( const node_handle node ) const noexcept
			requires has_reverse_edges
		{
			const size_type idx = dense_index( node );
			const size_type start = m_reverse.offsets[ idx ];
			const size_type stop = m_reverse.offsets[ idx + 1 ];
			return mclo::span<const node_handle>( m_reverse.sources.data() + start, stop - start );
		}

		/// @brief Returns a contiguous span of incoming edge handles for @p node.
		[[nodiscard]] mclo::span<const edge_handle> in_edges( const node_handle node ) const noexcept
			requires has_reverse_edges
		{
			const size_type idx = dense_index( node );
			const size_type start = m_reverse.offsets[ idx ];
			const size_type stop = m_reverse.offsets[ idx + 1 ];
			return mclo::span<const edge_handle>( m_reverse.edge_ids.data() + start, stop - start );
		}

		/// @brief Returns a contiguous span of neighbor node handles adjacent to @p node in an undirected graph.
		[[nodiscard]] mclo::span<const node_handle> neighbors( const node_handle node ) const noexcept
			requires( !is_directed )
		{
			const size_type idx = dense_index( node );
			const size_type start = m_offsets[ idx ];
			const size_type stop = m_offsets[ idx + 1 ];
			return mclo::span<const node_handle>( m_targets.data() + start, stop - start );
		}

		/// @brief Returns a contiguous span of edge handles incident to @p node in an undirected graph.
		[[nodiscard]] mclo::span<const edge_handle> edges( const node_handle node ) const noexcept
			requires( !is_directed )
		{
			const size_type idx = dense_index( node );
			const size_type start = m_offsets[ idx ];
			const size_type stop = m_offsets[ idx + 1 ];
			return mclo::span<const edge_handle>( m_undirected.half_edge_ids.data() + start, stop - start );
		}

		/// @brief Returns a borrowed forward view of source nodes (@c in_degree == 0).
		[[nodiscard]] static_degree_zero_range<basic_static_graph, true> roots() const noexcept
			requires has_reverse_edges
		{
			return static_degree_zero_range<basic_static_graph, true>( this );
		}

		/// @brief Returns a borrowed forward view of sink nodes (@c out_degree == 0).
		[[nodiscard]] static_degree_zero_range<basic_static_graph, false> leaves() const noexcept
			requires is_directed
		{
			return static_degree_zero_range<basic_static_graph, false>( this );
		}

		/// @brief Returns a random-access borrowed view over all nodes in topological order (equal to @ref nodes()).
		[[nodiscard]] static_handle_range<node_handle> topological_order() const noexcept
			requires is_acyclic
		{
			return nodes();
		}

		/// @brief Returns the number of precomputed parallel wavefront levels in this static DAG.
		[[nodiscard]] size_type level_count() const noexcept
			requires is_acyclic
		{
			return m_levels.offsets.size() <= 1 ? size_type{ 0 }
												: static_cast<size_type>( m_levels.offsets.size() - 1 );
		}

		/// @brief Returns a random-access borrowed view of node handles at precomputed parallel wavefront
		/// @p level_index.
		/// @pre @c level_index < level_count().
		[[nodiscard]] static_handle_range<node_handle> level( const size_type level_index ) const noexcept
			requires is_acyclic
		{
			MCLO_ASSERT(
				level_index < level_count(), "Wavefront level index out of range", level_index, level_count()
			);
			return { m_levels.offsets[ level_index ], m_levels.offsets[ level_index + 1 ] };
		}

		/// @brief Returns a random-access borrowed view over all precomputed parallel wavefront levels.
		[[nodiscard]] static_levels_range<basic_static_graph> levels() const noexcept
			requires is_acyclic
		{
			return static_levels_range<basic_static_graph>( this );
		}

		/// @brief Swaps this static graph with @p other.
		void swap( basic_static_graph& other ) noexcept
		{
			using std::swap;
			m_offsets.swap( other.m_offsets );
			m_targets.swap( other.m_targets );
			swap( m_node_count, other.m_node_count );
			swap( m_edge_count, other.m_edge_count );
			m_reverse.swap( other.m_reverse );
			m_undirected.swap( other.m_undirected );
			m_levels.swap( other.m_levels );
			m_node_data.swap( other.m_node_data );
			m_edge_data.swap( other.m_edge_data );
		}

		/// @brief ADL swap overload for @ref basic_static_graph.
		friend void swap( basic_static_graph& lhs, basic_static_graph& rhs ) noexcept
		{
			lhs.swap( rhs );
		}

	private:
		rebind_vector_t<size_type> m_offsets;
		rebind_vector_t<node_handle> m_targets;
		size_type m_node_count = 0;
		size_type m_edge_count = 0;

		MCLO_NO_UNIQUE_ADDRESS reverse_csr_type m_reverse;
		MCLO_NO_UNIQUE_ADDRESS undirected_storage_type m_undirected;
		MCLO_NO_UNIQUE_ADDRESS level_storage_type m_levels;
		MCLO_NO_UNIQUE_ADDRESS node_storage_type m_node_data;
		MCLO_NO_UNIQUE_ADDRESS edge_storage_type m_edge_data;
	};

	/// @brief One-shot builder for constructing an immutable @ref basic_static_graph directly in CSR layout.
	/// @details Declares nodes and edges into flat staging vectors, then validates constraints and packs everything in
	/// a single @c O(V + E) pass during @ref build(). For @ref graph_kind::directed_acyclic, @ref build() runs Kahn's
	/// algorithm once, detects cycles, physically reorders nodes by parallel wavefront level, and populates precomputed
	/// level offsets.
	/// @tparam Traits Traits type satisfying @ref static_graph_traits.
	template <static_graph_traits Traits>
	class static_graph_builder
	{
	public:
		/// @brief Built immutable graph type.
		using graph_type = basic_static_graph<Traits>;

		/// @brief Payload type stored per node (may be @c void).
		using node_data_type = typename graph_type::node_data_type;

		/// @brief Payload type stored per edge (may be @c void).
		using edge_data_type = typename graph_type::edge_data_type;

		/// @brief Unsigned integer index type.
		using size_type = typename graph_type::size_type;

		/// @brief Allocator type.
		using allocator_type = typename graph_type::allocator_type;

		/// @brief Final node handle type of the built graph.
		using node_handle = typename graph_type::node_handle;

		/// @brief Final edge handle type of the built graph.
		using edge_handle = typename graph_type::edge_handle;

		/// @brief Distinct pre-build node identifier returned by @ref add_node / @ref emplace_node.
		/// @details Kept distinct from @c graph_type::node_handle so pre-permutation builder IDs cannot accidentally
		/// index a topologically reordered static DAG.
		using node_id = static_graph_handle<detail::static_builder_node_tag<Traits>, size_type>;

		static constexpr bool is_directed = graph_type::is_directed;
		static constexpr bool is_acyclic = graph_type::is_acyclic;
		static constexpr bool has_reverse_edges = graph_type::has_reverse_edges;
		static constexpr bool allows_parallel_edges = graph_type::allows_parallel_edges;
		static constexpr bool allows_self_loops = graph_type::allows_self_loops;
		static constexpr bool has_node_data = graph_type::has_node_data;
		static constexpr bool has_edge_data = graph_type::has_edge_data;

	private:
		struct pending_edge
		{
			size_type from;
			size_type to;
		};

		template <typename T>
		using rebind_alloc_t = typename std::allocator_traits<allocator_type>::template rebind_alloc<T>;

		template <typename T>
		using rebind_vector_t = std::vector<T, rebind_alloc_t<T>>;

		static constexpr size_type max_entries = std::numeric_limits<size_type>::max();

	public:
		/// @brief Constructs an empty builder.
		static_graph_builder() noexcept( std::is_nothrow_default_constructible_v<allocator_type> )
			: static_graph_builder( allocator_type() )
		{
		}

		/// @brief Constructs an empty builder using @p alloc.
		explicit static_graph_builder( const allocator_type& alloc ) noexcept
			: m_edges( rebind_alloc_t<pending_edge>( alloc ) )
			, m_node_data( alloc )
			, m_edge_data( alloc )
		{
		}

		/// @brief Returns the allocator associated with this builder.
		[[nodiscard]] allocator_type get_allocator() const noexcept
		{
			return allocator_type( m_edges.get_allocator() );
		}

		/// @brief Returns the number of declared nodes.
		[[nodiscard]] size_type node_count() const noexcept
		{
			return m_node_count;
		}

		/// @brief Returns the number of declared edges.
		[[nodiscard]] size_type edge_count() const noexcept
		{
			return static_cast<size_type>( m_edges.size() );
		}

		/// @brief Reserves staging capacity for @p nodes nodes and @p edges edges.
		void reserve( const size_type nodes, const size_type edges )
		{
			if constexpr ( has_node_data )
			{
				m_node_data.data.reserve( nodes );
			}
			m_edges.reserve( edges );
			if constexpr ( has_edge_data )
			{
				m_edge_data.data.reserve( edges );
			}
		}

		/// @brief Clears all declared nodes and edges while keeping staging buffer capacity for reuse.
		void clear() noexcept
		{
			m_node_count = 0;
			m_edges.clear();
			if constexpr ( has_node_data )
			{
				m_node_data.data.clear();
			}
			if constexpr ( has_edge_data )
			{
				m_edge_data.data.clear();
			}
		}

		/// @brief Declares a node (void or default-constructed payload).
		/// @return Pre-build @c node_id for declaring edges.
		/// @throws std::length_error If node count reaches @c IndexType maximum.
		[[nodiscard]] node_id add_node()
			requires( !has_node_data || std::default_initializable<node_data_type> )
		{
			if constexpr ( has_node_data )
			{
				return emplace_node();
			}
			else
			{
				if ( m_node_count >= max_entries ) [[unlikely]]
				{
					throw std::length_error( "Static graph node count exceeds index capacity" );
				}
				return node_id{ m_node_count++ };
			}
		}

		/// @brief Declares a node by copying @p value.
		template <typename U = node_data_type>
			requires( has_node_data && std::same_as<U, node_data_type> && std::copy_constructible<U> )
		[[nodiscard]] node_id add_node( const U& value )
		{
			return emplace_node( value );
		}

		/// @brief Declares a node by moving @p value.
		template <typename U = node_data_type>
			requires( has_node_data && std::same_as<U, node_data_type> && std::move_constructible<U> )
		[[nodiscard]] node_id add_node( U&& value )
		{
			return emplace_node( std::move( value ) );
		}

		/// @brief Declares a node by constructing its payload in-place from @p args.
		template <typename... Args>
			requires( has_node_data && std::constructible_from<node_data_type, Args...> )
		[[nodiscard]] node_id emplace_node( Args&&... args )
		{
			if ( m_node_count >= max_entries ) [[unlikely]]
			{
				throw std::length_error( "Static graph node count exceeds index capacity" );
			}
			m_node_data.data.emplace_back( std::forward<Args>( args )... );
			return node_id{ m_node_count++ };
		}

		/// @brief Declares an edge between @p from and @p to (void or default-constructed payload).
		void add_edge( const node_id from, const node_id to )
			requires( !has_edge_data || std::default_initializable<edge_data_type> )
		{
			if constexpr ( has_edge_data )
			{
				emplace_edge( from, to );
			}
			else
			{
				m_edges.push_back( pending_edge{ from.index, to.index } );
			}
		}

		/// @brief Declares an edge with copied payload @p value.
		template <typename U = edge_data_type>
			requires( has_edge_data && std::same_as<U, edge_data_type> && std::copy_constructible<U> )
		void add_edge( const node_id from, const node_id to, const U& value )
		{
			emplace_edge( from, to, value );
		}

		/// @brief Declares an edge with moved payload @p value.
		template <typename U = edge_data_type>
			requires( has_edge_data && std::same_as<U, edge_data_type> && std::move_constructible<U> )
		void add_edge( const node_id from, const node_id to, U&& value )
		{
			emplace_edge( from, to, std::move( value ) );
		}

		/// @brief Declares an edge by constructing its payload in-place from @p args.
		template <typename... Args>
			requires( has_edge_data && std::constructible_from<edge_data_type, Args...> )
		void emplace_edge( const node_id from, const node_id to, Args&&... args )
		{
			m_edge_data.data.emplace_back( std::forward<Args>( args )... );
			try
			{
				m_edges.push_back( pending_edge{ from.index, to.index } );
			}
			catch ( ... )
			{
				m_edge_data.data.pop_back();
				throw;
			}
		}

		/// @brief Validates all declared nodes and edges and builds the immutable CSR graph, moving payloads out of the
		/// builder.
		/// @return Built @ref basic_static_graph on success, or @ref graph_error on constraint violation.
		[[nodiscard]] expected<graph_type, graph_error> build() &&
		{
			if constexpr ( is_acyclic )
			{
				return build_dag( {} );
			}
			else if constexpr ( is_directed )
			{
				return build_directed();
			}
			else
			{
				return build_undirected();
			}
		}

		/// @brief Validates and builds a static DAG, optionally writing the mapping @c remapped_nodes_out[id.index] ->
		/// final @c node_handle after topological wavefront reordering.
		/// @param remapped_nodes_out Optional caller-owned span of size @c >= node_count() receiving remapped handles.
		/// @return Built static DAG on success, or @ref graph_error on constraint violation.
		[[nodiscard]] expected<graph_type, graph_error> build( const mclo::span<node_handle> remapped_nodes_out ) &&
			requires is_acyclic
		{
			return build_dag( remapped_nodes_out );
		}

	private:
		[[nodiscard]] expected<void, graph_error> validate_basic_edges() const noexcept
		{
			const std::size_t e_count = m_edges.size();
			if ( e_count >= max_entries )
			{
				return unexpected( graph_error::capacity_exceeded );
			}

			if constexpr ( !is_directed )
			{
				std::size_t half_edges = 0;
				for ( const pending_edge& e : m_edges )
				{
					if ( e.from >= m_node_count || e.to >= m_node_count )
					{
						return unexpected( graph_error::invalid_node );
					}
					if constexpr ( !allows_self_loops )
					{
						if ( e.from == e.to )
						{
							return unexpected( graph_error::self_loop );
						}
					}
					half_edges += e.from == e.to ? 1 : 2;
				}
				if ( half_edges >= max_entries )
				{
					return unexpected( graph_error::capacity_exceeded );
				}
			}
			else
			{
				for ( const pending_edge& e : m_edges )
				{
					if ( e.from >= m_node_count || e.to >= m_node_count )
					{
						return unexpected( graph_error::invalid_node );
					}
					if constexpr ( !allows_self_loops )
					{
						if ( e.from == e.to )
						{
							return unexpected( graph_error::self_loop );
						}
					}
				}
			}
			return {};
		}

		[[nodiscard]] expected<graph_type, graph_error> build_directed_from_edges(
			const mclo::span<const pending_edge> edges,
			const mclo::span<const size_type> new_to_old_nodes,
			const mclo::span<const size_type> level_offsets
		)
		{
			const size_type v_count = m_node_count;
			const size_type e_count = static_cast<size_type>( edges.size() );
			const allocator_type alloc = get_allocator();

			graph_type result( alloc );
			result.m_node_count = v_count;
			result.m_edge_count = e_count;
			result.m_offsets.assign( static_cast<std::size_t>( v_count ) + 1, 0 );

			for ( const pending_edge& e : edges )
			{
				++result.m_offsets[ static_cast<std::size_t>( e.from ) + 1 ];
			}
			for ( size_type i = 1; i <= v_count; ++i )
			{
				result.m_offsets[ i ] += result.m_offsets[ i - 1 ];
			}

			// Bucket original edge indices by source so we can sort per-node slices and detect duplicates before moving
			// EdgeData.
			mclo::small_vector<size_type, 64> cursors( result.m_offsets.begin(), result.m_offsets.begin() + v_count );
			mclo::small_vector<size_type, 64> csr_to_pending( static_cast<std::uint32_t>( e_count ) );
			for ( size_type i = 0; i < e_count; ++i )
			{
				const size_type pos = cursors[ edges[ i ].from ]++;
				csr_to_pending[ pos ] = i;
			}

			// Sort each source's outgoing edge slice by target for O(log deg) find_edge and duplicate detection.
			for ( size_type u = 0; u < v_count; ++u )
			{
				const size_type start = result.m_offsets[ u ];
				const size_type stop = result.m_offsets[ u + 1 ];
				if ( stop - start <= 1 )
				{
					continue;
				}
				std::sort(
					csr_to_pending.begin() + start,
					csr_to_pending.begin() + stop,
					[ &edges ]( const size_type a, const size_type b ) noexcept {
						return edges[ a ].to < edges[ b ].to;
					}
				);
				if constexpr ( !allows_parallel_edges )
				{
					for ( size_type pos = start + 1; pos < stop; ++pos )
					{
						if ( edges[ csr_to_pending[ pos - 1 ] ].to == edges[ csr_to_pending[ pos ] ].to )
						{
							return unexpected( graph_error::duplicate_edge );
						}
					}
				}
			}

			// All validation succeeded â€” populate CSR arrays and move payloads.
			result.m_targets.resize( e_count );
			for ( size_type pos = 0; pos < e_count; ++pos )
			{
				result.m_targets[ pos ] = node_handle{ edges[ csr_to_pending[ pos ] ].to };
			}

			if constexpr ( has_reverse_edges )
			{
				result.m_reverse.offsets.assign( static_cast<std::size_t>( v_count ) + 1, 0 );
				for ( size_type pos = 0; pos < e_count; ++pos )
				{
					++result.m_reverse.offsets[ static_cast<std::size_t>( result.m_targets[ pos ].index ) + 1 ];
				}
				for ( size_type i = 1; i <= v_count; ++i )
				{
					result.m_reverse.offsets[ i ] += result.m_reverse.offsets[ i - 1 ];
				}

				mclo::small_vector<size_type, 64> in_cursors(
					result.m_reverse.offsets.begin(), result.m_reverse.offsets.begin() + v_count
				);
				result.m_reverse.sources.resize( e_count );
				result.m_reverse.edge_ids.resize( e_count );

				// Walking u = 0..V-1 populates every node's incoming sources already in ascending source order!
				for ( size_type u = 0; u < v_count; ++u )
				{
					const size_type start = result.m_offsets[ u ];
					const size_type stop = result.m_offsets[ u + 1 ];
					for ( size_type edge_idx = start; edge_idx < stop; ++edge_idx )
					{
						const size_type dst = result.m_targets[ edge_idx ].index;
						const size_type in_pos = in_cursors[ dst ]++;
						result.m_reverse.sources[ in_pos ] = node_handle{ u };
						result.m_reverse.edge_ids[ in_pos ] = edge_handle{ edge_idx };
					}
				}
			}

			if constexpr ( is_acyclic )
			{
				result.m_levels.offsets.assign( level_offsets.begin(), level_offsets.end() );
			}

			if constexpr ( has_node_data )
			{
				if ( new_to_old_nodes.empty() )
				{
					result.m_node_data.data = std::move( m_node_data.data );
				}
				else
				{
					result.m_node_data.data.reserve( v_count );
					for ( const size_type old_idx : new_to_old_nodes )
					{
						result.m_node_data.data.push_back( std::move( m_node_data.data[ old_idx ] ) );
					}
				}
			}

			if constexpr ( has_edge_data )
			{
				result.m_edge_data.data.reserve( e_count );
				for ( size_type pos = 0; pos < e_count; ++pos )
				{
					result.m_edge_data.data.push_back( std::move( m_edge_data.data[ csr_to_pending[ pos ] ] ) );
				}
			}

			clear();
			return result;
		}

		[[nodiscard]] expected<graph_type, graph_error> build_directed()
			requires( is_directed && !is_acyclic )
		{
			if ( auto valid = validate_basic_edges(); !valid )
			{
				return unexpected( valid.error() );
			}
			return build_directed_from_edges(
				mclo::span<const pending_edge>( m_edges.data(), m_edges.size() ), {}, {}
			);
		}

		[[nodiscard]] expected<graph_type, graph_error> build_dag( const mclo::span<node_handle> remapped_nodes_out )
			requires is_acyclic
		{
			if ( auto valid = validate_basic_edges(); !valid )
			{
				return unexpected( valid.error() );
			}

			const size_type v_count = m_node_count;
			const size_type e_count = static_cast<size_type>( m_edges.size() );
			if ( !remapped_nodes_out.empty() )
			{
				MCLO_ASSERT(
					remapped_nodes_out.size() >= v_count,
					"remapped_nodes_out span smaller than node_count()",
					remapped_nodes_out.size(),
					v_count
				);
			}

			if ( v_count == 0 )
			{
				const size_type zero = 0;
				return build_directed_from_edges( {}, {}, mclo::span<const size_type>( &zero, 1 ) );
			}

			// Build lightweight temporary forward CSR to run Kahn's wavefront pass in O(V + E).
			mclo::small_vector<size_type, 64> tmp_offsets( static_cast<std::uint32_t>( v_count ) + 1, 0 );
			mclo::small_vector<size_type, 64> remaining_in( static_cast<std::uint32_t>( v_count ), 0 );
			for ( const pending_edge& e : m_edges )
			{
				++tmp_offsets[ static_cast<std::uint32_t>( e.from ) + 1 ];
				++remaining_in[ e.to ];
			}
			for ( size_type i = 1; i <= v_count; ++i )
			{
				tmp_offsets[ i ] += tmp_offsets[ i - 1 ];
			}

			mclo::small_vector<size_type, 64> tmp_cursors( tmp_offsets.begin(), tmp_offsets.begin() + v_count );
			mclo::small_vector<size_type, 64> tmp_targets( static_cast<std::uint32_t>( e_count ) );
			for ( const pending_edge& e : m_edges )
			{
				tmp_targets[ tmp_cursors[ e.from ]++ ] = e.to;
			}

			mclo::small_vector<size_type, 64> current_level;
			mclo::small_vector<size_type, 64> next_level;
			for ( size_type i = 0; i < v_count; ++i )
			{
				if ( remaining_in[ i ] == 0 )
				{
					current_level.push_back( i );
				}
			}

			mclo::small_vector<size_type, 64> old_to_new( static_cast<std::uint32_t>( v_count ), 0 );
			mclo::small_vector<size_type, 64> new_to_old;
			new_to_old.reserve( static_cast<std::uint32_t>( v_count ) );
			mclo::small_vector<size_type, 32> level_offsets;
			level_offsets.push_back( 0 );

			size_type next_new_id = 0;
			while ( !current_level.empty() )
			{
				next_level.clear();
				for ( const size_type old_u : current_level )
				{
					old_to_new[ old_u ] = next_new_id++;
					new_to_old.push_back( old_u );
					const size_type start = tmp_offsets[ old_u ];
					const size_type stop = tmp_offsets[ old_u + 1 ];
					for ( size_type pos = start; pos < stop; ++pos )
					{
						const size_type old_v = tmp_targets[ pos ];
						if ( --remaining_in[ old_v ] == 0 )
						{
							next_level.push_back( old_v );
						}
					}
				}
				level_offsets.push_back( next_new_id );
				current_level.swap( next_level );
			}

			if ( next_new_id != v_count )
			{
				return unexpected( graph_error::cycle_detected );
			}

			mclo::small_vector<pending_edge, 64> remapped_edges;
			remapped_edges.reserve( static_cast<std::uint32_t>( e_count ) );
			for ( const pending_edge& e : m_edges )
			{
				remapped_edges.push_back( pending_edge{ old_to_new[ e.from ], old_to_new[ e.to ] } );
			}

			auto built = build_directed_from_edges(
				mclo::span<const pending_edge>( remapped_edges.data(), remapped_edges.size() ),
				mclo::span<const size_type>( new_to_old.data(), new_to_old.size() ),
				mclo::span<const size_type>( level_offsets.data(), level_offsets.size() )
			);
			if ( built && !remapped_nodes_out.empty() )
			{
				for ( size_type old_u = 0; old_u < v_count; ++old_u )
				{
					remapped_nodes_out[ old_u ] = node_handle{ old_to_new[ old_u ] };
				}
			}
			return built;
		}

		[[nodiscard]] expected<graph_type, graph_error> build_undirected()
			requires( !is_directed )
		{
			if ( auto valid = validate_basic_edges(); !valid )
			{
				return unexpected( valid.error() );
			}

			const size_type v_count = m_node_count;
			const size_type e_count = static_cast<size_type>( m_edges.size() );
			const allocator_type alloc = get_allocator();

			graph_type result( alloc );
			result.m_node_count = v_count;
			result.m_edge_count = e_count;
			result.m_offsets.assign( static_cast<std::size_t>( v_count ) + 1, 0 );

			for ( const pending_edge& e : m_edges )
			{
				++result.m_offsets[ static_cast<std::size_t>( e.from ) + 1 ];
				if ( e.from != e.to )
				{
					++result.m_offsets[ static_cast<std::size_t>( e.to ) + 1 ];
				}
			}
			for ( size_type i = 1; i <= v_count; ++i )
			{
				result.m_offsets[ i ] += result.m_offsets[ i - 1 ];
			}

			const size_type half_count = result.m_offsets[ v_count ];
			struct half_entry
			{
				size_type neighbor;
				size_type edge_idx;
			};

			mclo::small_vector<size_type, 64> cursors( result.m_offsets.begin(), result.m_offsets.begin() + v_count );
			mclo::small_vector<half_entry, 64> halves( static_cast<std::uint32_t>( half_count ) );
			for ( size_type i = 0; i < e_count; ++i )
			{
				const pending_edge& e = m_edges[ i ];
				halves[ cursors[ e.from ]++ ] = half_entry{ e.to, i };
				if ( e.from != e.to )
				{
					halves[ cursors[ e.to ]++ ] = half_entry{ e.from, i };
				}
			}

			for ( size_type u = 0; u < v_count; ++u )
			{
				const size_type start = result.m_offsets[ u ];
				const size_type stop = result.m_offsets[ u + 1 ];
				if ( stop - start <= 1 )
				{
					continue;
				}
				std::sort(
					halves.begin() + start,
					halves.begin() + stop,
					[]( const half_entry a, const half_entry b ) noexcept { return a.neighbor < b.neighbor; }
				);
				if constexpr ( !allows_parallel_edges )
				{
					for ( size_type pos = start + 1; pos < stop; ++pos )
					{
						if ( halves[ pos - 1 ].neighbor == halves[ pos ].neighbor )
						{
							return unexpected( graph_error::duplicate_edge );
						}
					}
				}
			}

			result.m_targets.resize( half_count );
			result.m_undirected.half_edge_ids.resize( half_count );
			for ( size_type pos = 0; pos < half_count; ++pos )
			{
				result.m_targets[ pos ] = node_handle{ halves[ pos ].neighbor };
				result.m_undirected.half_edge_ids[ pos ] = edge_handle{ halves[ pos ].edge_idx };
			}

			result.m_undirected.endpoints.reserve( e_count );
			for ( const pending_edge& e : m_edges )
			{
				result.m_undirected.endpoints.push_back(
					typename graph_type::edge_endpoints{ node_handle{ e.from }, node_handle{ e.to } }
				);
			}

			if constexpr ( has_node_data )
			{
				result.m_node_data.data = std::move( m_node_data.data );
			}
			if constexpr ( has_edge_data )
			{
				result.m_edge_data.data = std::move( m_edge_data.data );
			}

			clear();
			return result;
		}

		size_type m_node_count = 0;
		rebind_vector_t<pending_edge> m_edges;
		MCLO_NO_UNIQUE_ADDRESS detail::graph_payload_storage<node_data_type, allocator_type> m_node_data;
		MCLO_NO_UNIQUE_ADDRESS detail::graph_payload_storage<edge_data_type, allocator_type> m_edge_data;
	};

	/// @brief Simple immutable undirected CSR graph.
	template <typename NodeData = void, typename EdgeData = void, typename Allocator = std::allocator<std::byte>>
	using static_undirected_graph = basic_static_graph<default_static_graph_traits<
		NodeData,
		EdgeData,
		graph_kind::undirected,
		graph_edge_policy::simple,
		false,
		std::uint32_t,
		Allocator>>;

	/// @brief Builder for @ref static_undirected_graph.
	template <typename NodeData = void, typename EdgeData = void, typename Allocator = std::allocator<std::byte>>
	using static_undirected_graph_builder = static_graph_builder<default_static_graph_traits<
		NodeData,
		EdgeData,
		graph_kind::undirected,
		graph_edge_policy::simple,
		false,
		std::uint32_t,
		Allocator>>;

	/// @brief Immutable undirected CSR multigraph.
	template <typename NodeData = void, typename EdgeData = void, typename Allocator = std::allocator<std::byte>>
	using static_undirected_multigraph = basic_static_graph<default_static_graph_traits<
		NodeData,
		EdgeData,
		graph_kind::undirected,
		graph_edge_policy::multigraph,
		false,
		std::uint32_t,
		Allocator>>;

	/// @brief Builder for @ref static_undirected_multigraph.
	template <typename NodeData = void, typename EdgeData = void, typename Allocator = std::allocator<std::byte>>
	using static_undirected_multigraph_builder = static_graph_builder<default_static_graph_traits<
		NodeData,
		EdgeData,
		graph_kind::undirected,
		graph_edge_policy::multigraph,
		false,
		std::uint32_t,
		Allocator>>;

	/// @brief Simple immutable directed CSR graph (with reverse CSC adjacency by default).
	template <typename NodeData = void, typename EdgeData = void, typename Allocator = std::allocator<std::byte>>
	using static_directed_graph = basic_static_graph<default_static_graph_traits<
		NodeData,
		EdgeData,
		graph_kind::directed,
		graph_edge_policy::simple,
		true,
		std::uint32_t,
		Allocator>>;

	/// @brief Builder for @ref static_directed_graph.
	template <typename NodeData = void, typename EdgeData = void, typename Allocator = std::allocator<std::byte>>
	using static_directed_graph_builder = static_graph_builder<default_static_graph_traits<
		NodeData,
		EdgeData,
		graph_kind::directed,
		graph_edge_policy::simple,
		true,
		std::uint32_t,
		Allocator>>;

	/// @brief Immutable directed CSR multigraph (with reverse CSC adjacency by default).
	template <typename NodeData = void, typename EdgeData = void, typename Allocator = std::allocator<std::byte>>
	using static_directed_multigraph = basic_static_graph<default_static_graph_traits<
		NodeData,
		EdgeData,
		graph_kind::directed,
		graph_edge_policy::multigraph,
		true,
		std::uint32_t,
		Allocator>>;

	/// @brief Builder for @ref static_directed_multigraph.
	template <typename NodeData = void, typename EdgeData = void, typename Allocator = std::allocator<std::byte>>
	using static_directed_multigraph_builder = static_graph_builder<default_static_graph_traits<
		NodeData,
		EdgeData,
		graph_kind::directed,
		graph_edge_policy::multigraph,
		true,
		std::uint32_t,
		Allocator>>;

	/// @brief Simple immutable directed acyclic CSR graph with wavefront-ordered nodes and precomputed levels.
	template <typename NodeData = void, typename EdgeData = void, typename Allocator = std::allocator<std::byte>>
	using static_directed_acyclic_graph = basic_static_graph<default_static_graph_traits<
		NodeData,
		EdgeData,
		graph_kind::directed_acyclic,
		graph_edge_policy::simple,
		true,
		std::uint32_t,
		Allocator>>;

	/// @brief Builder for @ref static_directed_acyclic_graph.
	template <typename NodeData = void, typename EdgeData = void, typename Allocator = std::allocator<std::byte>>
	using static_directed_acyclic_graph_builder = static_graph_builder<default_static_graph_traits<
		NodeData,
		EdgeData,
		graph_kind::directed_acyclic,
		graph_edge_policy::simple,
		true,
		std::uint32_t,
		Allocator>>;

	/// @brief Immutable directed acyclic CSR multigraph with wavefront-ordered nodes and precomputed levels.
	template <typename NodeData = void, typename EdgeData = void, typename Allocator = std::allocator<std::byte>>
	using static_directed_acyclic_multigraph = basic_static_graph<default_static_graph_traits<
		NodeData,
		EdgeData,
		graph_kind::directed_acyclic,
		graph_edge_policy::multigraph,
		true,
		std::uint32_t,
		Allocator>>;

	/// @brief Builder for @ref static_directed_acyclic_multigraph.
	template <typename NodeData = void, typename EdgeData = void, typename Allocator = std::allocator<std::byte>>
	using static_directed_acyclic_multigraph_builder = static_graph_builder<default_static_graph_traits<
		NodeData,
		EdgeData,
		graph_kind::directed_acyclic,
		graph_edge_policy::multigraph,
		true,
		std::uint32_t,
		Allocator>>;

	namespace pmr
	{
		/// @brief Polymorphic-allocator alias for @ref mclo::static_undirected_graph.
		template <typename NodeData = void, typename EdgeData = void>
		using static_undirected_graph =
			mclo::static_undirected_graph<NodeData, EdgeData, std::pmr::polymorphic_allocator<std::byte>>;

		/// @brief Polymorphic-allocator alias for @ref mclo::static_undirected_graph_builder.
		template <typename NodeData = void, typename EdgeData = void>
		using static_undirected_graph_builder =
			mclo::static_undirected_graph_builder<NodeData, EdgeData, std::pmr::polymorphic_allocator<std::byte>>;

		/// @brief Polymorphic-allocator alias for @ref mclo::static_undirected_multigraph.
		template <typename NodeData = void, typename EdgeData = void>
		using static_undirected_multigraph =
			mclo::static_undirected_multigraph<NodeData, EdgeData, std::pmr::polymorphic_allocator<std::byte>>;

		/// @brief Polymorphic-allocator alias for @ref mclo::static_undirected_multigraph_builder.
		template <typename NodeData = void, typename EdgeData = void>
		using static_undirected_multigraph_builder =
			mclo::static_undirected_multigraph_builder<NodeData, EdgeData, std::pmr::polymorphic_allocator<std::byte>>;

		/// @brief Polymorphic-allocator alias for @ref mclo::static_directed_graph.
		template <typename NodeData = void, typename EdgeData = void>
		using static_directed_graph =
			mclo::static_directed_graph<NodeData, EdgeData, std::pmr::polymorphic_allocator<std::byte>>;

		/// @brief Polymorphic-allocator alias for @ref mclo::static_directed_graph_builder.
		template <typename NodeData = void, typename EdgeData = void>
		using static_directed_graph_builder =
			mclo::static_directed_graph_builder<NodeData, EdgeData, std::pmr::polymorphic_allocator<std::byte>>;

		/// @brief Polymorphic-allocator alias for @ref mclo::static_directed_multigraph.
		template <typename NodeData = void, typename EdgeData = void>
		using static_directed_multigraph =
			mclo::static_directed_multigraph<NodeData, EdgeData, std::pmr::polymorphic_allocator<std::byte>>;

		/// @brief Polymorphic-allocator alias for @ref mclo::static_directed_multigraph_builder.
		template <typename NodeData = void, typename EdgeData = void>
		using static_directed_multigraph_builder =
			mclo::static_directed_multigraph_builder<NodeData, EdgeData, std::pmr::polymorphic_allocator<std::byte>>;

		/// @brief Polymorphic-allocator alias for @ref mclo::static_directed_acyclic_graph.
		template <typename NodeData = void, typename EdgeData = void>
		using static_directed_acyclic_graph =
			mclo::static_directed_acyclic_graph<NodeData, EdgeData, std::pmr::polymorphic_allocator<std::byte>>;

		/// @brief Polymorphic-allocator alias for @ref mclo::static_directed_acyclic_graph_builder.
		template <typename NodeData = void, typename EdgeData = void>
		using static_directed_acyclic_graph_builder =
			mclo::static_directed_acyclic_graph_builder<NodeData, EdgeData, std::pmr::polymorphic_allocator<std::byte>>;

		/// @brief Polymorphic-allocator alias for @ref mclo::static_directed_acyclic_multigraph.
		template <typename NodeData = void, typename EdgeData = void>
		using static_directed_acyclic_multigraph =
			mclo::static_directed_acyclic_multigraph<NodeData, EdgeData, std::pmr::polymorphic_allocator<std::byte>>;

		/// @brief Polymorphic-allocator alias for @ref mclo::static_directed_acyclic_multigraph_builder.
		template <typename NodeData = void, typename EdgeData = void>
		using static_directed_acyclic_multigraph_builder = mclo::
			static_directed_acyclic_multigraph_builder<NodeData, EdgeData, std::pmr::polymorphic_allocator<std::byte>>;
	}

	/// @brief Bakes a mutable @ref basic_graph into an immutable CSR @ref basic_static_graph by copying payloads.
	/// @details Preserves kind, edge policy, and allocator. Because @p graph already satisfies its topology invariants,
	/// freezing cannot fail on cycle or duplicate-edge constraints.
	/// @tparam StoreReverseEdges Whether directed/DAG static graphs store reverse CSC adjacency.
	/// @tparam MutableTraits Traits of the source mutable @ref basic_graph.
	/// @param graph Mutable graph to freeze.
	/// @return Immutable CSR graph with the same topology and copied payloads.
	template <bool StoreReverseEdges = true, graph_traits MutableTraits>
		requires(
			( std::is_void_v<typename MutableTraits::node_data_type>
			  || std::copy_constructible<typename MutableTraits::node_data_type> )
			&& ( std::is_void_v<typename MutableTraits::edge_data_type>
				 || std::copy_constructible<typename MutableTraits::edge_data_type> )
		)
	[[nodiscard]] auto freeze( const basic_graph<MutableTraits>& graph )
	{
		using mutable_graph = basic_graph<MutableTraits>;
		using static_traits = default_static_graph_traits<
			typename MutableTraits::node_data_type,
			typename MutableTraits::edge_data_type,
			MutableTraits::kind,
			MutableTraits::edge_policy,
			mutable_graph::is_directed && StoreReverseEdges,
			typename mutable_graph::size_type,
			typename MutableTraits::allocator_type>;
		using builder_type = static_graph_builder<static_traits>;
		using node_id = typename builder_type::node_id;

		builder_type builder( graph.get_allocator() );
		builder.reserve( graph.node_count(), graph.edge_count() );

		for ( typename mutable_graph::size_type i = 0; i < graph.node_count(); ++i )
		{
			if constexpr ( mutable_graph::has_node_data )
			{
				( void )builder.add_node( graph[ graph.node_at_index( i ) ] );
			}
			else
			{
				( void )builder.add_node();
			}
		}

		for ( const auto edge : graph.edges() )
		{
			const auto [ first, second ] = graph.endpoints( edge );
			const node_id from{ graph.dense_index( first ) };
			const node_id to{ graph.dense_index( second ) };
			if constexpr ( mutable_graph::has_edge_data )
			{
				builder.add_edge( from, to, graph[ edge ] );
			}
			else
			{
				builder.add_edge( from, to );
			}
		}

		auto built = std::move( builder ).build();
		MCLO_ASSERT( built.has_value(), "Freezing valid mutable graph failed", built.error() );
		return std::move( *built );
	}

	/// @brief Bakes a mutable @ref basic_graph into an immutable CSR @ref basic_static_graph by moving payloads (and
	/// clearing the source graph).
	/// @details Works with move-only node and edge payloads.
	/// @tparam StoreReverseEdges Whether directed/DAG static graphs store reverse CSC adjacency.
	/// @tparam MutableTraits Traits of the source mutable @ref basic_graph.
	/// @param graph Rvalue mutable graph to freeze and consume.
	/// @return Immutable CSR graph with the same topology and moved payloads.
	template <bool StoreReverseEdges = true, graph_traits MutableTraits>
	[[nodiscard]] auto freeze( basic_graph<MutableTraits>&& graph )
	{
		using mutable_graph = basic_graph<MutableTraits>;
		using static_traits = default_static_graph_traits<
			typename MutableTraits::node_data_type,
			typename MutableTraits::edge_data_type,
			MutableTraits::kind,
			MutableTraits::edge_policy,
			mutable_graph::is_directed && StoreReverseEdges,
			typename mutable_graph::size_type,
			typename MutableTraits::allocator_type>;
		using builder_type = static_graph_builder<static_traits>;
		using node_id = typename builder_type::node_id;

		builder_type builder( graph.get_allocator() );
		builder.reserve( graph.node_count(), graph.edge_count() );

		for ( typename mutable_graph::size_type i = 0; i < graph.node_count(); ++i )
		{
			if constexpr ( mutable_graph::has_node_data )
			{
				( void )builder.add_node( std::move( graph[ graph.node_at_index( i ) ] ) );
			}
			else
			{
				( void )builder.add_node();
			}
		}

		for ( const auto edge : graph.edges() )
		{
			const auto [ first, second ] = graph.endpoints( edge );
			const node_id from{ graph.dense_index( first ) };
			const node_id to{ graph.dense_index( second ) };
			if constexpr ( mutable_graph::has_edge_data )
			{
				builder.add_edge( from, to, std::move( graph[ edge ] ) );
			}
			else
			{
				builder.add_edge( from, to );
			}
		}

		graph.clear();
		auto built = std::move( builder ).build();
		MCLO_ASSERT( built.has_value(), "Freezing valid mutable graph failed", built.error() );
		return std::move( *built );
	}

	/// @brief Constructs a transposed immutable copy of a directed or acyclic @ref basic_static_graph with every edge
	/// reversed (@c u -> v becomes @c v -> u).
	/// @param graph Source directed or acyclic static graph.
	/// @return New static graph of the same type with all edges reversed.
	template <static_graph_traits Traits>
		requires(
			basic_static_graph<Traits>::is_directed
			&& ( !basic_static_graph<Traits>::has_node_data
				 || std::copy_constructible<typename Traits::node_data_type> )
			&& ( !basic_static_graph<Traits>::has_edge_data
				 || std::copy_constructible<typename Traits::edge_data_type> )
		)
	[[nodiscard]] basic_static_graph<Traits> transpose( const basic_static_graph<Traits>& graph )
	{
		using graph_type = basic_static_graph<Traits>;
		using builder_type = static_graph_builder<Traits>;
		using node_id = typename builder_type::node_id;

		builder_type builder( graph.get_allocator() );
		builder.reserve( graph.node_count(), graph.edge_count() );

		for ( typename graph_type::size_type i = 0; i < graph.node_count(); ++i )
		{
			if constexpr ( graph_type::has_node_data )
			{
				( void )builder.add_node( graph[ graph.node_at_index( i ) ] );
			}
			else
			{
				( void )builder.add_node();
			}
		}

		for ( const auto edge : graph.edges() )
		{
			const node_id from{ graph.dense_index( graph.target( edge ) ) };
			const node_id to{ graph.dense_index( graph.source( edge ) ) };
			if constexpr ( graph_type::has_edge_data )
			{
				builder.add_edge( from, to, graph[ edge ] );
			}
			else
			{
				builder.add_edge( from, to );
			}
		}

		auto built = std::move( builder ).build();
		MCLO_ASSERT( built.has_value(), "Transposing valid static graph failed", built.error() );
		return std::move( *built );
	}
}
