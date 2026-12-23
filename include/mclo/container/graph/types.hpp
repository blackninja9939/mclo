#pragma once

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace mclo
{
	/// @brief Topological kind of a @ref basic_graph or @ref basic_static_graph.
	enum class graph_kind : std::uint8_t
	{
		/// @brief Edges are unordered pairs @c {u, v} with symmetric adjacency.
		undirected,

		/// @brief Edges are ordered pairs @c (u -> v) with outgoing (and optionally incoming) adjacency.
		directed,

		/// @brief Directed graph that enforces acyclicity and maintains a topological order.
		directed_acyclic,
	};

	/// @brief Parallel-edge and self-loop policy for a graph container.
	enum class graph_edge_policy : std::uint8_t
	{
		/// @brief At most one edge between any pair of nodes; self-loops are disallowed.
		simple,

		/// @brief Allows parallel edges between the same pair of nodes (and self-loops on non-DAG graphs).
		multigraph,
	};

	/// @brief Recoverable error codes returned by checked graph operations and builders.
	enum class graph_error : std::uint8_t
	{
		/// @brief One or more supplied node handles or IDs are null, stale, or out of range.
		invalid_node,

		/// @brief Attempted to add a self-loop @c (u, u) where self-loops are forbidden.
		self_loop,

		/// @brief Adding the edge or building the DAG would introduce a cycle.
		cycle_detected,

		/// @brief An edge already exists between the endpoints in a @ref graph_edge_policy::simple graph.
		duplicate_edge,

		/// @brief Node or edge count reached the maximum representable by the handle or index type.
		capacity_exceeded,
	};

	/// @brief Concept validating a traits type passed to @ref basic_graph.
	/// @details A traits type specifies @c node_data_type, @c edge_data_type, @c allocator_type, and static constexpr
	/// members @c kind, @c edge_policy, @c handle_total_bits, and @c generation_bits. Custom traits can inherit from
	/// @ref default_graph_traits and override only the members they need to customize.
	/// @tparam Traits The traits type to validate.
	template <typename Traits>
	concept graph_traits =
		requires {
			typename Traits::node_data_type;
			typename Traits::edge_data_type;
			typename Traits::allocator_type;
			{ Traits::kind } -> std::convertible_to<graph_kind>;
			{ Traits::edge_policy } -> std::convertible_to<graph_edge_policy>;
			{ Traits::handle_total_bits } -> std::convertible_to<std::size_t>;
			{ Traits::generation_bits } -> std::convertible_to<std::size_t>;
		} && ( std::is_void_v<typename Traits::node_data_type> || std::is_object_v<typename Traits::node_data_type> )
		&& ( std::is_void_v<typename Traits::edge_data_type> || std::is_object_v<typename Traits::edge_data_type> );

	template <graph_traits Traits>
	class basic_graph;
}
