# CMakeList.txt : Top-level CMake project file, do global configuration
# and include sub-projects here.
#
cmake_minimum_required( VERSION 3.28 )

option(BUILD_BENCHMARKS "Build benchmarks" OFF)
option(ENABLE_ASAN "Enable AddressSanitizer" OFF)

# When building this repo standalone on Windows with ASan enabled, build vcpkg test/benchmark dependencies with
# _ANNOTATE_STL so Microsoft STL container annotations match ASan-instrumented targets across both MSVC and Clang.
if ( CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR AND CMAKE_HOST_WIN32 AND ENABLE_ASAN AND NOT DEFINED VCPKG_TARGET_TRIPLET )
	set( VCPKG_TARGET_TRIPLET "x64-windows-asan" CACHE STRING "vcpkg target triplet" )
	list( APPEND VCPKG_OVERLAY_TRIPLETS "${CMAKE_CURRENT_SOURCE_DIR}/cmake/triplets" )
endif()

project(
	"mclo"
	VERSION 0.1.0
	DESCRIPTION "C++ Utility Library"
	LANGUAGES CXX
)

set( CMAKE_COMPILE_WARNING_AS_ERROR ON )
if ( CMAKE_CXX_COMPILER_ID STREQUAL "MSVC" OR CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC" )
	if ( ENABLE_ASAN )
		set( CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug,RelWithDebInfo>:ProgramDatabase>" )
	else()
		set( CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<IF:$<AND:$<C_COMPILER_ID:MSVC>,$<CXX_COMPILER_ID:MSVC>>,$<$<CONFIG:Debug,RelWithDebInfo>:EditAndContinue>,$<$<CONFIG:Debug,RelWithDebInfo>:ProgramDatabase>>" )
	endif()
endif()

# Internal compile options shared across all targets (not exported to consumers)
add_library( mclo_compile_options INTERFACE )
if ( CMAKE_CXX_COMPILER_ID STREQUAL "MSVC" )
	target_compile_options( mclo_compile_options INTERFACE
		/W4
		/Zc:__cplusplus
		/Zc:enumTypes
		/Zc:inline
		/Zc:preprocessor
		/Zc:templateScope
		/Zc:throwingNew
		/wd5030
		/w44062
	)
	target_compile_definitions( mclo_compile_options INTERFACE _CRT_SECURE_NO_WARNINGS )
	if ( ENABLE_ASAN )
		string( REGEX REPLACE "/RTC[a-zA-Z0-9]*" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}" )
		target_compile_options( mclo_compile_options INTERFACE /fsanitize=address /wd4702 )
		target_link_options( mclo_compile_options INTERFACE /INCREMENTAL:NO )
	endif()
elseif( CMAKE_CXX_COMPILER_ID STREQUAL "GNU" )
	target_compile_options( mclo_compile_options INTERFACE -Wall -Wextra -Wno-attributes )
	if ( ENABLE_ASAN )
		target_compile_options( mclo_compile_options INTERFACE -fsanitize=address -fno-omit-frame-pointer )
		target_link_options( mclo_compile_options INTERFACE -fsanitize=address )
	endif()
elseif( CMAKE_CXX_COMPILER_ID MATCHES "Clang" )
	if ( CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC" )
		target_compile_options( mclo_compile_options INTERFACE /W4 /wd5030 /w44062 -Wno-unknown-attributes )
		if ( ENABLE_ASAN )
			string( REGEX REPLACE "/RTC[a-zA-Z0-9]*" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}" )
			target_compile_options( mclo_compile_options INTERFACE /fsanitize=address )
			target_link_options( mclo_compile_options INTERFACE /INCREMENTAL:NO )
		endif()
	else()
		target_compile_options( mclo_compile_options INTERFACE -Wall -Wextra -Wno-unknown-attributes )
		if ( ENABLE_ASAN )
			target_compile_options( mclo_compile_options INTERFACE -fsanitize=address -fno-omit-frame-pointer )
			target_link_options( mclo_compile_options INTERFACE -fsanitize=address )
		endif()
	endif()
	if ( WIN32 )
		target_compile_definitions( mclo_compile_options INTERFACE _CRT_SECURE_NO_WARNINGS )
	endif()
endif()

# Include sub-projects.
add_subdirectory("source")

if(BUILD_BENCHMARKS)
	add_subdirectory("benchmarks")
endif()

include(CTest)
if(BUILD_TESTING)
	add_subdirectory("tests")
endif()
