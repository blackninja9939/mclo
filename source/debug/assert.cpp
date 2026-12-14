#include "mclo/debug/assert.hpp"

#include <algorithm>
#include <cinttypes>
#include <climits>
#include <cstdio>
#include <cstdlib>

namespace
{
	void print_assert_arg( const std::size_t index, const mclo::detail::assert_arg& arg ) noexcept
	{
		using enum mclo::detail::assert_arg::kind;

		switch ( arg.type )
		{
			case boolean:
			{
				std::fprintf( stderr, "Argument %zu: %s\n", index, arg.boolean_value ? "true" : "false" );
				break;
			}
			case character:
			{
				std::fprintf( stderr, "Argument %zu: '%c'\n", index, arg.character_value );
				break;
			}
			case signed_int:
			{
				std::fprintf( stderr, "Argument %zu: %" PRId64 "\n", index, arg.signed_value );
				break;
			}
			case unsigned_int:
			{
				std::fprintf( stderr, "Argument %zu: %" PRIu64 "\n", index, arg.unsigned_value );
				break;
			}
			case floating:
			{
				std::fprintf( stderr, "Argument %zu: %g\n", index, arg.floating_value );
				break;
			}
			case pointer:
			{
				if ( arg.pointer_value )
				{
					std::fprintf( stderr, "Argument %zu: %p\n", index, arg.pointer_value );
				}
				else
				{
					std::fprintf( stderr, "Argument %zu: nullptr\n", index );
				}
				break;
			}
			case string:
			{
				const int length = static_cast<int>(
					std::min<std::size_t>( arg.string_value.size(), static_cast<std::size_t>( INT_MAX ) )
				);
				const char* const data = arg.string_value.empty() ? "" : arg.string_value.data();
				std::fprintf( stderr, "Argument %zu: %.*s\n", index, length, data );
				break;
			}
			case unknown:
			{
				std::fprintf( stderr, "Argument %zu: <unknown>\n", index );
				break;
			}
		}
	}
}

namespace mclo::detail
{
	[[noreturn]] void assert_failed(
		const char* const expression,
		const char* const function,
		const char* const file,
		const unsigned line,
		const char* const message,
		const assert_arg* const args,
		const std::size_t arg_count
	) noexcept
	{
		std::fprintf(
			stderr,
			"Assertion failed: %s, function: %s, file: %s, line: %u\n",
			expression ? expression : "<null>",
			function ? function : "<null>",
			file ? file : "<null>",
			line
		);
		if ( message )
		{
			std::fprintf( stderr, "Message: %s\n", message );
		}
		if ( args )
		{
			for ( std::size_t index = 0; index < arg_count; ++index )
			{
				print_assert_arg( index, args[ index ] );
			}
		}

		std::fflush( stderr );
		std::abort();
	}
}
