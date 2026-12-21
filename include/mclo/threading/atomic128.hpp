#pragma once

#include "mclo/debug/assert.hpp"
#include "mclo/memory/detail/clear_padding.hpp"
#include "mclo/platform/arch_detection.hpp"
#include "mclo/platform/compiler_detection.hpp"

#include <atomic>
#include <bit>
#include <cstdint>
#include <cstring>
#include <memory>
#include <type_traits>

/// @brief Defined to @c 1 when the platform provides a native 128-bit atomic compare exchange (x86-64 and ARM64),
/// and @c 0 otherwise.
#if ( defined( MCLO_ARCH_X86 ) || defined( MCLO_ARCH_ARM ) ) && defined( MCLO_ARCH_64BIT )
#define MCLO_HAS_ATOMIC128 1
#else
#define MCLO_HAS_ATOMIC128 0
#endif

#if MCLO_HAS_ATOMIC128 && defined( MCLO_COMPILER_MSVC )
#include <intrin.h>
#endif

namespace mclo
{
	namespace detail
	{
#if defined( MCLO_COMPILER_GCC_COMPATIBLE ) && defined( MCLO_ARCH_ARM ) && MCLO_HAS_ATOMIC128
		__extension__ using storage128 = unsigned __int128;
		static_assert( sizeof( storage128 ) == 16 );

		[[nodiscard]] constexpr int to_builtin_memory_order( const std::memory_order order ) noexcept
		{
			switch ( order )
			{
				case std::memory_order_relaxed:
					return __ATOMIC_RELAXED;
				case std::memory_order_consume:
					return __ATOMIC_CONSUME;
				case std::memory_order_acquire:
					return __ATOMIC_ACQUIRE;
				case std::memory_order_release:
					return __ATOMIC_RELEASE;
				case std::memory_order_acq_rel:
					return __ATOMIC_ACQ_REL;
				case std::memory_order_seq_cst:
					return __ATOMIC_SEQ_CST;
				default:
					MCLO_UNREACHABLE( "Invalid memory order" );
			}
		}
#else
		struct alignas( 16 ) storage128
		{
			std::uint64_t m_low = 0;
			std::uint64_t m_high = 0;
		};
		static_assert( sizeof( storage128 ) == 16 );
#endif

#if ( defined( MCLO_COMPILER_MSVC ) || defined( MCLO_ARCH_ARM ) ) && MCLO_HAS_ATOMIC128
		[[nodiscard]] constexpr std::memory_order strongest_memory_order(
			const std::memory_order success, const std::memory_order failure
		) noexcept
		{
			constexpr auto is_acquire = []( const std::memory_order order ) {
				return order == std::memory_order_consume || order == std::memory_order_acquire
					|| order == std::memory_order_acq_rel;
			};
			constexpr auto is_release = []( const std::memory_order order ) {
				return order == std::memory_order_release || order == std::memory_order_acq_rel;
			};

			if ( success == std::memory_order_seq_cst || failure == std::memory_order_seq_cst )
			{
				return std::memory_order_seq_cst;
			}
			const bool acquire = is_acquire( success ) || is_acquire( failure );
			const bool release = is_release( success );
			if ( acquire && release )
			{
				return std::memory_order_acq_rel;
			}
			if ( release )
			{
				return std::memory_order_release;
			}
			if ( acquire )
			{
				return std::memory_order_acquire;
			}
			return std::memory_order_relaxed;
		}
#endif

#if defined( MCLO_COMPILER_MSVC ) && MCLO_HAS_ATOMIC128
		// Returns non-zero on success. On failure @p expected is updated with the current value.
		[[nodiscard]] inline unsigned char atomic128_compare_exchange(
			storage128* const destination,
			const storage128 desired,
			storage128* const expected,
			const std::memory_order order
		) noexcept
		{
			__int64* const target = reinterpret_cast<__int64*>( destination );
			__int64* const comparand = reinterpret_cast<__int64*>( expected );
			const __int64 high = static_cast<__int64>( desired.m_high );
			const __int64 low = static_cast<__int64>( desired.m_low );
#if defined( MCLO_ARCH_ARM )
			switch ( order )
			{
				case std::memory_order_relaxed:
					return _InterlockedCompareExchange128_nf( target, high, low, comparand );
				case std::memory_order_consume:
				case std::memory_order_acquire:
					return _InterlockedCompareExchange128_acq( target, high, low, comparand );
				case std::memory_order_release:
					return _InterlockedCompareExchange128_rel( target, high, low, comparand );
				case std::memory_order_acq_rel:
				case std::memory_order_seq_cst:
					return _InterlockedCompareExchange128( target, high, low, comparand );
				default:
					MCLO_UNREACHABLE( "Invalid memory order for atomic compare exchange" );
			}
#else
			// x86-64 only provides the full barrier form, which is always at least as strong as requested.
			( void )order;
			return _InterlockedCompareExchange128( target, high, low, comparand );
#endif
		}
#elif defined( MCLO_COMPILER_GCC_COMPATIBLE ) && defined( MCLO_ARCH_X86 ) && MCLO_HAS_ATOMIC128
		// Emit lock cmpxchg16b directly so GCC and Clang inline it on x86-64 without requiring -mcx16 globally or
		// linking libatomic (which does not exist on Windows). lock cmpxchg16b is always a full barrier.
		// Swap rbx via a scratch register rather than using a "b" constraint so this compiles when rbx is reserved as
		// the base pointer (e.g. under ASan stack realignment or PIC).
		[[nodiscard]] inline bool atomic128_compare_exchange_x64(
			storage128* const destination, const storage128 desired, storage128& expected
		) noexcept
		{
			bool succeeded;
			std::uint64_t low = desired.m_low;
			__asm__ __volatile__(
				"xchgq %%rbx, %[low]\n\t"
				"lock cmpxchg16b (%[dst])\n\t"
				"xchgq %%rbx, %[low]"
				: "=@ccz"( succeeded ), "+a"( expected.m_low ), "+d"( expected.m_high ), [low] "+&r"( low )
				: [dst] "S"( destination ), "c"( desired.m_high )
				: "memory"
			);
			return succeeded;
		}
#endif
	}

	/// @brief A lock-free atomic over a 16 byte trivially copyable type using a 128-bit compare exchange.
	/// @details On x86-64 this lowers to @c cmpxchg16b (@c _InterlockedCompareExchange128 on MSVC, the @c __atomic
	/// builtins on GCC and Clang); on ARM64 it lowers to the 128-bit load/store exclusive pair. The full 128 bit width
	/// allows pairing a pointer with a 64 bit counter without risking ABA on the counter, which is the basis for the
	/// lock-free @c atomic_shared_ptr.
	/// @tparam T An unqualified, trivially copyable 16-byte type supporting copy and move construction and assignment.
	/// @note Compare-exchange compares value bits, not @c operator==. Padding is cleared using compiler builtins.
	/// @pre On compilers without a padding-clearing builtin, @p T must have no padding bits.
	template <typename T>
	class atomic128
	{
		static_assert(
			MCLO_HAS_ATOMIC128, "atomic128 requires a 128-bit compare exchange, only x86-64 and ARM64 are supported"
		);
		static_assert( std::is_trivially_copyable_v<T>, "atomic128 requires a trivially copyable type" );
		static_assert( std::is_same_v<T, std::remove_cv_t<T>>, "atomic128 requires an unqualified type" );
		static_assert(
			std::is_trivially_copy_constructible_v<T> && std::is_trivially_move_constructible_v<T>
				&& std::is_trivially_copy_assignable_v<T> && std::is_trivially_move_assignable_v<T>,
			"atomic128 requires trivial copy and move construction and assignment"
		);
		static_assert( sizeof( T ) == 16, "atomic128 requires a 16 byte type" );
		static_assert( alignof( T ) <= 16, "atomic128 requires an alignment of at most 16 bytes" );

	public:
		/// @brief The trivially copyable value type stored in the atomic.
		using value_type = T;

		/// @brief Always @c true, an @c atomic128 is unconditionally lock-free on supported platforms.
		static constexpr bool is_always_lock_free = true;

		/// @brief Constructs the atomic holding a value-initialised (all bytes zero) value.
		constexpr atomic128() noexcept = default;

		/// @brief Constructs the atomic holding @p desired.
		/// @param desired The initial value.
		constexpr atomic128( const T desired ) noexcept
			: m_storage( to_storage( desired ) )
		{
		}

		atomic128( const atomic128& ) = delete;
		atomic128& operator=( const atomic128& ) = delete;

		/// @brief Checks whether operations on this atomic are lock-free.
		/// @return Always @c true.
		[[nodiscard]] bool is_lock_free() const noexcept
		{
			return true;
		}

		/// @brief Atomically loads the current value.
		/// @param order The memory order, must not be @c memory_order_release or @c memory_order_acq_rel.
		/// @return The value currently held.
		[[nodiscard]] T load( const std::memory_order order = std::memory_order_seq_cst ) const noexcept
		{
			MCLO_DEBUG_ASSERT(
				order != std::memory_order_release && order != std::memory_order_acq_rel,
				"Invalid memory order for atomic load"
			);
			return std::bit_cast<T>( load_storage( order ) );
		}

		/// @brief Atomically replaces the current value with @p desired.
		/// @param desired The value to store.
		/// @param order The memory order, must not be @c memory_order_consume, @c memory_order_acquire or
		/// @c memory_order_acq_rel.
		void store( const T desired, const std::memory_order order = std::memory_order_seq_cst ) noexcept
		{
			MCLO_DEBUG_ASSERT(
				order != std::memory_order_consume && order != std::memory_order_acquire
					&& order != std::memory_order_acq_rel,
				"Invalid memory order for atomic store"
			);
			store_storage( to_storage( desired ), order );
		}

		/// @brief Atomically replaces the current value with @p desired and returns the previous value.
		/// @param desired The value to store.
		/// @param order The memory order for the read-modify-write operation.
		/// @return The value held before the exchange.
		T exchange( const T desired, const std::memory_order order = std::memory_order_seq_cst ) noexcept
		{
			return std::bit_cast<T>( exchange_storage( to_storage( desired ), order ) );
		}

		/// @brief Atomically compares the current value with @p expected and, if they are equal, replaces it with
		/// @p desired.
		/// @param expected The value expected to be found; on failure it is updated with the actual current value.
		/// @param desired The value to store if the comparison succeeds.
		/// @param success The memory order to use if the comparison succeeds.
		/// @param failure The memory order to use if the comparison fails, must not be @c memory_order_release or
		/// @c memory_order_acq_rel.
		/// @return @c true if the value was exchanged, @c false otherwise.
		bool compare_exchange_strong(
			T& expected, const T desired, const std::memory_order success, const std::memory_order failure
		) noexcept
		{
			MCLO_DEBUG_ASSERT(
				failure != std::memory_order_release && failure != std::memory_order_acq_rel,
				"Invalid failure memory order for atomic compare exchange"
			);
			detail::storage128 expected_storage = to_storage( expected );
			const bool succeeded =
				compare_exchange_storage( expected_storage, to_storage( desired ), success, failure );
			if ( !succeeded )
			{
				expected = std::bit_cast<T>( expected_storage );
			}
			return succeeded;
		}

		/// @brief Atomically compares the current value with @p expected and, if they are equal, replaces it with
		/// @p desired.
		/// @param expected The value expected to be found; on failure it is updated with the actual current value.
		/// @param desired The value to store if the comparison succeeds.
		/// @param order The memory order to use for both the success and failure cases.
		/// @return @c true if the value was exchanged, @c false otherwise.
		bool compare_exchange_strong(
			T& expected, const T desired, const std::memory_order order = std::memory_order_seq_cst
		) noexcept
		{
			return compare_exchange_strong( expected, desired, order, fail_order( order ) );
		}

		/// @brief Equivalent to @c compare_exchange_strong; a 128-bit compare exchange never fails spuriously.
		/// @param expected The value expected to be found; on failure it is updated with the actual current value.
		/// @param desired The value to store if the comparison succeeds.
		/// @param success The memory order to use if the comparison succeeds.
		/// @param failure The memory order to use if the comparison fails, must not be @c memory_order_release or
		/// @c memory_order_acq_rel.
		/// @return @c true if the value was exchanged, @c false otherwise.
		bool compare_exchange_weak(
			T& expected, const T desired, const std::memory_order success, const std::memory_order failure
		) noexcept
		{
			return compare_exchange_strong( expected, desired, success, failure );
		}

		/// @brief Equivalent to @c compare_exchange_strong; a 128-bit compare exchange never fails spuriously.
		/// @param expected The value expected to be found; on failure it is updated with the actual current value.
		/// @param desired The value to store if the comparison succeeds.
		/// @param order The memory order to use for both the success and failure cases.
		/// @return @c true if the value was exchanged, @c false otherwise.
		bool compare_exchange_weak(
			T& expected, const T desired, const std::memory_order order = std::memory_order_seq_cst
		) noexcept
		{
			return compare_exchange_strong( expected, desired, order, fail_order( order ) );
		}

	private:
		[[nodiscard]] static constexpr detail::storage128 to_storage( const T& value ) noexcept
		{
			if constexpr ( MCLO_DETAIL_HAS_CLEAR_PADDING && !std::has_unique_object_representations_v<T> )
			{
				if ( !std::is_constant_evaluated() )
				{
					T normalized = value;
					detail::clear_padding( normalized );
					// Even after clearing, source padding is not part of the value representation for bit_cast.
					detail::storage128 storage;
					std::memcpy( static_cast<void*>( &storage ), std::addressof( normalized ), sizeof( storage ) );
					return storage;
				}
			}
			return std::bit_cast<detail::storage128>( value );
		}

		[[nodiscard]] static constexpr std::memory_order fail_order( const std::memory_order order ) noexcept
		{
			switch ( order )
			{
				case std::memory_order_acq_rel:
					return std::memory_order_acquire;
				case std::memory_order_release:
					return std::memory_order_relaxed;
				default:
					return order;
			}
		}

		[[nodiscard]] detail::storage128 load_storage( const std::memory_order order ) const noexcept
		{
#if defined( MCLO_COMPILER_MSVC ) || defined( MCLO_ARCH_X86 )
			detail::storage128 expected{};
			// A compare against zero never modifies the storage, it just reads the current value into expected.
			( void )compare_exchange_storage( expected, detail::storage128{}, order, order );
			return expected;
#else
			return __atomic_load_n( &m_storage, detail::to_builtin_memory_order( order ) );
#endif
		}

		void store_storage( const detail::storage128 desired, const std::memory_order order ) noexcept
		{
#if defined( MCLO_COMPILER_MSVC ) || defined( MCLO_ARCH_X86 )
			detail::storage128 expected = load_storage( std::memory_order_relaxed );
			while ( !compare_exchange_storage( expected, desired, order, std::memory_order_relaxed ) )
			{
			}
#else
			__atomic_store_n( &m_storage, desired, detail::to_builtin_memory_order( order ) );
#endif
		}

		[[nodiscard]] detail::storage128 exchange_storage(
			const detail::storage128 desired, const std::memory_order order
		) noexcept
		{
#if defined( MCLO_COMPILER_MSVC ) || defined( MCLO_ARCH_X86 )
			detail::storage128 expected = load_storage( std::memory_order_relaxed );
			while ( !compare_exchange_storage( expected, desired, order, std::memory_order_relaxed ) )
			{
			}
			return expected;
#else
			return __atomic_exchange_n( &m_storage, desired, detail::to_builtin_memory_order( order ) );
#endif
		}

		bool compare_exchange_storage(
			detail::storage128& expected,
			const detail::storage128 desired,
			const std::memory_order success,
			const std::memory_order failure
		) const noexcept
		{
#if defined( MCLO_COMPILER_MSVC )
			return detail::atomic128_compare_exchange(
					   &m_storage, desired, &expected, detail::strongest_memory_order( success, failure )
				   )
				!= 0;
#elif defined( MCLO_ARCH_X86 )
			( void )success;
			( void )failure;
			return detail::atomic128_compare_exchange_x64( &m_storage, desired, expected );
#else
			// Unlike C++17 and later, GCC's builtin requires success to be at least as strong as failure.
			return __atomic_compare_exchange_n(
				&m_storage,
				&expected,
				desired,
				false,
				detail::to_builtin_memory_order( detail::strongest_memory_order( success, failure ) ),
				detail::to_builtin_memory_order( failure )
			);
#endif
		}

		alignas( 16 ) mutable detail::storage128 m_storage{};
	};
}
