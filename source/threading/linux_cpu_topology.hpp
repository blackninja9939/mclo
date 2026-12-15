#pragma once

#include "mclo/threading/cpu_topology.hpp"

#include <bit>
#include <charconv>
#include <cstdint>
#include <string>
#include <string_view>

namespace mclo::detail
{
	// PMU CPU lists use decimal ranges (e.g. "0-7,10,12-15"), unlike the hexadecimal thread_siblings masks.
	[[nodiscard]] inline std::uint64_t parse_linux_cpu_list( const std::string_view text )
	{
		std::uint64_t mask = 0;
		const char* cursor = text.data();
		const char* const end = cursor + text.size();
		while ( cursor != end )
		{
			unsigned int first = 0;
			const auto start = std::from_chars( cursor, end, first );
			if ( start.ec != std::errc{} )
			{
				return 0;
			}
			cursor = start.ptr;
			unsigned int last = first;
			if ( cursor != end && *cursor == '-' )
			{
				const auto finish = std::from_chars( cursor + 1, end, last );
				if ( finish.ec != std::errc{} || last < first )
				{
					return 0;
				}
				cursor = finish.ptr;
			}
			for ( unsigned int cpu = first; cpu < 64 && cpu <= last; ++cpu )
			{
				mask |= std::uint64_t{ 1 } << cpu;
			}
			if ( cursor != end && ( *cursor++ != ',' || cursor == end ) )
			{
				return 0;
			}
		}
		return mask;
	}

	// Scheduler capacity accounts for work per cycle as well as frequency. Boost frequency alone does not.
	[[nodiscard]] inline std::uint64_t linux_high_capacity_mask( const cpu_topology& topology, const auto& read_line )
	{
		unsigned long max_capacity = 0;
		std::uint64_t mask = 0;
		for ( const cpu_core& core : topology.m_cores )
		{
			const int cpu = std::countr_zero( core.m_logical_mask );
			const auto text = read_line( "/sys/devices/system/cpu/cpu" + std::to_string( cpu ) + "/cpu_capacity" );
			if ( !text )
			{
				return 0;
			}
			unsigned long capacity = 0;
			const char* const end = text->data() + text->size();
			const auto [ ptr, ec ] = std::from_chars( text->data(), end, capacity );
			if ( ec != std::errc{} || ptr != end || capacity == 0 )
			{
				return 0;
			}
			if ( capacity > max_capacity )
			{
				max_capacity = capacity;
				mask = 0;
			}
			if ( capacity == max_capacity )
			{
				mask |= core.m_logical_mask;
			}
		}
		return mask;
	}

	inline void classify_linux_cores( cpu_topology& topology, const auto& read_line )
	{
		const auto core_list = read_line( "/sys/bus/event_source/devices/cpu_core/cpus" );
		const auto atom_list = read_line( "/sys/bus/event_source/devices/cpu_atom/cpus" );
		std::uint64_t performance = 0;
		std::uint64_t efficiency = 0;
		if ( core_list || atom_list )
		{
			if ( !core_list || !atom_list )
			{
				return;
			}
			performance = parse_linux_cpu_list( *core_list );
			efficiency = parse_linux_cpu_list( *atom_list );
			if ( performance & efficiency )
			{
				return;
			}
		}
		else
		{
			performance = linux_high_capacity_mask( topology, read_line );
			efficiency = ~performance;
		}

		// Every represented core, including all its SMT siblings, must belong to exactly one class.
		std::uint64_t represented = 0;
		for ( const cpu_core& core : topology.m_cores )
		{
			const std::uint64_t mask = core.m_logical_mask;
			if ( ( mask & performance ) != mask && ( mask & efficiency ) != mask )
			{
				return;
			}
			represented |= mask;
		}
		if ( ( represented & performance ) && ( represented & efficiency ) )
		{
			topology.m_is_hybrid = true;
			for ( cpu_core& core : topology.m_cores )
			{
				core.m_class = core.m_logical_mask & performance ? core_class::performance : core_class::efficiency;
			}
		}
	}
}
