#pragma once

// Detects the target CPU architecture and bit width from the predefined macros supplied by the compiler and defines
// one family macro (MCLO_ARCH_X86, MCLO_ARCH_ARM, MCLO_ARCH_POWERPC, or MCLO_ARCH_RISCV) alongside one width macro
// (MCLO_ARCH_64BIT or MCLO_ARCH_32BIT). If the architecture cannot be determined a hard compile error is raised so
// unsupported targets fail loudly rather than silently misbehaving.

// clang-format off
#if defined( _M_IX86 ) || defined( _M_X64 ) || defined( __i386__ ) || defined( __x86_64__ )
/// @brief Defined when compiling for a 32 or 64 bit x86 architecture.
#define MCLO_ARCH_X86
#if defined( _M_X64 ) || defined( __x86_64__ )
/// @brief Defined when compiling for a 64-bit architecture.
#define MCLO_ARCH_64BIT
#else
/// @brief Defined when compiling for a 32-bit architecture.
#define MCLO_ARCH_32BIT
#endif
#elif defined( __arm__ ) || defined( __aarch64__ ) || defined( _M_ARM ) || defined( _M_ARM64 ) || defined( _M_ARM64EC )
/// @brief Defined when compiling for a 32 or 64 bit ARM architecture.
#define MCLO_ARCH_ARM
#if defined( __aarch64__ ) || defined( _M_ARM64 ) || defined( _M_ARM64EC )
/// @brief Defined when compiling for a 64-bit architecture.
#define MCLO_ARCH_64BIT
#else
/// @brief Defined when compiling for a 32-bit architecture.
#define MCLO_ARCH_32BIT
#endif
#elif defined( __powerpc__ ) || defined( __ppc__ ) || defined( __PPC__ )
/// @brief Defined when compiling for a PowerPC architecture.
#define MCLO_ARCH_POWERPC
#if defined( __powerpc64__ ) || defined( __ppc64__ ) || defined( __PPC64__ )
/// @brief Defined when compiling for a 64-bit architecture.
#define MCLO_ARCH_64BIT
#else
/// @brief Defined when compiling for a 32-bit architecture.
#define MCLO_ARCH_32BIT
#endif
#elif defined( __riscv )
/// @brief Defined when compiling for a RISC-V architecture.
#define MCLO_ARCH_RISCV
#if defined( __riscv_xlen ) && ( __riscv_xlen == 64 )
/// @brief Defined when compiling for a 64-bit architecture.
#define MCLO_ARCH_64BIT
#else
/// @brief Defined when compiling for a 32-bit architecture.
#define MCLO_ARCH_32BIT
#endif
#else
#error Unable to detect architecture
#endif
// clang-format on
