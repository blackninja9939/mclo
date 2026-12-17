#include "consteval_check.hpp"

#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include "mclo/enum/enum_bi_map.hpp"
#include "mclo/meta/type_list.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace
{
	enum class test_enum : std::uint8_t
	{
		first,
		second,
		third,
		fourth,
		enum_size,
	};

	using enum_bi_maps = mclo::meta::type_list<
		mclo::enum_bi_map_linear<test_enum, int>,
		mclo::enum_bi_map_binary<test_enum, int>,
		mclo::enum_bi_map<test_enum, int>>;

	enum class large_enum : std::uint8_t
	{
		enum_size = 20,
	};

	struct comparison_result
	{
		bool m_equal;

		constexpr operator bool() const noexcept
		{
			return m_equal;
		}

		bool operator!() const
		{
			throw 1;
		}
	};

	struct proxy_value
	{
		int m_value;

		constexpr comparison_result operator==( const proxy_value& other ) const noexcept
		{
			return { m_value == other.m_value };
		}

		constexpr bool operator!=( const proxy_value& other ) const noexcept
		{
			return m_value != other.m_value;
		}
	};

	using immutable_map = mclo::enum_bi_map<test_enum, std::string>;
	static_assert( std::is_copy_constructible_v<immutable_map> && std::is_move_constructible_v<immutable_map> );
	static_assert( !std::is_copy_assignable_v<immutable_map> && !std::is_move_assignable_v<immutable_map> );

#ifndef NDEBUG
	template <typename Map>
	concept accepts_duplicate_values = requires {
		typename std::integral_constant<
			int,
			Map{
				{ test_enum::first, 1 },
				{ test_enum::second, 2 },
				{ test_enum::third, 3 },
				{ test_enum::fourth, 1 },
			}
				.lookup_from_enum( test_enum::first )>;
	};

	static_assert( !accepts_duplicate_values<mclo::enum_bi_map_linear<test_enum, int>> );
	static_assert( !accepts_duplicate_values<mclo::enum_bi_map_binary<test_enum, int>> );
#endif
}

TEST_CASE( "BiMap" )
{
	std::array<std::pair<test_enum, std::string_view>, 4> arr{ {
		{ test_enum::first, "first" },
		{ test_enum::second, "second" },
		{ test_enum::third, "third" },
		{ test_enum::fourth, "fourth" },
	} };
	mclo::enum_bi_map<test_enum, std::string_view> map( arr );

	const auto result = map.lookup_from_data( "second" );
	REQUIRE( result );
	CHECK( *result == test_enum::second );
}

TEMPLATE_LIST_TEST_CASE(
	"enum_bi_map with unsorted values, looking up keys, returns only exact matches", "[enum_bi_map]", enum_bi_maps
)
{
	static constexpr std::array<std::pair<test_enum, int>, 4> data{ {
		{ test_enum::third, 30 },
		{ test_enum::first, 10 },
		{ test_enum::fourth, 40 },
		{ test_enum::second, 20 },
	} };
	static constexpr TestType map( data );

	CONSTEVAL_CHECK( map.lookup_from_data( 10 ) == test_enum::first );
	CONSTEVAL_CHECK( map.lookup_from_data( 20 ) == test_enum::second );
	CONSTEVAL_CHECK( map.lookup_from_data( 30 ) == test_enum::third );
	CONSTEVAL_CHECK( map.lookup_from_data( 40 ) == test_enum::fourth );
	CONSTEVAL_CHECK_FALSE( map.lookup_from_data( 9 ).has_value() );
	CONSTEVAL_CHECK_FALSE( map.lookup_from_data( 11 ).has_value() );
	CONSTEVAL_CHECK_FALSE( map.lookup_from_data( 29 ).has_value() );
	CONSTEVAL_CHECK_FALSE( map.lookup_from_data( 39 ).has_value() );
	CONSTEVAL_CHECK_FALSE( map.lookup_from_data( 41 ).has_value() );

	CONSTEVAL_CHECK( map.lookup_from_enum( test_enum::first ) == 10 );
	CONSTEVAL_CHECK( map.lookup_from_enum( test_enum::second ) == 20 );
	CONSTEVAL_CHECK( map.lookup_from_enum( test_enum::third ) == 30 );
	CONSTEVAL_CHECK( map.lookup_from_enum( test_enum::fourth ) == 40 );
}

TEST_CASE( "enum_bi_map with twenty entries, looking up absent keys, returns no enumerator", "[enum_bi_map]" )
{
	static constexpr auto data = [] {
		std::array<std::pair<large_enum, int>, 20> entries{};
		for ( std::size_t index = 0; index < entries.size(); ++index )
		{
			entries[ index ] = { static_cast<large_enum>( index ), 10 + static_cast<int>( index ) * 2 };
		}
		return entries;
	}();
	static constexpr mclo::enum_bi_map<large_enum, int> map( data );

	CONSTEVAL_CHECK_FALSE( map.lookup_from_data( 9 ).has_value() );
	CONSTEVAL_CHECK_FALSE( map.lookup_from_data( 11 ).has_value() );
	CONSTEVAL_CHECK_FALSE( map.lookup_from_data( 47 ).has_value() );
	CONSTEVAL_CHECK_FALSE( map.lookup_from_data( 49 ).has_value() );

	for ( const auto& [ key, value ] : data )
	{
		CHECK( map.lookup_from_data( value ) == key );
		CHECK( map.lookup_from_enum( key ) == value );
	}
}

TEST_CASE( "lvalue range of string pairs, construct enum_bi_map, preserves caller strings", "[enum_bi_map]" )
{
	std::array<std::pair<test_enum, std::string>, 4> source{ {
		{ test_enum::first, "alpha" },
		{ test_enum::second, "beta" },
		{ test_enum::third, "gamma" },
		{ test_enum::fourth, "delta" },
	} };

	const mclo::enum_bi_map<test_enum, std::string> map( source );
	const mclo::enum_bi_map<test_enum, std::string> from_span( std::span{ source } );

	CHECK( source[ 0 ].second == "alpha" );
	CHECK( source[ 3 ].second == "delta" );
	CHECK( from_span == map );
	CHECK( map.lookup_from_enum( test_enum::second ) == "beta" );
	CHECK( map.lookup_from_data( "gamma" ) == test_enum::third );
}

TEST_CASE( "rvalue array of move-only pairs, construct enum_bi_map, transfers ownership", "[enum_bi_map]" )
{
	using map_type = mclo::enum_bi_map<test_enum, std::unique_ptr<int>, test_enum::third>;
	static_assert( !std::is_constructible_v<map_type, map_type::storage_type&> );
	static_assert( !std::is_constructible_v<map_type, std::span<map_type::data_pair>> );
	map_type::storage_type source{ {
		{ test_enum::second, std::make_unique<int>( 2 ) },
		{ test_enum::first, std::make_unique<int>( 1 ) },
	} };
	const auto* first = source[ 1 ].second.get();

	const map_type map( std::move( source ) );

	CHECK( map.lookup_from_enum( test_enum::first ).get() == first );
	CHECK( map.lookup_from_data( map.lookup_from_enum( test_enum::second ) ) == test_enum::second );
}

TEST_CASE( "enum_bi_map with proxy equality, lookup and comparison, avoid throwing negation", "[enum_bi_map]" )
{
	using map_type = mclo::enum_bi_map_linear<test_enum, proxy_value, test_enum::third>;
	constexpr map_type map{ { test_enum::first, proxy_value{ 1 } }, { test_enum::second, proxy_value{ 2 } } };
	constexpr map_type other{ { test_enum::first, proxy_value{ 1 } }, { test_enum::second, proxy_value{ 3 } } };

	STATIC_CHECK( map.lookup_from_data( proxy_value{ 2 } ) == test_enum::second );
	STATIC_CHECK_FALSE( map == other );
}

TEST_CASE(
	"enum_bi_map from initializer_list, size iteration and equality, match range-constructed map", "[enum_bi_map]"
)
{
	const std::array<std::pair<test_enum, std::string>, 4> source{ {
		{ test_enum::first, "alpha" },
		{ test_enum::second, "beta" },
		{ test_enum::third, "gamma" },
		{ test_enum::fourth, "delta" },
	} };
	const mclo::enum_bi_map<test_enum, std::string> from_range( source );

	const mclo::enum_bi_map<test_enum, std::string> from_init{
		{ test_enum::first, "alpha" },
		{ test_enum::second, "beta" },
		{ test_enum::third, "gamma" },
		{ test_enum::fourth, "delta" },
	};

	CHECK( from_range == from_init );
	CHECK( from_init.size() == 4 );
	CHECK( std::distance( from_init.begin(), from_init.end() ) == 4 );
}

TEST_CASE( "enum_bi_map_linear with reordered input pairs, operator==, compares logically equal", "[enum_bi_map]" )
{
	static constexpr mclo::enum_bi_map_linear<test_enum, int> first{
		{ test_enum::first, 1 },
		{ test_enum::second, 2 },
		{ test_enum::third, 3 },
		{ test_enum::fourth, 4 },
	};
	static constexpr mclo::enum_bi_map_linear<test_enum, int> reordered{
		{ test_enum::fourth, 4 },
		{ test_enum::second, 2 },
		{ test_enum::first, 1 },
		{ test_enum::third, 3 },
	};

	STATIC_CHECK( first == reordered );
	static_assert( noexcept( first.lookup_from_data( 2 ) ) );
}
