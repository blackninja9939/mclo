#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include "test_types.hpp"

#include "mclo/container/mph_map.hpp"
#include "mclo/container/mph_set.hpp"
#include "mclo/meta/type_aliases.hpp"

#include <string>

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

	struct forwarding_hash
	{
		std::size_t seed = 0;

		forwarding_hash() = default;

		template <typename T>
		explicit forwarding_hash( T&& ) noexcept
			: seed( 1 )
		{
		}

		std::size_t operator()( const int key, const std::size_t salt ) const noexcept
		{
			return static_cast<std::size_t>( key ) + seed + salt;
		}
	};

	struct throwing_hash
	{
		throwing_hash() = default;
		throwing_hash( const throwing_hash& )
		{
			throw std::runtime_error( "copy" );
		}
		throwing_hash( throwing_hash&& )
		{
			throw std::runtime_error( "move" );
		}

		std::size_t operator()( const int key, const std::size_t salt ) const noexcept
		{
			return mclo::mph_hash<int>{}( key, salt );
		}
	};

	struct rvalue_view
	{
		operator std::string_view() && noexcept;
	};

	template <typename T>
	concept mph_hashable = requires( const T& value ) { mclo::mph_hash<T>{}( value, 0 ); };

	static_assert( !mph_hashable<rvalue_view> );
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

TEST_CASE( "power-of-two mph_set with colliding string suffix bits, lookup, finds every key", "[mph]" )
{
	static constexpr mclo::mph_set<std::string_view, 4> set{ { { "a", "e", "i", "m" } } };

	STATIC_CHECK( set.contains( "a" ) );
	STATIC_CHECK( set.contains( "e" ) );
	STATIC_CHECK( set.contains( "i" ) );
	STATIC_CHECK( set.contains( "m" ) );
	STATIC_CHECK_FALSE( set.contains( "q" ) );
}

TEST_CASE( "mph_set of 64-bit keys with identical low halves, lookup, distinguishes the upper bits", "[mph]" )
{
	static constexpr std::uint64_t low = 7;
	static constexpr std::uint64_t high = ( std::uint64_t{ 1 } << 32 ) | low;
	static constexpr mclo::mph_set<std::uint64_t, 2> set{ std::array{ low, high } };

	STATIC_CHECK( set.contains( low ) );
	STATIC_CHECK( set.contains( high ) );
	STATIC_CHECK_FALSE( set.contains( high + ( std::uint64_t{ 1 } << 32 ) ) );
}

TEST_CASE( "mph_hasher with adjacent string fields, lookup, preserves field boundaries", "[mph]" )
{
	using key = std::pair<std::string_view, std::string_view>;
	constexpr auto hash = []( const key& value, const std::size_t salt ) noexcept {
		mclo::mph_hasher hasher( salt );
		hasher.write( value.first );
		hasher.write( value.second );
		return hasher.finish();
	};
	static constexpr mclo::mph_set<key, 2, decltype( hash )> set{ { { { "a", "bc" }, { "ab", "c" } } } };

	STATIC_CHECK( set.contains( { "a", "bc" } ) );
	STATIC_CHECK( set.contains( { "ab", "c" } ) );
	STATIC_CHECK_FALSE( set.contains( { "abc", "" } ) );
}

TEST_CASE( "nested optional mph_set, lookup, distinguishes engagement at each level", "[mph]" )
{
	using key = std::optional<std::optional<int>>;
	static constexpr mclo::mph_set<key, 3> set{ std::array{ key{}, key{ std::in_place }, key{ std::in_place, 0 } } };

	STATIC_CHECK( set.contains( key{} ) );
	STATIC_CHECK( set.contains( key{ std::in_place } ) );
	STATIC_CHECK( set.contains( key{ std::in_place, 0 } ) );
	STATIC_CHECK_FALSE( set.contains( key{ std::in_place, 1 } ) );
}

TEST_CASE( "mph_map of character pointers, lookup, compares addresses without reading characters", "[mph]" )
{
	static constexpr mclo::mph_set<std::nullptr_t, 1> nulls{ std::array{ nullptr } };
	STATIC_CHECK( nulls.contains( nullptr ) );

	char a = 'x';
	char b = 'x';
	char c = 'x';
	const mclo::mph_map<const char*, int, 3> map{ { { { &a, 1 }, { &b, 2 }, { nullptr, 3 } } } };

	CHECK( map.at( &a ) == 1 );
	CHECK( map.at( &b ) == 2 );
	CHECK( map.at( nullptr ) == 3 );
	CHECK_FALSE( map.contains( &c ) );
}

TEST_CASE( "mph_set using the same final policy twice, construction, value-initializes both policies", "[mph]" )
{
	struct policy final
	{
		std::size_t seed;

		constexpr std::size_t operator()( const int key, const std::size_t salt ) const noexcept
		{
			return static_cast<std::size_t>( key ) + salt + seed;
		}
		constexpr bool operator()( const int lhs, const int rhs ) const noexcept
		{
			return seed == 0 && lhs == rhs;
		}
	};

	constexpr mclo::mph_set<int, 2, policy, policy> set{ { { 1, 2 } } };
	STATIC_CHECK( set.contains( 1 ) );
	STATIC_CHECK( set.contains( 2 ) );
}

TEST_CASE( "mph_map with forwarding hash constructor, copy and move, preserve the hash state", "[mph]" )
{
	using map = mclo::mph_map<int, std::string, 2, forwarding_hash>;
	const map original{ { { { 0, "zero" }, { 1, "one" } } } };

	map copy( original );
	CHECK( copy.at( 0 ) == "zero" );
	const map moved( std::move( copy ) );
	CHECK( moved.at( 1 ) == "one" );
}

TEST_CASE( "mph containers with throwing policies, copy and move, propagate exceptions", "[mph]" )
{
	using set = mclo::mph_set<int, 1, throwing_hash>;
	using map = mclo::mph_map<int, std::string, 1, throwing_hash>;
	set keys{ { { 1 } } };
	map values{ { { { 1, "one" } } } };

	CHECK_THROWS_AS( set( keys ), std::runtime_error );
	CHECK_THROWS_AS( set( std::move( keys ) ), std::runtime_error );
	CHECK_THROWS_AS( map( values ), std::runtime_error );
	CHECK_THROWS_AS( map( std::move( values ) ), std::runtime_error );
}

TEST_CASE( "mph_hash with throwing string conversion, direct and optional hashing, propagates exceptions", "[mph]" )
{
	struct key
	{
		operator std::string_view() const
		{
			throw std::runtime_error( "conversion" );
		}
	};

	CHECK_THROWS_AS( mclo::mph_hash<key>{}( key{}, 0 ), std::runtime_error );
	CHECK_THROWS_AS( mclo::mph_hash<std::optional<key>>{}( key{}, 0 ), std::runtime_error );
}

TEST_CASE( "mph_set with throwing lookup operations, contains, propagates exceptions", "[mph]" )
{
	struct hash
	{
		std::size_t operator()( int, std::size_t&& ) const noexcept
		{
			return 0;
		}
		std::size_t operator()( const int key, const std::size_t& ) const
		{
			if ( key == 2 )
			{
				throw std::runtime_error( "salt overload" );
			}
			return 0;
		}
	};
	struct proxy
	{
		explicit operator bool() const
		{
			throw std::runtime_error( "comparison" );
		}
	};
	constexpr auto equals = []( int, int ) noexcept { return proxy{}; };
	const mclo::mph_set<int, 1, hash, std::equal_to<>> keys{ { { 1 } } };
	const mclo::mph_set<int, 1, mclo::mph_hash<int>, decltype( equals )> other{ { { 1 } } };

	CHECK_THROWS_AS( keys.contains( 2 ), std::runtime_error );
	CHECK_THROWS_AS( other.contains( 1 ), std::runtime_error );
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
