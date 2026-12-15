#include <catch2/catch_test_macros.hpp>

#include "fancy_pointer.hpp"
#include "test_lifetime.hpp"

#include "mclo/memory/polymorphic.hpp"

#include <numeric>
#include <string>

namespace
{
	struct abstract_base
	{
		virtual ~abstract_base() = default;

		virtual int get_value() const = 0;
		virtual void set_value( const int i ) = 0;
	};

	struct non_abstract : abstract_base
	{
		int get_value() const override
		{
			return 42;
		}
		void set_value( const int ) override
		{
		}
	};

	struct concrete : abstract_base
	{
		int m_value;

		explicit concrete( const int value )
			: m_value( value )
		{
		}

		int get_value() const final
		{
			return m_value;
		}

		void set_value( const int i ) final
		{
			m_value = i;
		}
	};

	struct init_list : concrete
	{
		init_list( const std::initializer_list<int> list, const int i )
			: concrete( std::accumulate( list.begin(), list.end(), i ) )
		{
		}
	};

	struct destroy_tracker : non_abstract, test::destroy_tracker
	{
		using test::destroy_tracker::destroy_tracker;
	};

	using poly = mclo::polymorphic<abstract_base>;
	static_assert( std::same_as<decltype( *std::declval<poly&&>() ), abstract_base&> );
	static_assert( std::same_as<decltype( *std::declval<const poly&&>() ), const abstract_base&> );

	struct allocator_moved : concrete
	{
		using concrete::concrete;
		bool m_moved = false;
		allocator_moved( const allocator_moved& ) = default;
		allocator_moved( allocator_moved&& ) = delete;
	};

	template <typename T>
	struct hook_allocator
	{
		using value_type = T;
		int* m_live;

		explicit hook_allocator( int& live ) noexcept
			: m_live( &live )
		{
		}
		template <typename U>
		hook_allocator( const hook_allocator<U>& other ) noexcept
			: m_live( other.m_live )
		{
		}

		T* allocate( std::size_t count )
		{
			return std::allocator<T>{}.allocate( count );
		}
		void deallocate( T* ptr, std::size_t count ) noexcept
		{
			std::allocator<T>{}.deallocate( ptr, count );
		}
		bool operator==( const hook_allocator& ) const noexcept = default;

		template <typename... Args>
		void construct( allocator_moved* ptr, Args&&... args )
			requires std::same_as<T, abstract_base>
		{
			std::construct_at( ptr, std::forward<Args>( args )... );
			++*m_live;
		}

		void construct( allocator_moved* ptr, allocator_moved&& source )
			requires std::same_as<T, abstract_base>
		{
			construct( ptr, std::exchange( source.m_value, -1 ) );
			ptr->m_moved = true;
		}

		void destroy( allocator_moved* ptr ) noexcept
			requires std::same_as<T, abstract_base>
		{
			std::destroy_at( ptr );
			--*m_live;
		}
	};
}

TEST_CASE( "mclo::polymorphic default construction", "[polymorphic]" )
{
	const mclo::polymorphic<non_abstract> object;
	CHECK( object->get_value() == 42 );
	CHECK_FALSE( object.valueless_after_move() );
}

TEST_CASE( "mclo::polymorphic value construction", "[polymorphic]" )
{
	const mclo::polymorphic<abstract_base> object( concrete( 11 ) );
	CHECK( object->get_value() == 11 );
	CHECK_FALSE( object.valueless_after_move() );
}

TEST_CASE( "mclo::polymorphic in place construction", "[polymorphic]" )
{
	const mclo::polymorphic<abstract_base> object( std::in_place_type<concrete>, 5 );
	CHECK( object->get_value() == 5 );
	CHECK_FALSE( object.valueless_after_move() );
}

TEST_CASE( "mclo::polymorphic in place construction with initializer list", "[polymorphic]" )
{
	const mclo::polymorphic<abstract_base> object( std::in_place_type<init_list>, { 3, 5, 6 }, 3 );
	CHECK( object->get_value() == 17 );
	CHECK_FALSE( object.valueless_after_move() );
}

TEST_CASE( "mclo::polymorphic copy construction", "[polymorphic]" )
{
	mclo::polymorphic<abstract_base> object1{ concrete( 10 ) };

	mclo::polymorphic<abstract_base> object2 = object1;
	object1->set_value( 75 );

	CHECK( object1->get_value() == 75 );
	CHECK( object2->get_value() == 10 );
	CHECK_FALSE( object1.valueless_after_move() );
	CHECK_FALSE( object2.valueless_after_move() );
}

TEST_CASE( "mclo::polymorphic move construction", "[polymorphic]" )
{
	mclo::polymorphic<abstract_base> object1{ concrete( 100 ) };
	mclo::polymorphic<abstract_base> object2 = std::move( object1 );

	CHECK( object2->get_value() == 100 );
	CHECK( object1.valueless_after_move() );
	CHECK_FALSE( object2.valueless_after_move() );
}

TEST_CASE( "mclo::polymorphic copy assignment", "[polymorphic]" )
{
	mclo::polymorphic<abstract_base> object1{ concrete( 25 ) };
	mclo::polymorphic<abstract_base> object2{ non_abstract() };

	object2 = object1;
	object1->set_value( 50 );

	CHECK( object1->get_value() == 50 );
	CHECK( object2->get_value() == 25 );
	CHECK_FALSE( object1.valueless_after_move() );
	CHECK_FALSE( object2.valueless_after_move() );
}

TEST_CASE( "mclo::polymorphic move assignment", "[polymorphic]" )
{
	mclo::polymorphic<abstract_base> object1{ concrete( 75 ) };
	mclo::polymorphic<abstract_base> object2{ non_abstract() };

	object2 = std::move( object1 );

	CHECK( object2->get_value() == 75 );
	CHECK( object1.valueless_after_move() );
	CHECK_FALSE( object2.valueless_after_move() );
}

TEST_CASE( "mclo::polymorphic swapping", "[polymorphic]" )
{
	mclo::polymorphic<abstract_base> object1{ concrete( 10 ) };
	mclo::polymorphic<abstract_base> object2{ non_abstract() };

	SECTION( "member swap" )
	{
		object1.swap( object2 );
		CHECK( object1->get_value() == 42 );
		CHECK( object2->get_value() == 10 );
	}
	SECTION( "free function swap" )
	{
		swap( object1, object2 );
		CHECK( object1->get_value() == 42 );
		CHECK( object2->get_value() == 10 );
	}
}

TEST_CASE( "mclo::polymorphic swapping with valueless", "[polymorphic]" )
{
	mclo::polymorphic<abstract_base> object1{ concrete( 30 ) };
	mclo::polymorphic<abstract_base> object2 = std::move( object1 );

	CHECK( object1.valueless_after_move() );

	std::swap( object1, object2 );

	CHECK( object2.valueless_after_move() );
	CHECK( object1->get_value() == 30 );
}

TEST_CASE( "mclo::polymorphic destruction", "[polymorphic]" )
{
	bool was_destroyed = false;

	{
		mclo::polymorphic<abstract_base> object( std::in_place_type<destroy_tracker>, was_destroyed );
		CHECK_FALSE( was_destroyed );
	}

	CHECK( was_destroyed );
}

TEST_CASE( "mclo::polymorphic get_allocator", "[polymorphic]" )
{
	mclo::polymorphic<abstract_base> object{ concrete( 42 ) };

	CHECK( object.get_allocator() == std::allocator<abstract_base>{} );
}

TEST_CASE( "lvalue derived object, construct polymorphic, copies derived value cleanly", "[polymorphic]" )
{
	concrete value( 99 );

	const mclo::polymorphic<abstract_base> object( value );

	CHECK( object->get_value() == 99 );
	CHECK_FALSE( object.valueless_after_move() );
}

TEST_CASE(
	"pmr::polymorphic with copy-only derived type and unequal resources, move construct and assign, copies cleanly",
	"[polymorphic]"
)
{
	struct copy_only_derived : abstract_base
	{
		int m_value;
		explicit copy_only_derived( int v ) noexcept
			: m_value( v )
		{
		}
		copy_only_derived( const copy_only_derived& ) = default;
		copy_only_derived( copy_only_derived&& ) = delete;
		int get_value() const override
		{
			return m_value;
		}
		void set_value( const int v ) override
		{
			m_value = v;
		}
	};

	std::pmr::monotonic_buffer_resource resource1( 1024 );
	std::pmr::monotonic_buffer_resource resource2( 1024 );
	mclo::pmr::polymorphic<abstract_base> source(
		std::allocator_arg, &resource1, std::in_place_type<copy_only_derived>, 77
	);

	mclo::pmr::polymorphic<abstract_base> moved( std::allocator_arg, &resource2, std::move( source ) );

	CHECK( source.valueless_after_move() );
	CHECK( moved->get_value() == 77 );
}

TEST_CASE(
	"polymorphic with fancy_allocator, construct copy move and destroy, works with fancy pointers", "[polymorphic]"
)
{
	using fancy_poly = mclo::polymorphic<abstract_base, test::fancy_allocator<abstract_base>>;
	static_assert( std::same_as<fancy_poly::pointer, test::fancy_pointer<abstract_base>> );

	fancy_poly first( std::in_place_type<concrete>, 42 );
	CHECK( first->get_value() == 42 );

	const fancy_poly copied( first );
	CHECK( copied->get_value() == 42 );

	fancy_poly moved( std::move( first ) );
	CHECK( first.valueless_after_move() );
	CHECK( moved->get_value() == 42 );

	moved->set_value( 99 );
	CHECK( moved->get_value() == 99 );
	CHECK( copied->get_value() == 42 );

	first = copied;
	CHECK( first->get_value() == 42 );
}

TEST_CASE( "always-equal fancy allocator, move copy-only derived value, transfers ownership", "[polymorphic]" )
{
	using wrapper = mclo::polymorphic<abstract_base, test::fancy_allocator<abstract_base>>;
	wrapper source( std::in_place_type<allocator_moved>, 42 );
	const auto original = source.operator->();

	wrapper target( std::allocator_arg, source.get_allocator(), std::move( source ) );

	CHECK( target.operator->() == original );
	CHECK( target->get_value() == 42 );
}

TEST_CASE(
	"polymorphic with custom allocator hooks, move across allocators, uses base allocator for derived value",
	"[polymorphic]"
)
{
	using alloc = hook_allocator<abstract_base>;
	using wrapper = mclo::polymorphic<abstract_base, alloc>;
	int first = 0, second = 0;
	{
		wrapper source( std::allocator_arg, alloc( first ), std::in_place_type<allocator_moved>, 42 );
		CHECK( first == 1 );

		wrapper target( std::allocator_arg, alloc( second ), std::move( source ) );

		CHECK( first == 0 );
		CHECK( second == 1 );
		CHECK( target->get_value() == 42 );
		CHECK( static_cast<const allocator_moved&>( *target ).m_moved );
	}
	CHECK( second == 0 );
}

TEST_CASE(
	"polymorphic with non-trivial derived type, constexpr evaluation, succeeds at compile time", "[polymorphic]"
)
{
	struct cx_base
	{
		constexpr virtual ~cx_base() = default;
		constexpr virtual int value() const = 0;
	};
	struct cx_derived : cx_base
	{
		std::string text;
		constexpr explicit cx_derived( const char* s )
			: text( s )
		{
		}
		constexpr int value() const override
		{
			return static_cast<int>( text.size() );
		}
	};

	constexpr auto eval = []() {
		mclo::polymorphic<cx_base> a( std::in_place_type<cx_derived>, "hello" );
		mclo::polymorphic<cx_base> b( a );
		return a->value() + b->value();
	};

	STATIC_CHECK( eval() == 10 );
}
