#pragma once

#include "mclo/debug/assert.hpp"
#include "mclo/platform/os_detection.hpp"
#include "mclo/threading/mutex.hpp"

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <utility>

namespace mclo
{
	/// @brief A condition variable that is functionally identical to @c std::condition_variable but optimised for size
	/// on Windows.
	/// @details Provides the same interface and semantics as @c std::condition_variable, operating on @c mclo::mutex.
	/// On Windows it stores only a single pointer and uses a native condition variable directly. @c
	/// std::condition_variable is implemented on top of the very same primitive, but for ABI stability reasons its
	/// standard library type is padded out to a much larger size, so this type is a drop-in replacement with a smaller
	/// footprint. On all other platforms it is simply an alias for @c std::condition_variable.
#ifdef MCLO_OS_WINDOWS
	class condition_variable
	{
		// Windows timed waits must be less than INFINITE milliseconds.
		static constexpr std::chrono::milliseconds max_wait_time{ std::chrono::hours{ 24 } };

		template <typename Rep, typename Period>
		[[nodiscard]] static std::chrono::steady_clock::time_point clamp_deadline(
			const std::chrono::duration<Rep, Period>& relative_time
		)
		{
			using clock = std::chrono::steady_clock;
			const auto now = clock::now();
			// Convert before rounding so large coarse durations such as hours::max() cannot overflow.
			const std::chrono::duration<double, clock::period> ticks( relative_time );
			if ( !( ticks > ticks.zero() ) )
			{
				return now;
			}
			if ( ticks >= clock::time_point::max() - now )
			{
				return clock::time_point::max();
			}
			return now + std::chrono::ceil<clock::duration>( ticks );
		}

	public:
		condition_variable() noexcept = default;
		~condition_variable() = default;

		condition_variable( const condition_variable& ) = delete;
		condition_variable& operator=( const condition_variable& ) = delete;

		void notify_one() noexcept;

		void notify_all() noexcept;

		void wait( std::unique_lock<mclo::mutex>& lock );

		template <typename Predicate>
		void wait( std::unique_lock<mclo::mutex>& lock, Predicate pred )
		{
			MCLO_DEBUG_ASSERT( lock.owns_lock(), "lock must be held" );
			while ( !pred() )
			{
				wait( lock );
			}
		}

		template <typename Rep, typename Period>
		std::cv_status wait_for(
			std::unique_lock<mclo::mutex>& lock, const std::chrono::duration<Rep, Period> relative_time
		)
		{
			MCLO_DEBUG_ASSERT( lock.owns_lock(), "lock must be held" );
			return wait_until( lock, clamp_deadline( relative_time ) );
		}

		template <typename Rep, typename Period, typename Predicate>
		bool wait_for(
			std::unique_lock<mclo::mutex>& lock, const std::chrono::duration<Rep, Period> relative_time, Predicate pred
		)
		{
			MCLO_DEBUG_ASSERT( lock.owns_lock(), "lock must be held" );
			return wait_until( lock, clamp_deadline( relative_time ), std::move( pred ) );
		}

		template <typename Clock, typename Duration>
		std::cv_status wait_until(
			std::unique_lock<mclo::mutex>& lock, const std::chrono::time_point<Clock, Duration> absolute_time
		)
		{
			static_assert( std::chrono::is_clock_v<Clock>, "Clock must be a clock type" );
			MCLO_DEBUG_ASSERT( lock.owns_lock(), "lock must be held" );
			const auto now = Clock::now();
			if ( !( absolute_time > now ) )
			{
				return std::cv_status::timeout;
			}

			const std::chrono::duration<double, std::milli> remaining( absolute_time - now );
			const auto ms =
				remaining >= max_wait_time ? max_wait_time : std::chrono::ceil<std::chrono::milliseconds>( remaining );
			if ( wait_for_ms( lock, static_cast<unsigned long>( ms.count() ) ) )
			{
				return std::cv_status::no_timeout;
			}

			// A notification may have arrived while reacquiring the mutex. Let the caller recheck the predicate.
			return Clock::now() < absolute_time ? std::cv_status::no_timeout : std::cv_status::timeout;
		}

		template <typename Clock, typename Duration, typename Predicate>
		bool wait_until(
			std::unique_lock<mclo::mutex>& lock,
			const std::chrono::time_point<Clock, Duration> absolute_time,
			Predicate pred
		)
		{
			static_assert( std::chrono::is_clock_v<Clock>, "Clock must be a clock type" );
			MCLO_DEBUG_ASSERT( lock.owns_lock(), "lock must be held" );
			while ( !pred() )
			{
				if ( wait_until( lock, absolute_time ) == std::cv_status::timeout )
				{
					return pred();
				}
			}
			return true;
		}

	private:
		bool wait_for_ms( std::unique_lock<mclo::mutex>& lock, unsigned long ms );

		alignas( void* ) std::byte m_buffer[ sizeof( void* ) ] = {};
	};
#else
	using std::condition_variable;
#endif
}
