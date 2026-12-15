#pragma once

#include <cstddef>
#include <iterator>

namespace test
{
	template <typename T>
	struct input_iterator
	{
		using difference_type = std::ptrdiff_t;
		using value_type = T;

		const T* m_current = nullptr;

		[[nodiscard]] constexpr T operator*() const
		{
			return *m_current;
		}

		constexpr input_iterator& operator++() noexcept
		{
			++m_current;
			return *this;
		}

		constexpr void operator++( int ) noexcept
		{
			++m_current;
		}

		constexpr bool operator==( const input_iterator& ) const noexcept = default;
	};

	static_assert( std::input_iterator<input_iterator<int>> && !std::forward_iterator<input_iterator<int>> );
}
