#pragma once

// Allow users to provide their own assert configuration header, which can override the default behaviour of the macros
// defined here. This is useful for projects that want to integrate with their own logging or error handling systems or
// for projects that want to disable assertions in certain build configurations.
#ifdef MCLO_ASSERT_CONFIG_HEADER
#include MCLO_ASSERT_CONFIG_HEADER
#endif

#include "mclo/debug/breakpoint.hpp"
#include "mclo/debug/unreachable.hpp"
#include "mclo/platform/compiler_detection.hpp"
#include "mclo/platform/pretty_function.hpp"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <type_traits>

namespace mclo::detail
{
	struct assert_arg
	{
		enum class kind : std::uint8_t
		{
			unknown,
			boolean,
			character,
			signed_int,
			unsigned_int,
			floating,
			pointer,
			string,
		};

		kind type = kind::unknown;
		union
		{
			bool boolean_value;
			char character_value;
			std::int64_t signed_value;
			std::uint64_t unsigned_value;
			double floating_value;
			const void* pointer_value;
			std::string_view string_value;
		};

		constexpr assert_arg() noexcept
			: type( kind::unknown )
			, pointer_value( nullptr )
		{
		}
	};

	template <typename T>
	[[nodiscard]] constexpr assert_arg make_assert_arg( const T& arg ) noexcept
	{
		assert_arg result{};
		using decayed_t = std::remove_cvref_t<T>;

		if constexpr ( std::same_as<decayed_t, bool> )
		{
			result.type = assert_arg::kind::boolean;
			result.boolean_value = arg;
		}
		else if constexpr ( std::same_as<decayed_t, char> )
		{
			result.type = assert_arg::kind::character;
			result.character_value = arg;
		}
		else if constexpr ( std::signed_integral<decayed_t> )
		{
			result.type = assert_arg::kind::signed_int;
			result.signed_value = static_cast<std::int64_t>( arg );
		}
		else if constexpr ( std::unsigned_integral<decayed_t> )
		{
			result.type = assert_arg::kind::unsigned_int;
			result.unsigned_value = static_cast<std::uint64_t>( arg );
		}
		else if constexpr ( std::floating_point<decayed_t> )
		{
			result.type = assert_arg::kind::floating;
			result.floating_value = static_cast<double>( arg );
		}
		else if constexpr ( std::is_enum_v<decayed_t> )
		{
			return make_assert_arg( static_cast<std::underlying_type_t<decayed_t>>( arg ) );
		}
		else if constexpr ( std::same_as<decayed_t, std::nullptr_t> )
		{
			result.type = assert_arg::kind::pointer;
			result.pointer_value = nullptr;
		}
		else if constexpr ( std::same_as<decayed_t, const char*> || std::same_as<decayed_t, char*> )
		{
			if ( arg == nullptr )
			{
				result.type = assert_arg::kind::pointer;
				result.pointer_value = nullptr;
			}
			else
			{
				result.type = assert_arg::kind::string;
				result.string_value = std::string_view( arg );
			}
		}
		else if constexpr ( std::convertible_to<const T&, std::string_view> )
		{
			result.type = assert_arg::kind::string;
			result.string_value = std::string_view( arg );
		}
		else if constexpr ( std::is_pointer_v<decayed_t> && !std::is_function_v<std::remove_pointer_t<decayed_t>> )
		{
			result.type = assert_arg::kind::pointer;
			result.pointer_value = const_cast<const void*>( static_cast<const volatile void*>( arg ) );
		}

		return result;
	}

	[[noreturn]] void assert_failed(
		const char* expression,
		const char* function,
		const char* file,
		const unsigned line,
		const char* message,
		const assert_arg* args,
		const std::size_t arg_count
	) noexcept;

	[[noreturn]] inline void assert_failed(
		const char* expression, const char* function, const char* file, const unsigned line
	) noexcept
	{
		mclo::breakpoint_if_debugging();
		assert_failed( expression, function, file, line, nullptr, nullptr, 0 );
	}

	[[noreturn]] inline void assert_failed(
		const char* expression, const char* function, const char* file, const unsigned line, const char* message
	) noexcept
	{
		mclo::breakpoint_if_debugging();
		assert_failed( expression, function, file, line, message, nullptr, 0 );
	}

	template <typename... Args>
		requires( sizeof...( Args ) > 0 )
	[[noreturn]] void assert_failed(
		const char* expression,
		const char* function,
		const char* file,
		const unsigned line,
		const char* message,
		const Args&... args
	) noexcept
	{
		mclo::breakpoint_if_debugging();
		const assert_arg packed_args[ sizeof...( Args ) ] = { make_assert_arg( args )... };
		assert_failed( expression, function, file, line, message, packed_args, sizeof...( Args ) );
	}
}

#ifdef NDEBUG
#define MCLO_DETAIL_DEBUG_ASSERT( EXPR, ... ) ( ( void )0 )
#else
#define MCLO_DETAIL_DEBUG_ASSERT( EXPR, ... )                                                                          \
	do                                                                                                                 \
	{                                                                                                                  \
		if ( !( EXPR ) ) [[unlikely]]                                                                                  \
		{                                                                                                              \
			mclo::detail::assert_failed( #EXPR, MCLO_PRETTY_FUNCTION, __FILE__, __LINE__ __VA_OPT__(, __VA_ARGS__ ) ); \
		}                                                                                                              \
	}                                                                                                                  \
	while ( 0 )
#endif

#define MCLO_DETAIL_ASSERT( EXPR, ... )                                                                                \
	do                                                                                                                 \
	{                                                                                                                  \
		if ( !( EXPR ) ) [[unlikely]]                                                                                  \
		{                                                                                                              \
			mclo::detail::assert_failed( #EXPR, MCLO_PRETTY_FUNCTION, __FILE__, __LINE__ __VA_OPT__(, __VA_ARGS__ ) ); \
		}                                                                                                              \
	}                                                                                                                  \
	while ( 0 )

#ifdef NDEBUG
// Prefer the cross platform attribute when available in C++23+, otherwise fall back to compiler-specific extensions
#if __cplusplus >= 202302L && __has_cpp_attribute( assume )
#define MCLO_DETAIL_ASSUME( EXPR, ... ) [[assume( EXPR )]]
#elif defined( MCLO_COMPILER_CLANG )
#define MCLO_DETAIL_ASSUME( EXPR, ... ) __builtin_assume( EXPR )
#elif defined( MCLO_COMPILER_GCC )
#define MCLO_DETAIL_ASSUME( EXPR, ... ) __attribute__( ( assume( EXPR ) ) )
#elif defined( MCLO_COMPILER_MSVC )
#define MCLO_DETAIL_ASSUME( EXPR, ... ) __assume( EXPR )
#else
#define MCLO_DETAIL_ASSUME( EXPR, ... ) ( ( void )0 )
#endif
#else
#define MCLO_DETAIL_ASSUME( EXPR, ... )                                                                                \
	do                                                                                                                 \
	{                                                                                                                  \
		if ( !( EXPR ) ) [[unlikely]]                                                                                  \
		{                                                                                                              \
			mclo::detail::assert_failed( #EXPR, MCLO_PRETTY_FUNCTION, __FILE__, __LINE__ __VA_OPT__(, __VA_ARGS__ ) ); \
		}                                                                                                              \
	}                                                                                                                  \
	while ( 0 )
#endif

#define MCLO_DETAIL_PANIC( ... )                                                                                       \
	do                                                                                                                 \
	{                                                                                                                  \
		mclo::detail::assert_failed( "PANIC", MCLO_PRETTY_FUNCTION, __FILE__, __LINE__ __VA_OPT__(, __VA_ARGS__ ) );   \
	}                                                                                                                  \
	while ( 0 )

#ifdef NDEBUG
#define MCLO_DETAIL_UNREACHABLE( ... ) mclo::unreachable()
#else
#define MCLO_DETAIL_UNREACHABLE( ... )                                                                                 \
	do                                                                                                                 \
	{                                                                                                                  \
		mclo::detail::assert_failed(                                                                                   \
			"UNREACHABLE", MCLO_PRETTY_FUNCTION, __FILE__, __LINE__ __VA_OPT__(, __VA_ARGS__ )                         \
		);                                                                                                             \
	}                                                                                                                  \
	while ( 0 )
#endif

/// @brief Checks a programmer-error precondition in debug builds; compiled out entirely under @c NDEBUG.
/// @details Use for internal invariants that should be caught and fixed before shipping. The condition is not even
/// evaluated in release, so it must be free of required side effects.
/// @param EXPR The condition that must hold.
/// @param ... Optional message string followed by optional variables whose values are printed.
#ifndef MCLO_DEBUG_ASSERT
#define MCLO_DEBUG_ASSERT( EXPR, ... ) MCLO_DETAIL_DEBUG_ASSERT( EXPR __VA_OPT__(, __VA_ARGS__ ) )
#endif

/// @brief Checks a non-recoverable invariant in both debug and release builds.
/// @details Use for invariants that cannot be recovered from but could occur due to invalid user input. Unlike
/// @ref MCLO_DEBUG_ASSERT the condition is always evaluated and checked.
/// @param EXPR The condition that must hold.
/// @param ... Optional message string followed by optional variables whose values are printed.
#ifndef MCLO_ASSERT
#define MCLO_ASSERT( EXPR, ... ) MCLO_DETAIL_ASSERT( EXPR __VA_OPT__(, __VA_ARGS__ ) )
#endif

/// @brief Checks a condition in debug builds; in release acts as an optimisation hint that the condition is true.
/// @details Use for conditions that are impossible by design. In release builds a false condition is undefined
/// behaviour rather than a checked failure, so the condition must be free of required side effects.
/// @param EXPR The condition that is assumed to hold.
/// @param ... Optional message string followed by optional variables whose values are printed.
#ifndef MCLO_ASSUME
#define MCLO_ASSUME( EXPR, ... ) MCLO_DETAIL_ASSUME( EXPR __VA_OPT__(, __VA_ARGS__ ) )
#endif

/// @brief Unconditionally fails in both debug and release builds; an unconditional @ref MCLO_ASSERT.
/// @details Use for code paths that should never run.
/// @param ... Optional message string followed by optional variables whose values are printed.
#ifndef MCLO_PANIC
#define MCLO_PANIC( ... ) MCLO_DETAIL_PANIC( __VA_ARGS__ )
#endif

/// @brief Fails in debug builds; in release acts as an optimisation hint that the path is unreachable.
/// @details Use for code paths that should be unreachable; an unconditional @ref MCLO_ASSUME.
/// @param ... Optional message string followed by optional variables whose values are printed.
#ifndef MCLO_UNREACHABLE
#define MCLO_UNREACHABLE( ... ) MCLO_DETAIL_UNREACHABLE( __VA_ARGS__ )
#endif
