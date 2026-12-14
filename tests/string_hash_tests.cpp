#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include "consteval_check.hpp"
#include "mclo/meta/type_aliases.hpp"
#include "mclo/string/hash.hpp"
#include "mclo/string/string_buffer.hpp"

#include <string>
#include <string_view>

namespace
{
	template <typename T>
	concept can_hash_ignore_case = requires( const T& s ) { mclo::string_hash_ignore_case( s ); };

	static_assert( can_hash_ignore_case<std::string_view> );
	static_assert( can_hash_ignore_case<const char*> );
	static_assert( !can_hash_ignore_case<std::wstring_view> );
	static_assert( !can_hash_ignore_case<std::u16string_view> );
}

TEMPLATE_LIST_TEST_CASE(
	"strings differing in case, string_hash, produce distinct hashes", "[string][hash]", mclo::meta::char_types
)
{
	CONSTEVAL_CHECK(
		mclo::string_hash( mclo::transcode_ascii_literal<TestType>( "hello" ) )
		!= mclo::string_hash( mclo::transcode_ascii_literal<TestType>( "Hello" ) )
	);
}

TEST_CASE( "hashed string literal, operator_hs, matches string_hash", "[string][hash]" )
{
	using namespace mclo::hashed_string_literals;

	CONSTEVAL_CHECK( mclo::string_hash( "hello" ) == "hello"_hs );
	CONSTEVAL_CHECK( mclo::string_hash( "hello" ) != "Hello"_hs );
}

TEST_CASE( "equivalent string representations, string_hash, produce identical hash", "[string][hash]" )
{
	using namespace std::literals;

	const std::size_t literal_hash = mclo::string_hash( "hello" );
	const char* ptr = "hello";

	CHECK( literal_hash == mclo::string_hash( ptr ) );
	CHECK( literal_hash == mclo::string_hash( "hello"sv ) );
	CHECK( literal_hash == mclo::string_hash( "hello"s ) );
	CHECK( literal_hash == mclo::string_hash_t{}( "hello"sv ) );
}

TEST_CASE( "strings differing only in ASCII case, string_hash_ignore_case, produce identical hash", "[string][hash]" )
{
	CONSTEVAL_CHECK( mclo::string_hash_ignore_case( "hello" ) == mclo::string_hash_ignore_case( "Hello" ) );
	CONSTEVAL_CHECK( mclo::string_hash_ignore_case_t{}( "HELLO" ) == mclo::string_hash_ignore_case_t{}( "hello" ) );
}
