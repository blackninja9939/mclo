#pragma once

namespace test
{
	struct destroy_tracker
	{
		explicit destroy_tracker( bool& destroyed ) noexcept
			: m_destroyed( &destroyed )
		{
		}

		~destroy_tracker()
		{
			*m_destroyed = true;
		}

		bool* m_destroyed;
	};

	struct lifetime_counters
	{
		int m_live = 0;
		int m_constructions = 0;
		int m_destructions = 0;
		int m_copies = 0;

		void reset() noexcept
		{
			m_constructions = 0;
			m_destructions = 0;
			m_copies = 0;
		}
	};

	template <bool Copyable = true>
	struct tracked_object
	{
		explicit tracked_object( lifetime_counters& counters ) noexcept
			: m_counters( counters )
		{
			++m_counters.m_live;
			++m_counters.m_constructions;
		}

		tracked_object( const tracked_object& other ) noexcept
			requires Copyable
			: tracked_object( other.m_counters )
		{
			++m_counters.m_copies;
		}

		tracked_object( tracked_object&& other ) noexcept
			: tracked_object( other.m_counters )
		{
		}

		tracked_object& operator=( const tracked_object& ) noexcept
			requires Copyable
		{
			return *this;
		}

		tracked_object& operator=( tracked_object&& ) noexcept
		{
			return *this;
		}

		~tracked_object()
		{
			--m_counters.m_live;
			++m_counters.m_destructions;
		}

		lifetime_counters& m_counters;
	};
}
