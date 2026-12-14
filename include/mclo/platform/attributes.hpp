#pragma once

#include "mclo/platform/compiler_detection.hpp"

// MSVC ABI layout attributes: check _MSC_VER rather than MCLO_COMPILER_MSVC because Clang targeting Windows (MSVC ABI)
// also defines _MSC_VER and requires __declspec(empty_bases) / __declspec(novtable) for layout compatibility.
#ifdef _MSC_VER
#define MCLO_DETAIL_EMPTY_BASES __declspec( empty_bases )
#define MCLO_DETAIL_NO_VTABLE __declspec( novtable )
#else
#define MCLO_DETAIL_EMPTY_BASES
#define MCLO_DETAIL_NO_VTABLE
#endif

// Under MSVC ABI (both cl.exe and clang++ on Windows), [[no_unique_address]] is ignored and [[msvc::no_unique_address]]
// is required instead.
#if defined( __has_cpp_attribute )
#if __has_cpp_attribute( msvc::no_unique_address )
#define MCLO_DETAIL_NO_UNIQUE_ADDRESS [[msvc::no_unique_address]]
#else
#define MCLO_DETAIL_NO_UNIQUE_ADDRESS [[no_unique_address]]
#endif
#elif defined( MCLO_COMPILER_MSVC )
#define MCLO_DETAIL_NO_UNIQUE_ADDRESS [[msvc::no_unique_address]]
#else
#define MCLO_DETAIL_NO_UNIQUE_ADDRESS [[no_unique_address]]
#endif

#ifdef MCLO_COMPILER_MSVC
#define MCLO_DETAIL_RESTRICT __restrict
#define MCLO_DETAIL_FORCE_INLINE __forceinline
#define MCLO_DETAIL_TARGET_FEATURE( FEATURE )
#else
#define MCLO_DETAIL_RESTRICT __restrict__
#ifdef MCLO_COMPILER_GCC_COMPATIBLE
#define MCLO_DETAIL_FORCE_INLINE [[gnu::always_inline]] inline
#define MCLO_DETAIL_TARGET_FEATURE( FEATURE ) [[gnu::target( FEATURE )]]
#else
#define MCLO_DETAIL_FORCE_INLINE inline
#define MCLO_DETAIL_TARGET_FEATURE( FEATURE )
#endif
#endif

/// @brief Applies empty base optimization to a class with multiple empty bases (MSVC ABI @c __declspec(empty_bases)).
#define MCLO_EMPTY_BASES MCLO_DETAIL_EMPTY_BASES

/// @brief Marks a pointer as not aliasing any other pointer in scope, enabling further optimization.
#define MCLO_RESTRICT MCLO_DETAIL_RESTRICT

/// @brief Allows an empty member to occupy no space, even when it would normally require a unique address.
#define MCLO_NO_UNIQUE_ADDRESS MCLO_DETAIL_NO_UNIQUE_ADDRESS

/// @brief Suppresses generation of a vtable for a class, for abstract interfaces never instantiated directly.
#define MCLO_NO_VTABLE MCLO_DETAIL_NO_VTABLE

/// @brief Strongly requests that a function be inlined regardless of the compiler's heuristics.
#define MCLO_FORCE_INLINE MCLO_DETAIL_FORCE_INLINE

/// @brief Enables a CPU target feature (such as @c "bmi2") for a single function on GCC-compatible compilers.
/// @param FEATURE String literal naming the target feature.
#define MCLO_TARGET_FEATURE( FEATURE ) MCLO_DETAIL_TARGET_FEATURE( FEATURE )
