#include "mclo/debug/assert.hpp"
#include "mclo/platform/warnings.hpp"

#include <catch2/catch_test_macros.hpp>

namespace
{
	struct throwing_string
	{
		operator std::string_view() const
		{
			throw 1;
		}

		friend void make_assert_arg( const throwing_string& ) = delete;
	};

	struct condition
	{
		constexpr explicit operator bool() const noexcept
		{
			return true;
		}

		bool operator!() const = delete;
	};
}

TEST_CASE( "character array diagnostic, pack argument, preserves the full array extent", "[assert]" )
{
	static constexpr char buffer[] = { 'a', 'b' };

	STATIC_CHECK( mclo::detail::assert_arg( buffer ).string_value == "ab" );
	STATIC_CHECK( mclo::detail::assert_arg( "ab\0cd" ).string_value == std::string_view( "ab\0cd", 6 ) );
	STATIC_CHECK( mclo::detail::assert_arg( std::string_view( "ab\0cd", 5 ) ).string_value.size() == 5 );
}

TEST_CASE( "character pointer diagnostic, pack argument, distinguishes null pointers from strings", "[assert]" )
{
	constexpr const char* text = "hello";
	constexpr const char* null = nullptr;

	STATIC_CHECK( mclo::detail::assert_arg( text ).string_value == "hello" );
	STATIC_CHECK( mclo::detail::assert_arg( null ).type == mclo::detail::assert_arg::kind::pointer );
	STATIC_CHECK( mclo::detail::assert_arg( null ).pointer_value == nullptr );

	char* volatile mutable_pointer = nullptr;
	CHECK( mclo::detail::assert_arg( mutable_pointer ).type == mclo::detail::assert_arg::kind::pointer );
}

TEST_CASE( "potentially throwing diagnostic, pack argument, skips the conversion", "[assert]" )
{
	STATIC_CHECK( mclo::detail::assert_arg( throwing_string{} ).type == mclo::detail::assert_arg::kind::unknown );
	MCLO_ASSERT( true, "unused", throwing_string{} );
}

TEST_CASE( "explicit boolean condition with deleted negation, check assertions, uses boolean conversion", "[assert]" )
{
	const condition value;

	MCLO_ASSERT( value );
	MCLO_DEBUG_ASSERT( value );
	MCLO_DISABLE_WARNINGS( MCLO_WARNING_IGNORED_ASSUME )
	MCLO_ASSUME( value );
	MCLO_RESTORE_WARNINGS
	SUCCEED();
}
