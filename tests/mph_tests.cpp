#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include "test_types.hpp"

#include "mclo/container/mph_map.hpp"
#include "mclo/container/mph_set.hpp"
#include "mclo/meta/type_aliases.hpp"

namespace
{
	template <typename T>
	constexpr T make( const std::string_view value ) = delete;

	template <>
	constexpr std::string_view make( const std::string_view value )
	{
		return value;
	}

	template <>
	constexpr int make( const std::string_view value )
	{
		int result = 0;
		for ( const char c : value )
		{
			result *= 10;
			result += c - '0';
		}
		return result;
	}

	template <>
	constexpr std::optional<int> make( const std::string_view value )
	{
		return make<int>( value );
	}

	using test_types = mclo::meta::type_list<int, std::optional<int>, std::string_view>;
}

TEMPLATE_LIST_TEST_CASE( "mph_map::find", "[mph]", test_types )
{
	static constexpr auto mk = &make<TestType>;
	static constexpr mclo::mph_map<TestType, char, 3> map{
		{ { { mk( "42" ), 'h' }, { mk( "109" ), 'g' }, { mk( "-32" ), 'j' } } }
	};
	static constexpr auto it = map.find( mk( "42" ) );
	STATIC_REQUIRE( it != map.end() );
	STATIC_CHECK( it->first == mk( "42" ) );
	STATIC_CHECK( it->second == 'h' );
}

TEMPLATE_LIST_TEST_CASE( "mph_map::contains", "[mph]", test_types )
{
	static constexpr auto mk = &make<TestType>;
	static constexpr mclo::mph_map<TestType, char, 3> map{
		{ { { mk( "42" ), 'h' }, { mk( "109" ), 'g' }, { mk( "-32" ), 'j' } } }
	};
	STATIC_CHECK( map.contains( mk( "109" ) ) );
}

TEMPLATE_LIST_TEST_CASE( "mph_set::find", "[mph]", test_types )
{
	static constexpr auto mk = &make<TestType>;
	static constexpr mclo::mph_set<TestType, 3> set{ { { mk( "42" ), mk( "109" ), mk( "-32" ) } } };
	static constexpr auto it = set.find( mk( "42" ) );
	STATIC_REQUIRE( it != set.end() );
	STATIC_CHECK( *it == mk( "42" ) );
}

TEMPLATE_LIST_TEST_CASE( "mph_set::contains", "[mph]", test_types )
{
	static constexpr auto mk = &make<TestType>;
	static constexpr mclo::mph_set<TestType, 3> set{ { { mk( "42" ), mk( "109" ), mk( "-32" ) } } };
	STATIC_CHECK( set.contains( mk( "109" ) ) );
}

auto foo()
{
	static constexpr mclo::mph_hash<std::optional<int>> hash;
	static constexpr std::optional<int> i;
	static constexpr std::size_t ret = hash( i, 4 );
	return ret;
}

TEST_CASE( "mph_hash for std::optional, nullopt with different salts, produces distinct hashes", "[mph]" )
{
	STATIC_CHECK(
		mclo::mph_hash<std::optional<int>>{}( std::nullopt, 1 )
		!= mclo::mph_hash<std::optional<int>>{}( std::nullopt, 2 )
	);
}

TEST_CASE(
	"mph_map with non-default-constructible values and nullopt key, lookup via at and operator[], succeeds", "[mph]"
)
{
	static constexpr mclo::mph_map<std::optional<int>, test::non_default_constructible, 4> map{ { {
		{ std::nullopt, test::non_default_constructible{ 0 } },
		{ 1, test::non_default_constructible{ 10 } },
		{ 2, test::non_default_constructible{ 20 } },
		{ 3, test::non_default_constructible{ 30 } },
	} } };

	STATIC_CHECK_FALSE( map.empty() );
	STATIC_CHECK( map.contains( std::nullopt ) );
	STATIC_CHECK( map[ std::nullopt ].m_value == 0 );
	STATIC_CHECK( map.at( 2 ).m_value == 20 );
	CHECK_THROWS_AS( ( void )map.at( 99 ), std::out_of_range );
}

static_assert( std::same_as<mclo::mph_set<int, 3>::iterator, mclo::mph_set<int, 3>::const_iterator> );
static_assert( std::is_trivially_copy_constructible_v<mclo::mph_map<int, int, 4>> );
static_assert( std::is_trivially_copy_constructible_v<mclo::mph_set<int, 4>> );

TEST_CASE( "mph_set of std::optional<int> containing both nullopt and zero, builds and finds both", "[mph]" )
{
	static constexpr mclo::mph_set<std::optional<int>, 3> set{ { { std::nullopt, 0, 42 } } };

	STATIC_CHECK( set.contains( std::nullopt ) );
	STATIC_CHECK( set.contains( 0 ) );
	STATIC_CHECK( set.contains( 42 ) );
	STATIC_CHECK_FALSE( set.contains( 1 ) );
}

TEST_CASE( "mph_map with move-only values, move construct from array, stores and looks up values", "[mph]" )
{
	std::array<std::pair<const int, std::unique_ptr<int>>, 2> entries{
		std::pair<const int, std::unique_ptr<int>>{ 1, std::make_unique<int>( 100 ) },
		std::pair<const int, std::unique_ptr<int>>{ 2, std::make_unique<int>( 200 ) },
	};

	mclo::mph_map<int, std::unique_ptr<int>, 2> map( std::move( entries ) );

	REQUIRE( map[ 1 ] != nullptr );
	REQUIRE( map[ 2 ] != nullptr );
	CHECK( *map[ 1 ] == 100 );
	CHECK( *map[ 2 ] == 200 );
}

TEST_CASE(
	"mph_map with throwing copy constructor, copy throws mid-array, destroys already-constructed slots", "[mph]"
)
{
	int live = 0;
	int copies_left = 2;

	struct throwing_val
	{
		int* live_count;
		int* remaining;

		throwing_val( int& l, int& r ) noexcept
			: live_count( &l )
			, remaining( &r )
		{
			++( *live_count );
		}
		throwing_val( const throwing_val& other )
			: live_count( other.live_count )
			, remaining( other.remaining )
		{
			if ( *remaining == 0 )
			{
				throw std::runtime_error( "copy failed" );
			}
			--( *remaining );
			++( *live_count );
		}
		throwing_val( throwing_val&& other ) noexcept
			: live_count( other.live_count )
			, remaining( other.remaining )
		{
			++( *live_count );
		}
		~throwing_val()
		{
			--( *live_count );
		}
	};

	{
		std::array<std::pair<const int, throwing_val>, 4> entries{
			std::pair<const int, throwing_val>{ 1, throwing_val{ live, copies_left } },
			std::pair<const int, throwing_val>{ 2, throwing_val{ live, copies_left } },
			std::pair<const int, throwing_val>{ 3, throwing_val{ live, copies_left } },
			std::pair<const int, throwing_val>{ 4, throwing_val{ live, copies_left } },
		};
		const mclo::mph_map<int, throwing_val, 4> map( std::move( entries ) );

		CHECK_THROWS_AS( ( mclo::mph_map<int, throwing_val, 4>( map ) ), std::runtime_error );
	}
	CHECK( live == 0 );
}
