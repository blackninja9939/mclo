#pragma once

namespace test
{
	struct less_only_value
	{
		int m_value = 0;

		[[nodiscard]] constexpr bool operator==( const less_only_value& ) const noexcept = default;
		[[nodiscard]] constexpr bool operator<( const less_only_value& other ) const noexcept
		{
			return m_value < other.m_value;
		}
	};

	struct immovable_value
	{
		constexpr explicit immovable_value( const int value ) noexcept
			: m_value( value )
		{
		}

		immovable_value( const immovable_value& ) = delete;
		immovable_value& operator=( const immovable_value& ) = delete;
		immovable_value( immovable_value&& ) = delete;
		immovable_value& operator=( immovable_value&& ) = delete;

		int m_value;
	};

	struct non_default_constructible
	{
		constexpr explicit non_default_constructible( const int value ) noexcept
			: m_value( value )
		{
		}

		int m_value;
	};

	struct multiplier
	{
		int m_factor;

		[[nodiscard]] constexpr int operator()( const int value ) const
		{
			return value * m_factor;
		}
	};

	enum class five_value_enum
	{
		first,
		second,
		third,
		fourth,
		fifth,
		enum_size,
	};
}
