#include <catch2/catch_test_macros.hpp>

#include "mclo/memory/indirect.hpp"

#include "mclo/allocator/arena_allocator.hpp"

#include <memory>
#include <optional>
#include <string>

namespace
{
	struct destroy_tracker
	{
		bool& m_destroyed;

		~destroy_tracker()
		{
			m_destroyed = true;
		}
	};

	struct recursive_node
	{
		int value = 0;
		std::optional<mclo::indirect<recursive_node>> next;
	};

	struct immovable_value
	{
		int value = 0;

		explicit immovable_value( int v )
			: value( v )
		{
		}

		immovable_value( const immovable_value& ) = delete;
		immovable_value& operator=( const immovable_value& ) = delete;
		immovable_value( immovable_value&& ) = delete;
		immovable_value& operator=( immovable_value&& ) = delete;
	};

	struct copy_only_value
	{
		int value = 0;

		explicit copy_only_value( int v )
			: value( v )
		{
		}

		copy_only_value( const copy_only_value& ) = default;
		copy_only_value& operator=( const copy_only_value& ) = default;
		copy_only_value( copy_only_value& ) = delete;
		copy_only_value( copy_only_value&& ) = delete;
		copy_only_value& operator=( copy_only_value&& ) = delete;
	};

	struct less_only_value
	{
		int value = 0;

		bool operator==( const less_only_value& other ) const = default;

		bool operator<( const less_only_value& other ) const
		{
			return value < other.value;
		}
	};
}

TEST_CASE( "mclo::indirect default construction", "[indirect]" )
{
	const mclo::indirect<int> object;
	CHECK( *object == 0 ); // Default constructed int is 0
	CHECK_FALSE( object.valueless_after_move() );
}

TEST_CASE( "mclo::indirect allocator construct", "[indirect]" )
{
	mclo::memory_arena resource( sizeof( int ) );
	const mclo::indirect<int, mclo::arena_allocator<int>> object( std::allocator_arg, resource );

	CHECK( *object == 0 ); // Default constructed int is 0
	CHECK( object.get_allocator() == resource );
}

TEST_CASE( "mclo::indirect value construction", "[indirect]" )
{
	const mclo::indirect<int> object( 42 );
	CHECK( *object == 42 );
	CHECK_FALSE( object.valueless_after_move() );
}

TEST_CASE( "mclo::indirect allocator value construct", "[indirect]" )
{
	mclo::memory_arena resource( sizeof( int ) );
	const mclo::indirect<int, mclo::arena_allocator<int>> object( std::allocator_arg, resource, 42 );

	CHECK( *object == 42 );
	CHECK( object.get_allocator() == resource );
}

TEST_CASE( "mclo::indirect deduction guide", "[indirect]" )
{
	mclo::indirect object{ 42 };

	CHECK( *object == 42 );
	static_assert( std::same_as<decltype( object ), mclo::indirect<int>> );
}

TEST_CASE( "mclo::indirect allocator deduction guide", "[indirect]" )
{
	mclo::memory_arena resource( sizeof( int ) );
	const mclo::indirect object( std::allocator_arg, mclo::arena_allocator<int>( resource ), 42 );

	CHECK( *object == 42 );
	CHECK( object.get_allocator() == resource );
}

TEST_CASE( "mclo::indirect in place construction", "[indirect]" )
{
	const mclo::indirect<std::string> object( std::in_place, 5, 'a' );
	CHECK( *object == "aaaaa" );
	CHECK_FALSE( object.valueless_after_move() );
}

TEST_CASE( "mclo::indirect in place construction with allocator", "[indirect]" )
{
	mclo::memory_arena resource( 1 );
	const mclo::indirect<std::string, mclo::arena_allocator<std::string>> object(
		std::allocator_arg, resource, std::in_place, 5, 'a'
	);
	CHECK( *object == "aaaaa" );
	CHECK_FALSE( object.valueless_after_move() );
	CHECK( object.get_allocator() == resource );
}

TEST_CASE( "mclo::indirect in place construction with initializer list", "[indirect]" )
{
	const mclo::indirect<std::string> object( std::in_place, { 'a', 'b', 'c', 'd', 'e' } );
	CHECK( *object == "abcde" );
	CHECK_FALSE( object.valueless_after_move() );
}

TEST_CASE( "mclo::indirect in place construction with initializer list and allocator", "[indirect]" )
{
	mclo::memory_arena resource( 1 );
	const mclo::indirect<std::string, mclo::arena_allocator<std::string>> object(
		std::allocator_arg, resource, std::in_place, { 'a', 'b', 'c', 'd', 'e' }
	);
	CHECK( *object == "abcde" );
	CHECK_FALSE( object.valueless_after_move() );
	CHECK( object.get_allocator() == resource );
}

TEST_CASE( "mclo::indirect copy construction", "[indirect]" )
{
	mclo::indirect<int> object1{ 50 };

	mclo::indirect<int> object2 = object1;
	*object1 = 75;

	CHECK( *object1 == 75 );
	CHECK( *object2 == 50 );
	CHECK_FALSE( object1.valueless_after_move() );
	CHECK_FALSE( object2.valueless_after_move() );
}

TEST_CASE( "mclo::indirect move construction", "[indirect]" )
{
	mclo::indirect<int> object1{ 100 };
	mclo::indirect<int> object2 = std::move( object1 );

	CHECK( *object2 == 100 );
	CHECK( object1.valueless_after_move() );
	CHECK_FALSE( object2.valueless_after_move() );
}

TEST_CASE( "mclo::indirect copy assignment", "[indirect]" )
{
	mclo::indirect<int> object1{ 25 };
	mclo::indirect<int> object2;

	object2 = object1;
	*object1 = 50;

	CHECK( *object1 == 50 );
	CHECK( *object2 == 25 );
	CHECK_FALSE( object1.valueless_after_move() );
	CHECK_FALSE( object2.valueless_after_move() );
}

TEST_CASE( "mclo::indirect move assignment", "[indirect]" )
{
	mclo::indirect<int> object1{ 75 };
	mclo::indirect<int> object2;

	object2 = std::move( object1 );

	CHECK( *object2 == 75 );
	CHECK( object1.valueless_after_move() );
	CHECK_FALSE( object2.valueless_after_move() );
}

TEST_CASE( "mclo::indirect swapping", "[indirect]" )
{
	mclo::indirect<int> object1{ 10 };
	mclo::indirect<int> object2{ 20 };

	SECTION( "member swap" )
	{
		object1.swap( object2 );
		CHECK( *object1 == 20 );
		CHECK( *object2 == 10 );
	}
	SECTION( "free function swap" )
	{
		swap( object1, object2 );
		CHECK( *object1 == 20 );
		CHECK( *object2 == 10 );
	}
}

TEST_CASE( "mclo::indirect swapping with valueless", "[indirect]" )
{
	mclo::indirect<int> object1{ 30 };
	mclo::indirect<int> object2 = std::move( object1 );

	CHECK( object1.valueless_after_move() );

	std::swap( object1, object2 );

	CHECK( object2.valueless_after_move() );
	CHECK( *object1 == 30 );
}

TEST_CASE( "mclo::indirect dereference operators", "[indirect]" )
{
	struct Data
	{
		int value;
		void set( int v )
		{
			value = v;
		}
	};
	mclo::indirect<Data> object{ 5 };
	CHECK( object->value == 5 );

	object->set( 15 );

	CHECK( object->value == 15 );
}

TEST_CASE( "mclo::indirect destruction", "[indirect]" )
{
	bool was_destroyed = false;

	{
		mclo::indirect<destroy_tracker> object{ was_destroyed };
	}

	CHECK( was_destroyed );
}

TEST_CASE( "mclo::indirect equality and comparison", "[indirect]" )
{
	mclo::indirect<int> object1{ 50 };
	mclo::indirect<int> object2{ 50 };
	mclo::indirect<int> object3{ 75 };
	mclo::indirect<int> object4 = std::move( object1 );

	CHECK( ( object2 == object3 ) == false );
	CHECK( object2 == 50 );
	CHECK( object3 != 50 );

	CHECK( object2 <=> object3 == std::strong_ordering::less );
	CHECK( object3 <=> object2 == std::strong_ordering::greater );
	CHECK( object2 <=> 50 == std::strong_ordering::equal );

	CHECK( object1.valueless_after_move() );
	CHECK( object4 == object2 );
	CHECK( object1 != object2 );
	CHECK( object1 != object3 );
	CHECK( object1 != object4 );
}

TEST_CASE( "recursive indirect, move assign from owned child, takes child without use after free", "[indirect]" )
{
	mclo::indirect<recursive_node> root( std::in_place, 1, std::nullopt );
	root->next.emplace( std::in_place, 2, std::nullopt );
	root->next->operator->()->next.emplace( std::in_place, 3, std::nullopt );

	root = std::move( *root->next );

	REQUIRE_FALSE( root.valueless_after_move() );
	CHECK( root->value == 2 );
	REQUIRE( root->next.has_value() );
	CHECK( ( **root->next ).value == 3 );
}

TEST_CASE( "recursive indirect, copy assign from owned child, copies child cleanly", "[indirect]" )
{
	mclo::indirect<recursive_node> root( std::in_place, 1, std::nullopt );
	root->next.emplace( std::in_place, 2, std::nullopt );

	root = *root->next;

	REQUIRE_FALSE( root.valueless_after_move() );
	CHECK( root->value == 2 );
	CHECK_FALSE( root->next.has_value() );
}

TEST_CASE( "move-only indirect, move construct and move assign, transfers ownership", "[indirect]" )
{
	mclo::indirect<std::unique_ptr<int>> a( std::make_unique<int>( 10 ) );
	mclo::indirect<std::unique_ptr<int>> b( std::move( a ) );
	mclo::indirect<std::unique_ptr<int>> c( std::make_unique<int>( 20 ) );

	c = std::move( b );

	CHECK( a.valueless_after_move() );
	CHECK( b.valueless_after_move() );
	REQUIRE_FALSE( c.valueless_after_move() );
	REQUIRE( *c != nullptr );
	CHECK( **c == 10 );
}

TEST_CASE( "immovable indirect, move construct and move assign, transfers ownership", "[indirect]" )
{
	mclo::indirect<immovable_value> a( std::in_place, 42 );
	const immovable_value* const original_addr = a.operator->();
	mclo::indirect<immovable_value> b( std::move( a ) );
	mclo::indirect<immovable_value> c( std::in_place, 99 );

	c = std::move( b );

	CHECK( a.valueless_after_move() );
	CHECK( b.valueless_after_move() );
	CHECK( c.operator->() == original_addr );
	CHECK( c->value == 42 );
}

TEST_CASE( "copy-only indirect, copy construct and copy assign, uses const copy and assigns in place", "[indirect]" )
{
	const mclo::indirect<copy_only_value> source( std::in_place, 123 );
	mclo::indirect<copy_only_value> target( source );
	const copy_only_value* const target_addr = target.operator->();

	target->value = 456;
	target = source;

	CHECK( target.operator->() == target_addr );
	CHECK( target->value == 123 );
}

TEST_CASE( "indirect value assignment, non-valueless and valueless, updates or constructs value", "[indirect]" )
{
	mclo::indirect<int> object( 10 );
	const int* const addr = object.operator->();

	object = 20;

	CHECK( object.operator->() == addr );
	CHECK( *object == 20 );

	mclo::indirect<int> moved_to( std::move( object ) );
	REQUIRE( object.valueless_after_move() );

	object = 30;

	CHECK_FALSE( object.valueless_after_move() );
	CHECK( *object == 30 );
	CHECK( *moved_to == 20 );
}

TEST_CASE( "indirect holding less-only type, three-way comparison, synthesizes weak ordering", "[indirect]" )
{
	const mclo::indirect<less_only_value> a( std::in_place, 1 );
	const mclo::indirect<less_only_value> b( std::in_place, 2 );
	mclo::indirect<less_only_value> moved_from( std::in_place, 3 );
	const mclo::indirect<less_only_value> moved_to( std::move( moved_from ) );

	CHECK( ( a <=> b ) == std::weak_ordering::less );
	CHECK( ( b <=> a ) == std::weak_ordering::greater );
	CHECK( ( a <=> less_only_value{ 1 } ) == std::weak_ordering::equivalent );
	CHECK( ( moved_from <=> a ) == std::weak_ordering::less );
	CHECK( ( moved_from <=> less_only_value{ 1 } ) == std::weak_ordering::less );
	CHECK( ( moved_to <=> b ) == std::weak_ordering::greater );
}

TEST_CASE( "indirect rvalue dereference, moves owned value", "[indirect]" )
{
	mclo::indirect<std::string> object( std::in_place, "hello world" );

	const std::string extracted = *std::move( object );

	CHECK( extracted == "hello world" );
	CHECK_FALSE( object.valueless_after_move() );
}

TEST_CASE( "indirect std::hash, matches underlying value hash", "[indirect]" )
{
	mclo::indirect<int> object( 42 );
	const std::hash<mclo::indirect<int>> hasher{};

	CHECK( hasher( object ) == std::hash<int>{}( 42 ) );

	const mclo::indirect<int> moved_to( std::move( object ) );
	CHECK( hasher( moved_to ) == std::hash<int>{}( 42 ) );
	CHECK( object.valueless_after_move() );
	CHECK( hasher( object ) == hasher( object ) );
}

TEST_CASE( "indirect of different value types, equality and three-way comparison, resolve unambiguously", "[indirect]" )
{
	const mclo::indirect<int> a( 10 );
	const mclo::indirect<long> b( 10L );
	const mclo::indirect<long> c( 20L );

	CHECK( a == b );
	CHECK_FALSE( a == c );
	CHECK( ( a <=> c ) == std::strong_ordering::less );
}

TEST_CASE( "indirect of non-comparable type, equality_comparable concept, evaluates to false cleanly", "[indirect]" )
{
	struct non_comparable
	{
		int x = 0;
	};

	STATIC_CHECK_FALSE( std::equality_comparable<mclo::indirect<non_comparable>> );
}

TEST_CASE(
	"pmr::indirect with unequal resources, copy assign into non-valueless target, constructs a replacement",
	"[indirect]"
)
{
	std::pmr::monotonic_buffer_resource resource1( 1024 );
	std::pmr::monotonic_buffer_resource resource2( 1024 );
	mclo::pmr::indirect<int> target( std::allocator_arg, &resource1, 10 );
	const mclo::pmr::indirect<int> source( std::allocator_arg, &resource2, 99 );
	const int* const original_addr = target.operator->();

	target = source;

	CHECK( target.operator->() != original_addr );
	CHECK( target.get_allocator().resource() == &resource1 );
	CHECK( *target == 99 );
}

TEST_CASE( "pmr::indirect with allocator-only move, move across resources, uses allocator construction", "[indirect]" )
{
	struct value
	{
		using allocator_type = std::pmr::polymorphic_allocator<value>;
		std::pmr::memory_resource* m_resource;

		value() = default;
		explicit value( allocator_type alloc )
			: m_resource( alloc.resource() )
		{
		}
		value( value&& ) = delete;
		value( value&&, allocator_type alloc )
			: m_resource( alloc.resource() )
		{
		}
	};

	std::pmr::monotonic_buffer_resource first, second;
	mclo::pmr::indirect<value> source( std::allocator_arg, &first );

	mclo::pmr::indirect<value> target( std::allocator_arg, &second, std::move( source ) );

	CHECK( source.valueless_after_move() );
	CHECK( target->m_resource == &second );
}
