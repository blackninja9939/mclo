#pragma once

#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <limits>
#include <ranges>
#include <type_traits>

namespace mclo
{
	/// @brief Selects which incident edges or neighbor nodes a @ref graph_adjacency_range traverses.
	enum class graph_adjacency_mode : std::uint8_t
	{
		/// @brief Outgoing edge handles from a directed node.
		out_edges,

		/// @brief Incoming edge handles into a directed node.
		in_edges,

		/// @brief Target node handles reachable via outgoing edges from a directed node.
		out_neighbors,

		/// @brief Source node handles with incoming edges into a directed node.
		in_neighbors,

		/// @brief Edge handles incident to a node in an undirected graph.
		undirected_edges,

		/// @brief Neighbor node handles adjacent to a node in an undirected graph.
		undirected_neighbors,
	};

	/// @brief Lightweight non-generational strongly typed handle used by @ref basic_static_graph and
	/// @ref static_graph_builder.
	/// @details Wraps a compact unsigned index with @c std::numeric_limits<IndexType>::max() reserved as the null
	/// sentinel. Distinct @p Tag types prevent mixing node handles, edge handles, builder IDs, or handles from
	/// incompatible graph specializations at compile time.
	/// @tparam Tag Phantom tag type distinguishing handle domains.
	/// @tparam IndexType Underlying unsigned integer representation.
	template <typename Tag, std::unsigned_integral IndexType>
	struct static_graph_handle
	{
		/// @brief Underlying unsigned integer index type.
		using representation_type = IndexType;

		/// @brief Sentinel value representing a null handle.
		static constexpr IndexType invalid_value = std::numeric_limits<IndexType>::max();

		/// @brief Dense index stored in this handle, or @ref invalid_value when null.
		IndexType index = invalid_value;

		/// @brief Returns @c true if this handle holds the null sentinel.
		[[nodiscard]] constexpr bool is_null() const noexcept
		{
			return index == invalid_value;
		}

		[[nodiscard]] constexpr auto operator<=>( const static_graph_handle& other ) const noexcept = default;
		[[nodiscard]] constexpr bool operator==( const static_graph_handle& other ) const noexcept = default;
	};

	/// @brief Borrowed random-access sized view over all active node or edge handles in a @ref basic_graph.
	/// @details Models @c std::ranges::random_access_range, @c std::ranges::sized_range, @c std::ranges::view, and
	/// @c std::ranges::borrowed_range. Iterators remain valid as long as the referenced graph is not mutated.
	/// @tparam Graph The owning @ref basic_graph specialization.
	/// @tparam IsNode @c true to yield @c node_handle values, @c false to yield @c edge_handle values.
	template <typename Graph, bool IsNode>
	class graph_dense_handle_range : public std::ranges::view_interface<graph_dense_handle_range<Graph, IsNode>>
	{
		using handle_t = std::conditional_t<IsNode, typename Graph::node_handle, typename Graph::edge_handle>;
		using size_type = typename Graph::size_type;

	public:
		class iterator
		{
		public:
			using iterator_category = std::random_access_iterator_tag;
			using iterator_concept = std::random_access_iterator_tag;
			using value_type = handle_t;
			using difference_type = std::ptrdiff_t;

			constexpr iterator() noexcept = default;

			constexpr iterator( const Graph* const graph, const size_type index ) noexcept
				: m_graph( graph )
				, m_index( index )
			{
			}

			[[nodiscard]] handle_t operator*() const noexcept
			{
				if constexpr ( IsNode )
				{
					return m_graph->m_node_pool.handle_for_dense( m_index );
				}
				else
				{
					return m_graph->m_edge_pool.handle_for_dense( m_index );
				}
			}

			[[nodiscard]] handle_t operator[]( const difference_type offset ) const noexcept
			{
				return *( *this + offset );
			}

			constexpr iterator& operator++() noexcept
			{
				++m_index;
				return *this;
			}

			constexpr iterator operator++( int ) noexcept
			{
				iterator copy = *this;
				++m_index;
				return copy;
			}

			constexpr iterator& operator--() noexcept
			{
				--m_index;
				return *this;
			}

			constexpr iterator operator--( int ) noexcept
			{
				iterator copy = *this;
				--m_index;
				return copy;
			}

			constexpr iterator& operator+=( const difference_type offset ) noexcept
			{
				m_index = static_cast<size_type>( static_cast<difference_type>( m_index ) + offset );
				return *this;
			}

			constexpr iterator& operator-=( const difference_type offset ) noexcept
			{
				m_index = static_cast<size_type>( static_cast<difference_type>( m_index ) - offset );
				return *this;
			}

			[[nodiscard]] friend constexpr iterator operator+(
				const iterator it, const difference_type offset
			) noexcept
			{
				iterator copy = it;
				copy += offset;
				return copy;
			}

			[[nodiscard]] friend constexpr iterator operator+(
				const difference_type offset, const iterator it
			) noexcept
			{
				return it + offset;
			}

			[[nodiscard]] friend constexpr iterator operator-(
				const iterator it, const difference_type offset
			) noexcept
			{
				iterator copy = it;
				copy -= offset;
				return copy;
			}

			[[nodiscard]] friend constexpr difference_type operator-( const iterator lhs, const iterator rhs ) noexcept
			{
				return static_cast<difference_type>( lhs.m_index ) - static_cast<difference_type>( rhs.m_index );
			}

			[[nodiscard]] constexpr bool operator==( const iterator& other ) const noexcept
			{
				return m_index == other.m_index;
			}

			[[nodiscard]] constexpr auto operator<=>( const iterator& other ) const noexcept
			{
				return m_index <=> other.m_index;
			}

		private:
			const Graph* m_graph = nullptr;
			size_type m_index = 0;
		};

		constexpr graph_dense_handle_range() noexcept = default;

		constexpr graph_dense_handle_range( const Graph* const graph, const size_type count ) noexcept
			: m_graph( graph )
			, m_count( count )
		{
		}

		[[nodiscard]] constexpr iterator begin() const noexcept
		{
			return iterator( m_graph, 0 );
		}

		[[nodiscard]] constexpr iterator end() const noexcept
		{
			return iterator( m_graph, m_count );
		}

		[[nodiscard]] constexpr size_type size() const noexcept
		{
			return m_count;
		}

		[[nodiscard]] constexpr bool empty() const noexcept
		{
			return m_count == 0;
		}

	private:
		const Graph* m_graph = nullptr;
		size_type m_count = 0;
	};

	/// @brief Borrowed forward sized view over incident edges or adjacent neighbors of a node in a @ref basic_graph.
	/// @details Models @c std::ranges::forward_range, @c std::ranges::sized_range, @c std::ranges::view, and
	/// @c std::ranges::borrowed_range by walking the graph's index-linked adjacency list without allocating.
	/// @tparam Graph The owning @ref basic_graph specialization.
	/// @tparam Mode Which incidence list and handle type to yield.
	template <typename Graph, graph_adjacency_mode Mode>
	class graph_adjacency_range : public std::ranges::view_interface<graph_adjacency_range<Graph, Mode>>
	{
		static constexpr bool yields_edge = Mode == graph_adjacency_mode::out_edges
			|| Mode == graph_adjacency_mode::in_edges || Mode == graph_adjacency_mode::undirected_edges;
		using value_t = std::conditional_t<yields_edge, typename Graph::edge_handle, typename Graph::node_handle>;
		using size_type = typename Graph::size_type;
		static constexpr size_type invalid_index = std::numeric_limits<size_type>::max();

	public:
		class iterator
		{
		public:
			using iterator_category = std::forward_iterator_tag;
			using iterator_concept = std::forward_iterator_tag;
			using value_type = value_t;
			using difference_type = std::ptrdiff_t;

			constexpr iterator() noexcept = default;

			constexpr iterator( const Graph* const graph, const size_type node_idx, const size_type edge_idx ) noexcept
				: m_graph( graph )
				, m_node_idx( node_idx )
				, m_edge_idx( edge_idx )
			{
			}

			[[nodiscard]] value_t operator*() const noexcept
			{
				if constexpr ( yields_edge )
				{
					return m_graph->m_edge_pool.handle_for_dense( m_edge_idx );
				}
				else if constexpr ( Mode == graph_adjacency_mode::out_neighbors )
				{
					return m_graph->m_node_pool.handle_for_dense( m_graph->m_edges[ m_edge_idx ].target );
				}
				else if constexpr ( Mode == graph_adjacency_mode::in_neighbors )
				{
					return m_graph->m_node_pool.handle_for_dense( m_graph->m_edges[ m_edge_idx ].source );
				}
				else
				{
					const auto& edge = m_graph->m_edges[ m_edge_idx ];
					const size_type other = edge.u == m_node_idx ? edge.v : edge.u;
					return m_graph->m_node_pool.handle_for_dense( other );
				}
			}

			iterator& operator++() noexcept
			{
				const auto& edge = m_graph->m_edges[ m_edge_idx ];
				if constexpr ( Mode == graph_adjacency_mode::out_edges || Mode == graph_adjacency_mode::out_neighbors )
				{
					m_edge_idx = edge.next_out;
				}
				else if constexpr (
					Mode == graph_adjacency_mode::in_edges || Mode == graph_adjacency_mode::in_neighbors
				)
				{
					m_edge_idx = edge.next_in;
				}
				else
				{
					m_edge_idx = edge.u == m_node_idx ? edge.next_u : edge.next_v;
				}
				return *this;
			}

			iterator operator++( int ) noexcept
			{
				iterator copy = *this;
				++( *this );
				return copy;
			}

			[[nodiscard]] constexpr bool operator==( const iterator& other ) const noexcept
			{
				return m_edge_idx == other.m_edge_idx;
			}

		private:
			const Graph* m_graph = nullptr;
			size_type m_node_idx = invalid_index;
			size_type m_edge_idx = invalid_index;
		};

		constexpr graph_adjacency_range() noexcept = default;

		constexpr graph_adjacency_range(
			const Graph* const graph, const size_type node_idx, const size_type first_edge, const size_type count
		) noexcept
			: m_graph( graph )
			, m_node_idx( node_idx )
			, m_first_edge( first_edge )
			, m_count( count )
		{
		}

		[[nodiscard]] constexpr iterator begin() const noexcept
		{
			return iterator( m_graph, m_node_idx, m_first_edge );
		}

		[[nodiscard]] constexpr iterator end() const noexcept
		{
			return iterator( m_graph, m_node_idx, invalid_index );
		}

		[[nodiscard]] constexpr size_type size() const noexcept
		{
			return m_count;
		}

		[[nodiscard]] constexpr bool empty() const noexcept
		{
			return m_count == 0;
		}

	private:
		const Graph* m_graph = nullptr;
		size_type m_node_idx = invalid_index;
		size_type m_first_edge = invalid_index;
		size_type m_count = 0;
	};

	/// @brief Borrowed forward view over root (@c in_degree == 0) or leaf (@c out_degree == 0) nodes in a
	/// @ref basic_graph.
	/// @details Models @c std::ranges::forward_range, @c std::ranges::view, and @c std::ranges::borrowed_range.
	/// @tparam Graph The owning directed @ref basic_graph specialization.
	/// @tparam FilterRoots @c true to yield roots (@c in_degree == 0), @c false to yield leaves (@c out_degree == 0).
	template <typename Graph, bool FilterRoots>
	class graph_degree_zero_range : public std::ranges::view_interface<graph_degree_zero_range<Graph, FilterRoots>>
	{
		using node_handle = typename Graph::node_handle;
		using size_type = typename Graph::size_type;

	public:
		class iterator
		{
		public:
			using iterator_category = std::forward_iterator_tag;
			using iterator_concept = std::forward_iterator_tag;
			using value_type = node_handle;
			using difference_type = std::ptrdiff_t;

			constexpr iterator() noexcept = default;

			iterator( const Graph* const graph, const size_type index ) noexcept
				: m_graph( graph )
				, m_index( index )
			{
				advance_to_match();
			}

			[[nodiscard]] node_handle operator*() const noexcept
			{
				return m_graph->m_node_pool.handle_for_dense( m_index );
			}

			iterator& operator++() noexcept
			{
				++m_index;
				advance_to_match();
				return *this;
			}

			iterator operator++( int ) noexcept
			{
				iterator copy = *this;
				++( *this );
				return copy;
			}

			[[nodiscard]] constexpr bool operator==( const iterator& other ) const noexcept
			{
				return m_index == other.m_index;
			}

		private:
			void advance_to_match() noexcept
			{
				const size_type count = m_graph->node_count();
				while ( m_index < count )
				{
					if constexpr ( FilterRoots )
					{
						if ( m_graph->m_nodes[ m_index ].in_degree == 0 )
						{
							return;
						}
					}
					else
					{
						if ( m_graph->m_nodes[ m_index ].out_degree == 0 )
						{
							return;
						}
					}
					++m_index;
				}
			}

			const Graph* m_graph = nullptr;
			size_type m_index = 0;
		};

		constexpr graph_degree_zero_range() noexcept = default;

		explicit constexpr graph_degree_zero_range( const Graph* const graph ) noexcept
			: m_graph( graph )
		{
		}

		[[nodiscard]] iterator begin() const noexcept
		{
			return iterator( m_graph, 0 );
		}

		[[nodiscard]] iterator end() const noexcept
		{
			return iterator( m_graph, m_graph ? m_graph->node_count() : size_type{ 0 } );
		}

		[[nodiscard]] bool empty() const noexcept
		{
			return begin() == end();
		}

	private:
		const Graph* m_graph = nullptr;
	};

	/// @brief Borrowed forward sized view over all nodes of a mutable directed acyclic @ref basic_graph in valid
	/// topological order.
	/// @details Models @c std::ranges::forward_range, @c std::ranges::sized_range, @c std::ranges::view, and
	/// @c std::ranges::borrowed_range, walking the graph's incrementally maintained Pearce-Kelly order while skipping
	/// removal tombstones.
	/// @tparam Graph The owning directed acyclic @ref basic_graph specialization.
	template <typename Graph>
	class graph_topological_order_range : public std::ranges::view_interface<graph_topological_order_range<Graph>>
	{
		using node_handle = typename Graph::node_handle;
		using size_type = typename Graph::size_type;
		static constexpr size_type invalid_index = std::numeric_limits<size_type>::max();

	public:
		class iterator
		{
		public:
			using iterator_category = std::forward_iterator_tag;
			using iterator_concept = std::forward_iterator_tag;
			using value_type = node_handle;
			using difference_type = std::ptrdiff_t;

			constexpr iterator() noexcept = default;

			iterator( const Graph* const graph, const std::size_t pos ) noexcept
				: m_graph( graph )
				, m_pos( pos )
			{
				skip_tombstones();
			}

			[[nodiscard]] node_handle operator*() const noexcept
			{
				return m_graph->m_node_pool.handle_for_dense( m_graph->m_topological_order.nodes[ m_pos ] );
			}

			iterator& operator++() noexcept
			{
				++m_pos;
				skip_tombstones();
				return *this;
			}

			iterator operator++( int ) noexcept
			{
				iterator copy = *this;
				++( *this );
				return copy;
			}

			[[nodiscard]] constexpr bool operator==( const iterator& other ) const noexcept
			{
				return m_pos == other.m_pos;
			}

		private:
			void skip_tombstones() noexcept
			{
				const std::size_t total = m_graph->m_topological_order.nodes.size();
				while ( m_pos < total && m_graph->m_topological_order.nodes[ m_pos ] == invalid_index )
				{
					++m_pos;
				}
			}

			const Graph* m_graph = nullptr;
			std::size_t m_pos = 0;
		};

		constexpr graph_topological_order_range() noexcept = default;

		explicit constexpr graph_topological_order_range( const Graph* const graph ) noexcept
			: m_graph( graph )
		{
		}

		[[nodiscard]] iterator begin() const noexcept
		{
			return iterator( m_graph, 0 );
		}

		[[nodiscard]] iterator end() const noexcept
		{
			return iterator( m_graph, m_graph ? m_graph->m_topological_order.nodes.size() : std::size_t{ 0 } );
		}

		[[nodiscard]] size_type size() const noexcept
		{
			return m_graph ? m_graph->node_count() : size_type{ 0 };
		}

		[[nodiscard]] bool empty() const noexcept
		{
			return !m_graph || m_graph->empty();
		}

	private:
		const Graph* m_graph = nullptr;
	};

	/// @brief Borrowed random-access sized view over a contiguous range of @ref static_graph_handle indices.
	/// @details Models @c std::ranges::random_access_range, @c std::ranges::sized_range, @c std::ranges::view, and
	/// @c std::ranges::borrowed_range. Used by @ref basic_static_graph for @c nodes(), @c edges(), @c out_edges(),
	/// @c topological_order(), and individual wavefront slices from @c level().
	/// @tparam HandleType The @ref static_graph_handle type yielded by this range.
	template <typename HandleType>
	class static_handle_range : public std::ranges::view_interface<static_handle_range<HandleType>>
	{
		using size_type = typename HandleType::representation_type;

	public:
		class iterator
		{
		public:
			using iterator_category = std::random_access_iterator_tag;
			using iterator_concept = std::random_access_iterator_tag;
			using value_type = HandleType;
			using difference_type = std::ptrdiff_t;

			constexpr iterator() noexcept = default;

			explicit constexpr iterator( const size_type index ) noexcept
				: m_index( index )
			{
			}

			[[nodiscard]] constexpr HandleType operator*() const noexcept
			{
				return HandleType{ m_index };
			}

			[[nodiscard]] constexpr HandleType operator[]( const difference_type offset ) const noexcept
			{
				return HandleType{ static_cast<size_type>( static_cast<difference_type>( m_index ) + offset ) };
			}

			constexpr iterator& operator++() noexcept
			{
				++m_index;
				return *this;
			}

			constexpr iterator operator++( int ) noexcept
			{
				iterator copy = *this;
				++m_index;
				return copy;
			}

			constexpr iterator& operator--() noexcept
			{
				--m_index;
				return *this;
			}

			constexpr iterator operator--( int ) noexcept
			{
				iterator copy = *this;
				--m_index;
				return copy;
			}

			constexpr iterator& operator+=( const difference_type offset ) noexcept
			{
				m_index = static_cast<size_type>( static_cast<difference_type>( m_index ) + offset );
				return *this;
			}

			constexpr iterator& operator-=( const difference_type offset ) noexcept
			{
				m_index = static_cast<size_type>( static_cast<difference_type>( m_index ) - offset );
				return *this;
			}

			[[nodiscard]] friend constexpr iterator operator+(
				const iterator it, const difference_type offset
			) noexcept
			{
				iterator copy = it;
				copy += offset;
				return copy;
			}

			[[nodiscard]] friend constexpr iterator operator+(
				const difference_type offset, const iterator it
			) noexcept
			{
				return it + offset;
			}

			[[nodiscard]] friend constexpr iterator operator-(
				const iterator it, const difference_type offset
			) noexcept
			{
				iterator copy = it;
				copy -= offset;
				return copy;
			}

			[[nodiscard]] friend constexpr difference_type operator-( const iterator lhs, const iterator rhs ) noexcept
			{
				return static_cast<difference_type>( lhs.m_index ) - static_cast<difference_type>( rhs.m_index );
			}

			[[nodiscard]] constexpr bool operator==( const iterator& other ) const noexcept = default;
			[[nodiscard]] constexpr auto operator<=>( const iterator& other ) const noexcept = default;

		private:
			size_type m_index = 0;
		};

		constexpr static_handle_range() noexcept = default;

		constexpr static_handle_range( const size_type first, const size_type last ) noexcept
			: m_first( first )
			, m_last( last )
		{
		}

		[[nodiscard]] constexpr iterator begin() const noexcept
		{
			return iterator( m_first );
		}

		[[nodiscard]] constexpr iterator end() const noexcept
		{
			return iterator( m_last );
		}

		[[nodiscard]] constexpr size_type size() const noexcept
		{
			return m_last - m_first;
		}

		[[nodiscard]] constexpr bool empty() const noexcept
		{
			return m_first == m_last;
		}

	private:
		size_type m_first = 0;
		size_type m_last = 0;
	};

	/// @brief Borrowed forward view over root (@c in_degree == 0) or leaf (@c out_degree == 0) nodes in a
	/// @ref basic_static_graph.
	/// @details Models @c std::ranges::forward_range, @c std::ranges::view, and @c std::ranges::borrowed_range.
	/// @tparam Graph The owning directed @ref basic_static_graph specialization.
	/// @tparam FilterRoots @c true to yield roots (@c in_degree == 0), @c false to yield leaves (@c out_degree == 0).
	template <typename Graph, bool FilterRoots>
	class static_degree_zero_range : public std::ranges::view_interface<static_degree_zero_range<Graph, FilterRoots>>
	{
		using node_handle = typename Graph::node_handle;
		using size_type = typename Graph::size_type;

	public:
		class iterator
		{
		public:
			using iterator_category = std::forward_iterator_tag;
			using iterator_concept = std::forward_iterator_tag;
			using value_type = node_handle;
			using difference_type = std::ptrdiff_t;

			constexpr iterator() noexcept = default;

			iterator( const Graph* const graph, const size_type index ) noexcept
				: m_graph( graph )
				, m_index( index )
			{
				advance_to_match();
			}

			[[nodiscard]] constexpr node_handle operator*() const noexcept
			{
				return node_handle{ m_index };
			}

			iterator& operator++() noexcept
			{
				++m_index;
				advance_to_match();
				return *this;
			}

			iterator operator++( int ) noexcept
			{
				iterator copy = *this;
				++( *this );
				return copy;
			}

			[[nodiscard]] constexpr bool operator==( const iterator& other ) const noexcept
			{
				return m_index == other.m_index;
			}

		private:
			void advance_to_match() noexcept
			{
				const size_type count = m_graph->node_count();
				while ( m_index < count )
				{
					if constexpr ( FilterRoots )
					{
						if ( m_graph->in_degree( node_handle{ m_index } ) == 0 )
						{
							return;
						}
					}
					else
					{
						if ( m_graph->out_degree( node_handle{ m_index } ) == 0 )
						{
							return;
						}
					}
					++m_index;
				}
			}

			const Graph* m_graph = nullptr;
			size_type m_index = 0;
		};

		constexpr static_degree_zero_range() noexcept = default;

		explicit constexpr static_degree_zero_range( const Graph* const graph ) noexcept
			: m_graph( graph )
		{
		}

		[[nodiscard]] iterator begin() const noexcept
		{
			return iterator( m_graph, 0 );
		}

		[[nodiscard]] iterator end() const noexcept
		{
			return iterator( m_graph, m_graph ? m_graph->node_count() : size_type{ 0 } );
		}

		[[nodiscard]] bool empty() const noexcept
		{
			return begin() == end();
		}

	private:
		const Graph* m_graph = nullptr;
	};

	/// @brief Borrowed random-access sized view over the precomputed parallel wavefront levels of an immutable DAG
	/// (@ref basic_static_graph).
	/// @details Models @c std::ranges::random_access_range, @c std::ranges::sized_range, @c std::ranges::view, and
	/// @c std::ranges::borrowed_range. Each element is a @ref static_handle_range covering the nodes in that parallel
	/// execution stage.
	/// @tparam Graph The owning directed acyclic @ref basic_static_graph specialization.
	template <typename Graph>
	class static_levels_range : public std::ranges::view_interface<static_levels_range<Graph>>
	{
		using node_handle = typename Graph::node_handle;
		using size_type = typename Graph::size_type;

	public:
		class iterator
		{
		public:
			using iterator_category = std::random_access_iterator_tag;
			using iterator_concept = std::random_access_iterator_tag;
			using value_type = static_handle_range<node_handle>;
			using difference_type = std::ptrdiff_t;

			constexpr iterator() noexcept = default;

			constexpr iterator( const Graph* const graph, const size_type level ) noexcept
				: m_graph( graph )
				, m_level( level )
			{
			}

			[[nodiscard]] static_handle_range<node_handle> operator*() const noexcept
			{
				return m_graph->level( m_level );
			}

			[[nodiscard]] static_handle_range<node_handle> operator[]( const difference_type offset ) const noexcept
			{
				return m_graph->level( static_cast<size_type>( static_cast<difference_type>( m_level ) + offset ) );
			}

			constexpr iterator& operator++() noexcept
			{
				++m_level;
				return *this;
			}

			constexpr iterator operator++( int ) noexcept
			{
				iterator copy = *this;
				++m_level;
				return copy;
			}

			constexpr iterator& operator--() noexcept
			{
				--m_level;
				return *this;
			}

			constexpr iterator operator--( int ) noexcept
			{
				iterator copy = *this;
				--m_level;
				return copy;
			}

			constexpr iterator& operator+=( const difference_type offset ) noexcept
			{
				m_level = static_cast<size_type>( static_cast<difference_type>( m_level ) + offset );
				return *this;
			}

			constexpr iterator& operator-=( const difference_type offset ) noexcept
			{
				m_level = static_cast<size_type>( static_cast<difference_type>( m_level ) - offset );
				return *this;
			}

			[[nodiscard]] friend constexpr iterator operator+(
				const iterator it, const difference_type offset
			) noexcept
			{
				iterator copy = it;
				copy += offset;
				return copy;
			}

			[[nodiscard]] friend constexpr iterator operator+(
				const difference_type offset, const iterator it
			) noexcept
			{
				return it + offset;
			}

			[[nodiscard]] friend constexpr iterator operator-(
				const iterator it, const difference_type offset
			) noexcept
			{
				iterator copy = it;
				copy -= offset;
				return copy;
			}

			[[nodiscard]] friend constexpr difference_type operator-( const iterator lhs, const iterator rhs ) noexcept
			{
				return static_cast<difference_type>( lhs.m_level ) - static_cast<difference_type>( rhs.m_level );
			}

			[[nodiscard]] constexpr bool operator==( const iterator& other ) const noexcept
			{
				return m_level == other.m_level;
			}

			[[nodiscard]] constexpr auto operator<=>( const iterator& other ) const noexcept
			{
				return m_level <=> other.m_level;
			}

		private:
			const Graph* m_graph = nullptr;
			size_type m_level = 0;
		};

		constexpr static_levels_range() noexcept = default;

		explicit constexpr static_levels_range( const Graph* const graph ) noexcept
			: m_graph( graph )
		{
		}

		[[nodiscard]] constexpr iterator begin() const noexcept
		{
			return iterator( m_graph, 0 );
		}

		[[nodiscard]] constexpr iterator end() const noexcept
		{
			return iterator( m_graph, m_graph ? m_graph->level_count() : size_type{ 0 } );
		}

		[[nodiscard]] constexpr size_type size() const noexcept
		{
			return m_graph ? m_graph->level_count() : size_type{ 0 };
		}

		[[nodiscard]] constexpr bool empty() const noexcept
		{
			return size() == 0;
		}

	private:
		const Graph* m_graph = nullptr;
	};
}

namespace std
{
	template <typename Tag, std::unsigned_integral IndexType>
	struct hash<mclo::static_graph_handle<Tag, IndexType>>
	{
		[[nodiscard]] std::size_t operator()( const mclo::static_graph_handle<Tag, IndexType> value ) const noexcept
		{
			return std::hash<IndexType>{}( value.index );
		}
	};
}

namespace std::ranges
{
	template <typename Graph, bool IsNode>
	inline constexpr bool enable_borrowed_range<mclo::graph_dense_handle_range<Graph, IsNode>> = true;

	template <typename Graph, mclo::graph_adjacency_mode Mode>
	inline constexpr bool enable_borrowed_range<mclo::graph_adjacency_range<Graph, Mode>> = true;

	template <typename Graph, bool FilterRoots>
	inline constexpr bool enable_borrowed_range<mclo::graph_degree_zero_range<Graph, FilterRoots>> = true;

	template <typename Graph>
	inline constexpr bool enable_borrowed_range<mclo::graph_topological_order_range<Graph>> = true;

	template <typename HandleType>
	inline constexpr bool enable_borrowed_range<mclo::static_handle_range<HandleType>> = true;

	template <typename Graph, bool FilterRoots>
	inline constexpr bool enable_borrowed_range<mclo::static_degree_zero_range<Graph, FilterRoots>> = true;

	template <typename Graph>
	inline constexpr bool enable_borrowed_range<mclo::static_levels_range<Graph>> = true;
}
