#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include "mclo/memory/tagged_ptr.hpp"
#include "mclo/meta/type_aliases.hpp"

#include <memory>

namespace
{
	struct tester
	{
		tester() = default;
		tester( int val )
			: value( val )
		{
		}

		operator int() const noexcept
		{
			return value;
		}

		int value = 0;
	};

	using test_types = mclo::meta::type_list<std::uint8_t, int, std::size_t, tester>;

	struct move_only_tag
	{
		move_only_tag() = default;
		move_only_tag( move_only_tag&& ) = default;

		std::uint8_t value;
	};

	enum signed_tag
	{
		negative = -1,
		zero = 0
	};

	enum class flag : bool
	{
		off,
		on
	};
}

TEMPLATE_LIST_TEST_CASE( "default tagged_ptr", "[tagged_ptr]", test_types )
{
	auto owned = std::make_unique<int>( 42 );
	mclo::tagged_ptr<int, TestType> ptr;

	CHECK( ptr.tag() == 0 );
	CHECK( !ptr );
	CHECK( ptr.get() == nullptr );
	CHECK( ptr == nullptr );
	CHECK( ptr != owned.get() );
}

TEMPLATE_LIST_TEST_CASE( "tagged_ptr from ptr", "[tagged_ptr]", test_types )
{
	auto owned = std::make_unique<int>( 42 );
	mclo::tagged_ptr<int, TestType> ptr( owned.get() );

	CHECK( ptr.tag() == 0 );

	REQUIRE( ptr );
	REQUIRE( ptr.get() == owned.get() );
	REQUIRE( ptr != nullptr );
	REQUIRE( ptr == owned.get() );
	CHECK( *ptr == 42 );

	*owned = 99;
	CHECK( *ptr == 99 );

	*ptr = 16;
	CHECK( *owned == 16 );
}

TEMPLATE_LIST_TEST_CASE( "tagged_ptr from ptr and tag", "[tagged_ptr]", test_types )
{
	auto owned = std::make_unique<int>( 42 );
	mclo::tagged_ptr<int, TestType> ptr( owned.get(), 3 );

	CHECK( ptr.tag() == 3 );

	REQUIRE( ptr );
	REQUIRE( ptr.get() == owned.get() );
	REQUIRE( ptr != nullptr );
	REQUIRE( ptr == owned.get() );
	CHECK( *ptr == 42 );

	*owned = 99;
	CHECK( *ptr == 99 );
	CHECK( ptr.tag() == 3 );

	*ptr = 16;
	CHECK( *owned == 16 );
	CHECK( ptr.tag() == 3 );
}

TEMPLATE_LIST_TEST_CASE( "tagged_ptr set_tag", "[tagged_ptr]", test_types )
{
	auto owned = std::make_unique<int>( 42 );
	mclo::tagged_ptr<int, TestType> ptr( owned.get(), 3 );

	ptr.set_tag( 1 );
	CHECK( ptr.tag() == 1 );
	REQUIRE( ptr );
	REQUIRE( ptr.get() == owned.get() );
	REQUIRE( ptr != nullptr );
	REQUIRE( ptr == owned.get() );
	CHECK( *ptr == 42 );
}

TEMPLATE_LIST_TEST_CASE( "tagged_ptr clear_tag", "[tagged_ptr]", test_types )
{
	auto owned = std::make_unique<int>( 42 );
	mclo::tagged_ptr<int, TestType> ptr( owned.get(), 3 );

	ptr.clear_tag();
	CHECK( ptr.tag() == 0 );
	REQUIRE( ptr );
	REQUIRE( ptr.get() == owned.get() );
	REQUIRE( ptr != nullptr );
	REQUIRE( ptr == owned.get() );
	CHECK( *ptr == 42 );
}

TEMPLATE_LIST_TEST_CASE( "tagged_ptr set_ptr", "[tagged_ptr]", test_types )
{
	auto owned = std::make_unique<int>( 42 );
	auto other_owned = std::make_unique<int>( 6002 );
	mclo::tagged_ptr<int, TestType> ptr( owned.get(), 3 );

	ptr.set_ptr( other_owned.get() );
	CHECK( ptr.tag() == 3 );
	REQUIRE( ptr );
	REQUIRE( ptr.get() == other_owned.get() );
	REQUIRE( ptr != nullptr );
	REQUIRE( ptr == other_owned.get() );
	CHECK( *ptr == 6002 );
	CHECK( *owned == 42 );
}

TEMPLATE_LIST_TEST_CASE( "tagged_ptr clear_ptr", "[tagged_ptr]", test_types )
{
	auto owned = std::make_unique<int>( 42 );
	mclo::tagged_ptr<int, TestType> ptr( owned.get(), 3 );

	ptr.clear_ptr();
	CHECK( ptr.tag() == 3 );
	CHECK( !ptr );
	CHECK( ptr.get() == nullptr );
	CHECK( ptr == nullptr );
	CHECK( ptr != owned.get() );
}

TEMPLATE_LIST_TEST_CASE( "tagged_ptr reset", "[tagged_ptr]", test_types )
{
	auto owned = std::make_unique<int>( 42 );
	mclo::tagged_ptr<int, TestType> ptr( owned.get(), 3 );

	ptr.reset();
	CHECK( ptr.tag() == 0 );
	CHECK( !ptr );
	CHECK( ptr.get() == nullptr );
	CHECK( ptr == nullptr );
	CHECK( ptr != owned.get() );
}

TEMPLATE_LIST_TEST_CASE( "tagged_ptr reset ptr", "[tagged_ptr]", test_types )
{
	auto owned = std::make_unique<int>( 42 );
	auto other_owned = std::make_unique<int>( 6002 );
	mclo::tagged_ptr<int, TestType> ptr( owned.get(), 3 );

	ptr.reset( other_owned.get() );
	CHECK( ptr.tag() == 0 );
	REQUIRE( ptr );
	REQUIRE( ptr.get() == other_owned.get() );
	REQUIRE( ptr != nullptr );
	REQUIRE( ptr == other_owned.get() );
	CHECK( *ptr == 6002 );
	CHECK( *owned == 42 );
}

TEMPLATE_LIST_TEST_CASE( "tagged_ptr reset ptr and value", "[tagged_ptr]", test_types )
{
	auto owned = std::make_unique<int>( 42 );
	auto other_owned = std::make_unique<int>( 6002 );
	mclo::tagged_ptr<int, TestType> ptr( owned.get(), 3 );

	ptr.reset( other_owned.get(), 1 );
	CHECK( ptr.tag() == 1 );
	REQUIRE( ptr );
	REQUIRE( ptr.get() == other_owned.get() );
	REQUIRE( ptr != nullptr );
	REQUIRE( ptr == other_owned.get() );
	CHECK( *ptr == 6002 );
	CHECK( *owned == 42 );
}

TEMPLATE_LIST_TEST_CASE( "tagged_ptr from ptr and tag larger type", "[tagged_ptr]", test_types )
{
	auto owned = std::make_unique<int>( 42 );
	mclo::tagged_ptr ptr( owned.get(), TestType( 16 ) );

	CHECK( ptr.tag() == 16 );
}

TEST_CASE( "tagged_ptr with move-only tag, construct and update, does not copy the tag", "[tagged_ptr]" )
{
	int value = 42;
	move_only_tag tag{};
	tag.value = 1;

	mclo::tagged_ptr ptr( &value, tag );
	CHECK( ptr.tag().value == 1 );

	tag.value = 2;
	CHECK( ptr.can_store_tag( tag ) );
	ptr.set_tag( tag );
	CHECK( ptr.tag().value == 2 );
	ptr.reset( nullptr, tag );
	CHECK_FALSE( ptr );
	CHECK( ptr.tag().value == 2 );
}

TEMPLATE_LIST_TEST_CASE( "tagged_ptr comparisons", "[tagged_ptr]", test_types )
{
	auto owned = std::make_unique<int>( 42 );
	mclo::tagged_ptr<int, TestType> ptr;

	CHECK( ptr == nullptr );
	CHECK( nullptr == ptr );
	CHECK( ptr == ptr );
	CHECK_FALSE( ptr != nullptr );
	CHECK_FALSE( nullptr != ptr );
	CHECK_FALSE( ptr != ptr );
}

TEMPLATE_LIST_TEST_CASE( "tagged_ptr swap", "[tagged_ptr]", test_types )
{
	auto owned1 = std::make_unique<int>( 42 );
	mclo::tagged_ptr<int, TestType> ptr1( owned1.get(), 3 );
	auto owned2 = std::make_unique<int>( -300 );
	mclo::tagged_ptr<int, TestType> ptr2( owned2.get(), 1 );

	swap( ptr1, ptr2 );

	CHECK( ptr1 == owned2.get() );
	CHECK( ptr2 == owned1.get() );
	CHECK( ptr1.tag() == 1 );
	CHECK( ptr2.tag() == 3 );
}

TEST_CASE( "tagged_ptr with signed negative int8_t tag, pack and unpack, preserves pointer and tag", "[tagged_ptr]" )
{
	auto owned = std::make_unique<int>( 77 );
	const std::int8_t negative_tag = -1;

	const mclo::tagged_ptr<int, std::int8_t> ptr( owned.get(), negative_tag );

	REQUIRE( ptr );
	CHECK( ptr.get() == owned.get() );
	CHECK( *ptr == 77 );
	CHECK( ptr.tag() == negative_tag );
}

TEST_CASE( "tagged_ptr with custom alignment, std::hash, hashes packed representation", "[tagged_ptr]" )
{
	alignas( 64 ) int value = 12;
	const mclo::tagged_ptr<int, std::uint8_t, 64> ptr1( &value, 1 );
	const mclo::tagged_ptr<int, std::uint8_t, 64> ptr2( &value, 2 );

	const std::hash<mclo::tagged_ptr<int, std::uint8_t, 64>> hasher;

	CHECK( hasher( ptr1 ) != hasher( ptr2 ) );
}

TEST_CASE( "tagged_ptr with non-fixed enum, store negative enumerator, preserves signed value", "[tagged_ptr]" )
{
	mclo::tagged_ptr<int, signed_tag, 65536> ptr;

	ptr.set_tag( negative );

	CHECK( ptr.tag() == negative );
}

TEMPLATE_TEST_CASE( "tagged_ptr with boolean tag, store true, preserves value", "[tagged_ptr]", const bool, flag )
{
	int value = 42;
	const auto tag = static_cast<TestType>( true );

	const mclo::tagged_ptr<int, TestType> ptr( &value, tag );

	CHECK( ptr.get() == &value );
	CHECK( ptr.tag() == tag );
}

TEST_CASE( "tagged_ptr with 3-byte struct tag, pack and unpack, preserves pointer and bytes", "[tagged_ptr]" )
{
	struct tag3
	{
		std::uint8_t a = 0;
		std::uint8_t b = 0;
		std::uint8_t c = 0;
		constexpr bool operator==( const tag3& ) const noexcept = default;
	};
	static_assert( sizeof( tag3 ) == 3 );

	alignas( 8 ) int value = 55;
	const tag3 expected{ 0xAB, 0xCD, 0x05 };
	static_assert( mclo::tagged_ptr<int, tag3, 8>::can_store_tag( tag3{ 0xAB, 0xCD, 0x05 } ) );
	static_assert( !mclo::tagged_ptr<int, tag3, 8>::can_store_tag( tag3{ 0xAB, 0xCD, 0x08 } ) );

	const mclo::tagged_ptr<int, tag3, 8> ptr( &value, expected );

	REQUIRE( ptr );
	CHECK( ptr.get() == &value );
	CHECK( *ptr == 55 );
	CHECK( ptr.tag() == expected );
}

namespace
{
	template <typename P>
	concept can_dereference_tagged = requires( const P& p ) { *p; };

	template <typename P>
	concept can_arrow_tagged = requires( const P& p ) { p.operator->(); };
}

static_assert( !can_dereference_tagged<mclo::tagged_ptr<const void, std::uint8_t, 4>> );
static_assert( !can_arrow_tagged<mclo::tagged_ptr<const void, std::uint8_t, 4>> );
