#pragma once

#include "mclo/container/graph/types.hpp"

#include <concepts>
#include <functional>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>

namespace mclo
{
	namespace detail
	{
		inline void append_graph_dot_escaped( std::string& out, const std::string_view text )
		{
			for ( const char ch : text )
			{
				if ( ch == '"' || ch == '\\' )
				{
					out.push_back( '\\' );
				}
				else if ( ch == '\n' )
				{
					out += "\\n";
					continue;
				}
				out.push_back( ch );
			}
		}

		template <typename T>
		concept stream_insertable_for_dot = requires( std::ostringstream& os, const T& value ) { os << value; };

		template <typename T>
		[[nodiscard]] std::string default_dot_value_label( const T& value )
		{
			if constexpr ( std::convertible_to<const T&, std::string_view> )
			{
				return std::string( std::string_view( value ) );
			}
			else if constexpr ( stream_insertable_for_dot<T> )
			{
				std::ostringstream os;
				os << value;
				return os.str();
			}
			else
			{
				return {};
			}
		}
	}

	/// @brief Serializes @p graph into Graphviz DOT format using custom node and edge label callbacks.
	/// @details Emits a @c digraph with @c -> edges for directed and acyclic graphs, and a @c graph with @c -- edges
	/// for undirected graphs. Node IDs are emitted as @c n<dense_index>; non-empty labels returned by @p node_label and
	/// @p edge_label are escaped and written as DOT @c label attributes.
	/// @tparam Graph Any specialization of @ref basic_graph.
	/// @tparam NodeLabelFn Callable invoked with @c node_handle returning a type convertible to @c std::string_view.
	/// @tparam EdgeLabelFn Callable invoked with @c edge_handle returning a type convertible to @c std::string_view.
	/// @param graph Graph to serialize.
	/// @param node_label Callback producing a display label for each node (empty omits label attribute).
	/// @param edge_label Callback producing a display label for each edge (empty omits label attribute).
	/// @param name Graph name in the DOT header.
	/// @return Graphviz DOT string suitable for rendering with @c dot or compatible visualizers.
	template <typename Graph, typename NodeLabelFn, typename EdgeLabelFn>
		requires(
			std::invocable<NodeLabelFn&, typename Graph::node_handle>
			&& std::convertible_to<std::invoke_result_t<NodeLabelFn&, typename Graph::node_handle>, std::string_view>
			&& std::invocable<EdgeLabelFn&, typename Graph::edge_handle>
			&& std::convertible_to<std::invoke_result_t<EdgeLabelFn&, typename Graph::edge_handle>, std::string_view>
		)
	[[nodiscard]] std::string graph_to_dot(
		const Graph& graph, NodeLabelFn&& node_label, EdgeLabelFn&& edge_label, const std::string_view name = "graph"
	)
	{
		std::string out;
		out.reserve(
			64 + static_cast<std::size_t>( graph.node_count() ) * 32
			+ static_cast<std::size_t>( graph.edge_count() ) * 40
		);

		out += Graph::is_directed ? "digraph " : "graph ";
		out += name;
		out += " {\n";

		for ( const auto node : graph.nodes() )
		{
			const auto idx = graph.dense_index( node );
			out += "    n";
			out += std::to_string( idx );
			const auto label_storage = std::invoke( node_label, node );
			const std::string_view label( label_storage );
			if ( !label.empty() )
			{
				out += " [label=\"";
				detail::append_graph_dot_escaped( out, label );
				out += "\"]";
			}
			out += ";\n";
		}

		const std::string_view edge_op = Graph::is_directed ? " -> " : " -- ";
		for ( const auto edge : graph.edges() )
		{
			const auto [ first, second ] = graph.endpoints( edge );
			out += "    n";
			out += std::to_string( graph.dense_index( first ) );
			out += edge_op;
			out += 'n';
			out += std::to_string( graph.dense_index( second ) );

			const auto label_storage = std::invoke( edge_label, edge );
			const std::string_view label( label_storage );
			if ( !label.empty() )
			{
				out += " [label=\"";
				detail::append_graph_dot_escaped( out, label );
				out += "\"]";
			}
			out += ";\n";
		}

		out += "}\n";
		return out;
	}

	/// @brief Serializes @p graph into Graphviz DOT format using default payload labels when streamable.
	/// @details When @c NodeData or @c EdgeData is convertible to @c std::string_view or stream-insertable via
	/// @c operator<<, its formatted value is used as the DOT label; otherwise labels are omitted.
	/// @tparam Graph Any specialization of @ref basic_graph.
	/// @param graph Graph to serialize.
	/// @param name Graph name in the DOT header.
	/// @return Graphviz DOT string.
	template <typename Graph>
	[[nodiscard]] std::string graph_to_dot( const Graph& graph, const std::string_view name = "graph" )
	{
		return graph_to_dot(
			graph,
			[ &graph ]( const typename Graph::node_handle node ) -> std::string {
				if constexpr ( Graph::has_node_data )
				{
					return detail::default_dot_value_label( graph[ node ] );
				}
				else
				{
					( void )graph;
					( void )node;
					return {};
				}
			},
			[ &graph ]( const typename Graph::edge_handle edge ) -> std::string {
				if constexpr ( Graph::has_edge_data )
				{
					return detail::default_dot_value_label( graph[ edge ] );
				}
				else
				{
					( void )graph;
					( void )edge;
					return {};
				}
			},
			name
		);
	}
}
