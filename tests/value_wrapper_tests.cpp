#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include "consteval_check.hpp"

#include "mclo/memory/copy_on_write.hpp"
#include "mclo/memory/indirect.hpp"
#include "mclo/memory/polymorphic.hpp"
#include "mclo/meta/type_list.hpp"

#include <optional>

namespace
{
	template <typename T>
	struct propagating_allocator
	{
		using value_type = T;
		using propagate_on_container_copy_assignment = std::true_type;
		using propagate_on_container_move_assignment = std::true_type;
		using is_always_equal = std::true_type;

		int m_id;
		bool m_move_assigned = false;

		constexpr explicit propagating_allocator( int id ) noexcept
			: m_id( id )
		{
		}
		constexpr propagating_allocator( const propagating_allocator& ) noexcept = default;
		template <typename U>
		constexpr propagating_allocator( const propagating_allocator<U>& other ) noexcept
			: m_id( other.m_id )
		{
		}

		constexpr propagating_allocator& operator=( const propagating_allocator& ) noexcept = default;
		constexpr propagating_allocator& operator=( propagating_allocator&& other ) noexcept
		{
			m_id = other.m_id;
			m_move_assigned = true;
			return *this;
		}

		constexpr T* allocate( std::size_t count )
		{
			return std::allocator<T>{}.allocate( count );
		}
		constexpr void deallocate( T* ptr, std::size_t count ) noexcept
		{
			std::allocator<T>{}.deallocate( ptr, count );
		}
		constexpr bool operator==( const propagating_allocator& ) const noexcept
		{
			return true;
		}
	};

	template <template <typename, typename> typename Wrapper>
	struct node
	{
		using wrapper = Wrapper<node, propagating_allocator<node>>;
		int m_value = 0;
		std::optional<wrapper> m_child;
	};

	using recursive_types = mclo::meta::type_list<node<mclo::indirect>, node<mclo::polymorphic>>;

	struct equality_result
	{
		explicit operator bool() const noexcept
		{
			return true;
		}
		operator int() const
		{
			throw 1;
		}
	};

	struct comparable
	{
		friend equality_result operator==( const comparable&, const comparable& ) noexcept
		{
			return {};
		}
	};

	using equality_types = mclo::meta::type_list<mclo::indirect<comparable>, mclo::copy_on_write<comparable>>;
}

TEMPLATE_LIST_TEST_CASE(
	"propagating allocator, assign from owned child, preserves child allocator and value",
	"[indirect][polymorphic]",
	recursive_types
)
{
	constexpr auto assign = []( bool move ) {
		using wrapper = typename TestType::wrapper;
		using alloc = typename wrapper::allocator_type;
		wrapper root( std::allocator_arg, alloc( 1 ) );
		root->m_child.emplace( std::allocator_arg, alloc( 2 ) );
		( **root->m_child ).m_value = 42;

		if ( move )
		{
			root = std::move( *root->m_child );
		}
		else
		{
			root = *root->m_child;
		}

		return !root.valueless_after_move() && root->m_value == 42 && root.get_allocator().m_id == 2
			&& root.get_allocator().m_move_assigned == move;
	};

	CONSTEVAL_CHECK( assign( false ) );
	CONSTEVAL_CHECK( assign( true ) );
}

TEST_CASE(
	"indirect with propagating allocator, copy into or from valueless wrapper, copy assigns allocator", "[indirect]"
)
{
	using alloc = propagating_allocator<int>;
	mclo::indirect<int, alloc> source( std::allocator_arg, alloc( 1 ), 42 );
	mclo::indirect<int, alloc> target( std::move( source ) );

	SECTION( "from valueless" )
	{
		target = source;
		CHECK( target.valueless_after_move() );
		CHECK_FALSE( target.get_allocator().m_move_assigned );
	}
	SECTION( "into valueless" )
	{
		source = target;
		CHECK_FALSE( source.get_allocator().m_move_assigned );
		CHECK( *source == 42 );
	}
}

TEMPLATE_LIST_TEST_CASE(
	"equality proxy with throwing implicit conversion, compare, uses explicit bool conversion",
	"[indirect][copy_on_write]",
	equality_types
)
{
	const TestType first, second;

	CHECK( first == second );
	CHECK( first == comparable{} );
}
