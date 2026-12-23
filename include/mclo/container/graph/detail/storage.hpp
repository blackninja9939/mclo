#pragma once

#include "mclo/container/dynamic_bitset.hpp"
#include "mclo/container/small_vector.hpp"

#include <cstddef>
#include <limits>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

namespace mclo::detail
{
	using small_graph_bitset = mclo::dynamic_bitset<std::size_t, mclo::small_vector<std::size_t, 8>>;
	template <typename Traits>
	struct graph_node_tag
	{
	};

	template <typename Traits>
	struct graph_edge_tag
	{
	};

	template <typename T, typename Allocator>
	struct graph_payload_storage
	{
		using alloc_type = typename std::allocator_traits<Allocator>::template rebind_alloc<T>;
		using vector_type = std::vector<T, alloc_type>;

		vector_type data;

		graph_payload_storage() noexcept( std::is_nothrow_default_constructible_v<vector_type> ) = default;

		explicit graph_payload_storage( const Allocator& alloc ) noexcept
			: data( alloc_type( alloc ) )
		{
		}

		graph_payload_storage( const graph_payload_storage& other, const Allocator& alloc )
			: data( other.data, alloc_type( alloc ) )
		{
		}

		graph_payload_storage( graph_payload_storage&& other, const Allocator& alloc )
			: data( std::move( other.data ), alloc_type( alloc ) )
		{
		}

		void swap( graph_payload_storage& other ) noexcept
		{
			data.swap( other.data );
		}
	};

	template <typename Allocator>
	struct graph_payload_storage<void, Allocator>
	{
		graph_payload_storage() noexcept = default;
		explicit graph_payload_storage( const Allocator& ) noexcept
		{
		}
		graph_payload_storage( const graph_payload_storage&, const Allocator& ) noexcept
		{
		}
		graph_payload_storage( graph_payload_storage&&, const Allocator& ) noexcept
		{
		}
		void swap( graph_payload_storage& ) noexcept
		{
		}
	};

	template <typename IndexType>
	struct directed_node_meta
	{
		static constexpr IndexType invalid = std::numeric_limits<IndexType>::max();

		IndexType first_out = invalid;
		IndexType first_in = invalid;
		IndexType out_degree = 0;
		IndexType in_degree = 0;
	};

	template <typename IndexType>
	struct undirected_node_meta
	{
		static constexpr IndexType invalid = std::numeric_limits<IndexType>::max();

		IndexType first_edge = invalid;
		IndexType degree = 0;
	};

	template <typename IndexType>
	struct directed_edge_meta
	{
		static constexpr IndexType invalid = std::numeric_limits<IndexType>::max();

		IndexType source = invalid;
		IndexType target = invalid;
		IndexType next_out = invalid;
		IndexType prev_out = invalid;
		IndexType next_in = invalid;
		IndexType prev_in = invalid;
	};

	template <typename IndexType>
	struct undirected_edge_meta
	{
		static constexpr IndexType invalid = std::numeric_limits<IndexType>::max();

		IndexType u = invalid;
		IndexType v = invalid;
		IndexType next_u = invalid;
		IndexType prev_u = invalid;
		IndexType next_v = invalid;
		IndexType prev_v = invalid;
	};

	template <typename IndexType, typename Allocator, bool Enabled>
	struct dag_topological_storage
	{
		dag_topological_storage() noexcept = default;
		explicit dag_topological_storage( const Allocator& ) noexcept
		{
		}
		dag_topological_storage( const dag_topological_storage&, const Allocator& ) noexcept
		{
		}
		dag_topological_storage( dag_topological_storage&&, const Allocator& ) noexcept
		{
		}
		void swap( dag_topological_storage& ) noexcept
		{
		}
	};

	template <typename IndexType, typename Allocator>
	struct dag_topological_storage<IndexType, Allocator, true>
	{
		using alloc_type = typename std::allocator_traits<Allocator>::template rebind_alloc<IndexType>;
		using vector_type = std::vector<IndexType, alloc_type>;

		vector_type positions;
		vector_type nodes;

		dag_topological_storage() noexcept( std::is_nothrow_default_constructible_v<vector_type> ) = default;

		explicit dag_topological_storage( const Allocator& alloc ) noexcept
			: positions( alloc_type( alloc ) )
			, nodes( alloc_type( alloc ) )
		{
		}

		dag_topological_storage( const dag_topological_storage& other, const Allocator& alloc )
			: positions( other.positions, alloc_type( alloc ) )
			, nodes( other.nodes, alloc_type( alloc ) )
		{
		}

		dag_topological_storage( dag_topological_storage&& other, const Allocator& alloc )
			: positions( std::move( other.positions ), alloc_type( alloc ) )
			, nodes( std::move( other.nodes ), alloc_type( alloc ) )
		{
		}

		void swap( dag_topological_storage& other ) noexcept
		{
			positions.swap( other.positions );
			nodes.swap( other.nodes );
		}
	};

	template <typename Data, typename HandleType>
	struct graph_emplace_result_selector
	{
		struct type
		{
			/// @brief Reference to the newly constructed payload.
			Data& data;

			/// @brief Handle referring to the newly created graph element.
			HandleType handle;
		};
	};

	template <typename HandleType>
	struct graph_emplace_result_selector<void, HandleType>
	{
		struct type
		{
		};
	};

	// Manages generational slot indirection, dense-to-slot reverse mapping, and FIFO slot free list.
	template <typename HandleType, typename Allocator>
	struct graph_slot_pool
	{
		using handle_type = HandleType;
		using size_type = typename HandleType::representation_type;
		using slot_alloc_type = typename std::allocator_traits<Allocator>::template rebind_alloc<handle_type>;
		using index_alloc_type = typename std::allocator_traits<Allocator>::template rebind_alloc<size_type>;

		std::vector<handle_type, slot_alloc_type> slots;
		std::vector<size_type, index_alloc_type> dense_to_slot;
		size_type free_head = 0;
		size_type free_tail = 0;

		graph_slot_pool() noexcept(
			std::is_nothrow_default_constructible_v<std::vector<handle_type, slot_alloc_type>>
			&& std::is_nothrow_default_constructible_v<std::vector<size_type, index_alloc_type>>
		) = default;

		explicit graph_slot_pool( const Allocator& alloc ) noexcept
			: slots( slot_alloc_type( alloc ) )
			, dense_to_slot( index_alloc_type( alloc ) )
		{
		}

		graph_slot_pool( const graph_slot_pool& other, const Allocator& alloc )
			: slots( other.slots, slot_alloc_type( alloc ) )
			, dense_to_slot( other.dense_to_slot, index_alloc_type( alloc ) )
			, free_head( other.free_head )
			, free_tail( other.free_tail )
		{
		}

		graph_slot_pool( graph_slot_pool&& other, const Allocator& alloc )
			: slots( std::move( other.slots ), slot_alloc_type( alloc ) )
			, dense_to_slot( std::move( other.dense_to_slot ), index_alloc_type( alloc ) )
			, free_head( std::exchange( other.free_head, 0 ) )
			, free_tail( std::exchange( other.free_tail, 0 ) )
		{
		}

		[[nodiscard]] size_type slot_count() const noexcept
		{
			return static_cast<size_type>( slots.size() );
		}

		[[nodiscard]] size_type live_count() const noexcept
		{
			return static_cast<size_type>( dense_to_slot.size() );
		}

		void reserve( const size_type count )
		{
			slots.reserve( count );
			dense_to_slot.reserve( count );
		}

		[[nodiscard]] size_type valid_index( const handle_type handle ) const noexcept
		{
			const size_type count = live_count();
			if ( handle.index >= slot_count() )
			{
				return count;
			}
			const handle_type entry = slots[ handle.index ];
			if ( entry.generation != handle.generation || entry.index >= count
				 || dense_to_slot[ entry.index ] != handle.index )
			{
				return count;
			}
			return entry.index;
		}

		[[nodiscard]] handle_type handle_for_dense( const size_type dense_idx ) const noexcept
		{
			const size_type slot = dense_to_slot[ dense_idx ];
			return handle_type{ slot, slots[ slot ].generation };
		}

		struct pending_slot
		{
			size_type slot_idx;
			bool created_new;
		};

		[[nodiscard]] pending_slot prepare_allocate( const size_type dense_idx )
		{
			const size_type slot_idx = free_head;
			const bool created_new = slot_idx == slot_count();
			if ( created_new )
			{
				slots.push_back( handle_type{ dense_idx, {} } );
			}
			return pending_slot{ slot_idx, created_new };
		}

		void rollback_allocate( const pending_slot pending, const size_type prev_dense_count ) noexcept
		{
			if ( dense_to_slot.size() > prev_dense_count )
			{
				dense_to_slot.pop_back();
			}
			if ( pending.created_new )
			{
				slots.pop_back();
			}
		}

		[[nodiscard]] handle_type commit_allocate( const pending_slot pending, const size_type dense_idx ) noexcept
		{
			handle_type& entry = slots[ pending.slot_idx ];
			if ( pending.slot_idx == free_tail )
			{
				free_head = free_tail = slot_count();
			}
			else
			{
				free_head = entry.index;
			}
			entry.index = dense_idx;
			return handle_type{ pending.slot_idx, entry.generation };
		}

		void swap_pop( const size_type dense_idx, const size_type last_idx ) noexcept
		{
			const size_type removed_slot = dense_to_slot[ dense_idx ];
			if ( dense_idx != last_idx ) [[likely]]
			{
				const size_type moved_slot = dense_to_slot[ last_idx ];
				dense_to_slot[ dense_idx ] = moved_slot;
				slots[ moved_slot ].index = dense_idx;
			}
			dense_to_slot.pop_back();

			increment_generation( slots[ removed_slot ] );
			if ( free_head == slot_count() )
			{
				free_head = removed_slot;
			}
			else
			{
				slots[ free_tail ].index = removed_slot;
			}
			free_tail = removed_slot;
		}

		void clear() noexcept
		{
			dense_to_slot.clear();
			const size_type count = slot_count();
			if ( count == 0 )
			{
				free_head = 0;
				free_tail = 0;
				return;
			}

			free_head = 0;
			for ( size_type i = 0; i < count; ++i )
			{
				slots[ i ].index = i + 1;
				increment_generation( slots[ i ] );
			}
			free_tail = count - 1;
			slots[ free_tail ].index = free_tail;
		}

		void reset() noexcept
		{
			slots.clear();
			dense_to_slot.clear();
			free_head = 0;
			free_tail = 0;
		}

		void swap( graph_slot_pool& other ) noexcept
		{
			using std::swap;
			slots.swap( other.slots );
			dense_to_slot.swap( other.dense_to_slot );
			swap( free_head, other.free_head );
			swap( free_tail, other.free_tail );
		}

	private:
		static void increment_generation( handle_type& handle ) noexcept
		{
			handle.generation = ( static_cast<size_type>( handle.generation ) + 1u ) & handle_type::max_generation;
		}
	};
}
