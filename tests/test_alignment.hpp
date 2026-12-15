#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace test
{
	[[nodiscard]] inline bool is_aligned_ptr( const void* ptr, const std::size_t alignment ) noexcept
	{
		return reinterpret_cast<std::uintptr_t>( ptr ) % alignment == 0;
	}

	template <std::size_t Alignment>
	struct alignas( Alignment ) over_aligned
	{
		std::array<int, Alignment / sizeof( int )> m_values{};
	};
}
