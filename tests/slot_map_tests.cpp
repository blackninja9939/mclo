#include <catch2/catch_template_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_adapters.hpp>
#include <catch2/generators/catch_generators_random.hpp>
#include <catch2/matchers/catch_matchers_all.hpp>

#include "consteval_check.hpp"
#include "fancy_pointer.hpp"

#include "mclo/container/dense_slot_map.hpp"
#include "mclo/meta/type_list.hpp"

#include <random>
#include <unordered_set>

using namespace Catch::Matchers;

template <typename T, std::size_t TotalBits, std::size_t GenerationBits>
struct Catch::StringMaker<mclo::slot_map_handle<T, TotalBits, GenerationBits>>
{
	using handle = mclo::slot_map_handle<T, TotalBits, GenerationBits>;
	using pair = std::pair<typename handle::representation_type, typename handle::representation_type>;

	static std::string convert( const mclo::slot_map_handle<T, TotalBits, GenerationBits> value )
	{
		return Catch::StringMaker<pair>::convert( pair( value.index, value.generation ) );
	}
};

namespace
{
	using test_map = mclo::dense_slot_map<std::string>;
	using fancy_test_map = mclo::dense_slot_map<std::string, 32, 8, fancy_allocator<std::string>>;
	using test_types = mclo::meta::type_list<test_map, fancy_test_map>;

	template <bool Copyable>
	struct throwing_relocation
	{
		explicit throwing_relocation( bool fail )
			: fail( fail )
		{
		}

		throwing_relocation( const throwing_relocation& other )
			requires Copyable
			: throwing_relocation( other.fail )
		{
			if ( fail )
			{
				throw std::runtime_error( "copy failed" );
			}
		}

		throwing_relocation( throwing_relocation&& other )
			: throwing_relocation( other.fail )
		{
			if ( fail )
			{
				throw std::runtime_error( "move failed" );
			}
		}

		bool fail;
	};

	struct allocation_state
	{
		int blocks = 0;
		int indices = 0;
		int destroyed_values = 0;
		std::size_t max_slots = std::numeric_limits<std::size_t>::max() / sizeof( test_map::handle_type );
		int fail_at_index = -1;
		bool fail_slot = false;
		bool fail_value = false;
	};

	template <typename T>
	struct slot_allocator
	{
		using value_type = T;
		using propagate_on_container_copy_assignment = std::true_type;

		std::shared_ptr<allocation_state> state = std::make_shared<allocation_state>();

		slot_allocator() = default;
		slot_allocator( const slot_allocator& ) noexcept = default;
		slot_allocator& operator=( const slot_allocator& ) noexcept = default;

		template <typename U>
		slot_allocator( const slot_allocator<U>& other ) noexcept
			: state( other.state )
		{
		}

		slot_allocator select_on_container_copy_construction() const
		{
			return {};
		}

		bool operator==( const slot_allocator& ) const noexcept = default;

		std::size_t max_size() const noexcept
			requires std::same_as<T, test_map::handle_type>
		{
			return state->max_slots;
		}

		T* allocate( const std::size_t count )
		{
			T* const ptr = std::allocator<T>{}.allocate( count );
			++state->blocks;
			return ptr;
		}

		void deallocate( T* ptr, const std::size_t count ) noexcept
		{
			--state->blocks;
			std::allocator<T>{}.deallocate( ptr, count );
		}

		template <typename U, typename... Args>
			requires mclo::any_of_type<U, std::uint32_t, test_map::handle_type, std::string>
		void construct( U* ptr, Args&&... args )
		{
			if ( ( std::is_same_v<U, std::uint32_t> && state->indices == state->fail_at_index )
				 || ( std::is_same_v<U, test_map::handle_type> && state->fail_slot )
				 || ( std::is_same_v<U, std::string> && state->fail_value ) )
			{
				throw std::runtime_error( "construction failed" );
			}
			std::construct_at( ptr, std::forward<Args>( args )... );
			if constexpr ( std::is_same_v<U, std::uint32_t> )
			{
				++state->indices;
			}
		}

		template <typename U>
		void destroy( U* ptr ) noexcept
		{
			if constexpr ( std::is_same_v<U, std::uint32_t> )
			{
				--state->indices;
			}
			else if constexpr ( mclo::any_of_type<U, throwing_relocation<true>, throwing_relocation<false>> )
			{
				++state->destroyed_values;
			}
			std::destroy_at( ptr );
		}
	};

	using tracked_map = mclo::dense_slot_map<std::string, 32, 8, slot_allocator<std::string>>;

	template <typename T>
	struct narrow_allocator
	{
		using value_type = T;
		using size_type = std::uint16_t;

		narrow_allocator() = default;
		template <typename U>
		narrow_allocator( const narrow_allocator<U>& ) noexcept
		{
		}

		bool operator==( const narrow_allocator& ) const noexcept = default;

		T* allocate( const size_type count )
		{
			return std::allocator<T>{}.allocate( count );
		}

		void deallocate( T* ptr, const size_type count ) noexcept
		{
			std::allocator<T>{}.deallocate( ptr, count );
		}
	};

	struct throwing_tester
	{
		throwing_tester() = default;
		explicit throwing_tester( int val )
			: i( val )
		{
			if ( i == 5 )
			{
				throw std::runtime_error( "Error" );
			}
		}
		int i;
	};

	// Utility functions
	template <typename T>
	void check_empty( const T& map )
	{
		CHECK( map.size() == 0 );
		CHECK( map.empty() );
		CHECK( map.begin() == map.end() );
		CHECK( map.cbegin() == map.cend() );
	}

	template <typename T>
	void check_not_empty( const T& map )
	{
		CHECK( map.size() > 0 );
		CHECK( !map.empty() );
		CHECK( map.begin() != map.end() );
	}
}

TEST_CASE( "SlotMapHandle Default Construct Is Null", "[slot_map]" )
{
	using handle_type = mclo::slot_map_handle<int, 32, 8>;
	handle_type handle;
	CHECK( handle.is_null() );
}

TEST_CASE( "SlotMapHandle Construct With Values Not Null", "[slot_map]" )
{
	using handle_type = mclo::slot_map_handle<int, 32, 8>;
	handle_type handle{ 16, 8 };
	CHECK_FALSE( handle.is_null() );
	CHECK( handle.index == 16 );
	CHECK( handle.generation == 8 );
}

TEST_CASE( "SlotMapHandle Get Combined Is Expected", "[slot_map]" )
{
	using handle_type = mclo::slot_map_handle<int, 32, 8>;
	handle_type handle{ 16, 8 };
	CHECK( handle.get_combined() == ( ( 8u << ( 32u - 8u ) ) | 16u ) );
}

TEST_CASE( "SlotMapHandle Set Combined Expected Value Not Null", "[slot_map]" )
{
	using handle_type = mclo::slot_map_handle<int, 32, 8>;
	handle_type handle;
	handle.set_combined( ( 8u << ( 32u - 8u ) ) | 16u );
	CHECK_FALSE( handle.is_null() );
	CHECK( handle.index == 16 );
	CHECK( handle.generation == 8 );
}

TEST_CASE( "SlotMapHandle Same Values Compare Equal Are Equal", "[slot_map]" )
{
	using handle_type = mclo::slot_map_handle<int, 32, 8>;
	handle_type handle1{ 16, 8 };
	handle_type handle2{ 16, 8 };
	CHECK( handle1 == handle2 );
}

TEST_CASE( "SlotMapHandle Different Index Compare Equal Are Not Equal", "[slot_map]" )
{
	using handle_type = mclo::slot_map_handle<int, 32, 8>;
	handle_type handle1{ 16, 8 };
	handle_type handle2{ 17, 8 };
	CHECK( handle1 != handle2 );
}

TEST_CASE( "SlotMapHandle Different Generation Compare Equal Are Not Equal", "[slot_map]" )
{
	using handle_type = mclo::slot_map_handle<int, 32, 8>;
	handle_type handle1{ 16, 8 };
	handle_type handle2{ 16, 7 };
	CHECK( handle1 != handle2 );
}

TEMPLATE_LIST_TEST_CASE( "DenseSlotMap Default Construct Is Empty", "[slot_map]", test_types )
{
	TestType map;
	check_empty( map );
	CHECK( map.slot_count() == 0 );
	CHECK( map.capacity() == 0 );
}

TEMPLATE_LIST_TEST_CASE( "DenseSlotMap Allocator Construct Is Empty With Expected Allocator", "[slot_map]", test_types )
{
	typename TestType::allocator_type allocator;
	TestType map( allocator );
	check_empty( map );
	CHECK( map.slot_count() == 0 );
	CHECK( map.capacity() == 0 );
	CHECK( map.get_allocator() == allocator );
}

TEMPLATE_LIST_TEST_CASE(
	"DenseSlotMap Reserve Slot Constructor Is Empty With Reserved Slots", "[slot_map]", test_types
)
{
	TestType map( 5 );
	check_empty( map );
	CHECK( map.slot_count() == 5 );
}

TEMPLATE_LIST_TEST_CASE( "DenseSlotMap Null Handle Is Valid Is False", "[slot_map]", test_types )
{
	TestType map;
	typename TestType::handle_type handle;
	CHECK_FALSE( map.is_valid( handle ) );
}

TEMPLATE_LIST_TEST_CASE( "DenseSlotMap Null Handle Lookup Is Nullptr", "[slot_map]", test_types )
{
	TestType map;
	typename TestType::handle_type handle;
	CHECK( map.lookup( handle ) == nullptr );
}

TEMPLATE_LIST_TEST_CASE(
	"DenseSlotMap Insert LValue Value Is Inserted And Returns Valid Handle", "[slot_map]", test_types
)
{
	TestType map;
	const std::string value = "hello";
	auto handle = map.insert( value );
	check_not_empty( map );
	CHECK( map.slot_count() == 1 );
	CHECK( map.capacity() >= 1 );
	CHECK( handle.index == 0 );
	CHECK( handle.generation == 0 );
	CHECK( map.is_valid( handle ) );
	using pointer = typename TestType::pointer;
	const pointer ptr = map.lookup( handle );
	REQUIRE( ptr != nullptr );
	CHECK( *ptr == value );
}

TEMPLATE_LIST_TEST_CASE(
	"DenseSlotMap Insert RValue Value Is Inserted And Returns Valid Handle", "[slot_map]", test_types
)
{
	TestType map;
	std::string value = "hello";
	auto handle = map.insert( std::move( value ) );
	CHECK( value.empty() );
	check_not_empty( map );
	CHECK( map.slot_count() == 1 );
	CHECK( map.capacity() >= 1 );
	CHECK( handle.index == 0 );
	CHECK( handle.generation == 0 );
	CHECK( map.is_valid( handle ) );
	using pointer = typename TestType::pointer;
	const pointer ptr = map.lookup( handle );
	REQUIRE( ptr != nullptr );
	CHECK( *ptr == "hello" );
}

TEMPLATE_LIST_TEST_CASE( "DenseSlotMap Emplace Value Is Inserted And Returns Valid Handle", "[slot_map]", test_types )
{
	TestType map;
	const std::string value( 6, 'a' );
	auto handle = map.emplace( 6, 'a' );
	check_not_empty( map );
	CHECK( map.slot_count() == 1 );
	CHECK( map.capacity() >= 1 );
	CHECK( handle.index == 0 );
	CHECK( handle.generation == 0 );
	CHECK( map.is_valid( handle ) );
	using pointer = typename TestType::pointer;
	const pointer ptr = map.lookup( handle );
	REQUIRE( ptr != nullptr );
	CHECK( *ptr == value );
}

TEMPLATE_LIST_TEST_CASE(
	"DenseSlotMap Emplace And Get Value Is Inserted And Returns Valid Handle", "[slot_map]", test_types
)
{
	TestType map;
	const std::string value( 6, 'a' );
	auto [ object, handle ] = map.emplace_and_get( 6, 'a' );
	check_not_empty( map );
	CHECK( map.slot_count() == 1 );
	CHECK( map.capacity() >= 1 );
	CHECK( handle.index == 0 );
	CHECK( handle.generation == 0 );
	CHECK( map.is_valid( handle ) );
	using pointer = typename TestType::pointer;
	const pointer ptr = map.lookup( handle );
	REQUIRE( ptr != nullptr );
	CHECK( *ptr == value );
	CHECK( std::pointer_traits<pointer>::pointer_to( object ) == ptr );
	CHECK( object == *ptr );
}

TEMPLATE_LIST_TEST_CASE( "DenseSlotMap Repeated Insertion Uniqu Handles And Objects", "[slot_map]", test_types )
{
	TestType map;
	std::unordered_set<typename TestType::handle_type> handles;
	handles.reserve( 20 );

	for ( int i = 0; i < 20; ++i )
	{
		const auto handle = map.insert( std::to_string( i ) );
		handles.insert( handle );
	}

	CHECK( map.size() == 20u );
	CHECK( map.slot_count() == 20u );
	CHECK( map.capacity() >= 20u );
	CHECK( handles.size() == 20u );
	std::unordered_set<typename TestType::value_type*> ptrs;
	ptrs.reserve( 20 );
	for ( const auto handle : handles )
	{
		ptrs.insert( std::to_address( map.lookup( handle ) ) );
	}
	CHECK( ptrs.size() == 20u );
}

TEST_CASE( "DenseSlotMap Insert More Than Max Size Throws Length Error", "[slot_map]" )
{
	mclo::dense_slot_map<int> map;
	using size_type = typename mclo::dense_slot_map<int>::size_type;
	const size_type max_size = map.max_size();
	map.reserve( max_size );
	for ( size_type i = 0; i < max_size; ++i )
	{
		( void )map.insert( i );
	}
	CHECK_THROWS_AS( map.insert( 0 ), std::length_error );
	CHECK_THROWS_AS( map.emplace( 0 ), std::length_error );
	CHECK_THROWS_AS( map.emplace_and_get( 0 ), std::length_error );
}

TEMPLATE_LIST_TEST_CASE( "DenseSlotMap Insert After Erase Same Index Higher Generation", "[slot_map]", test_types )
{
	TestType map;
	auto handle = map.insert( "42" );
	map.erase( handle );
	handle = map.insert( "9939" );
	check_not_empty( map );
	CHECK( map.slot_count() == 1 );
	CHECK( map.capacity() >= 1 );
	CHECK( handle.index == 0 );
	CHECK( handle.generation == 1 );
	CHECK( map.is_valid( handle ) );
	using pointer = typename TestType::pointer;
	const pointer ptr = map.lookup( handle );
	REQUIRE( ptr != nullptr );
	CHECK( *ptr == "9939" );
}

TEST_CASE( "DenseSlotMap Insert Throwing Type Strong Exception Guarantee Held", "[slot_map]" )
{
	mclo::dense_slot_map<throwing_tester> map;
	auto success_handle = map.emplace( 0 );
	CHECK_THROWS_AS( map.emplace( 5 ), std::runtime_error );
	CHECK( map.size() == 1 );
	CHECK( map.slot_count() == 1 );
	CHECK( map.is_valid( success_handle ) );
	throwing_tester* ptr = map.lookup( success_handle );
	REQUIRE( ptr != nullptr );
	CHECK( ptr->i == 0 );
}

TEMPLATE_LIST_TEST_CASE( "DenseSlotMap Reserve Slots Increases Slots But Capacity Unchanged", "[slot_map]", test_types )
{
	TestType map;
	map.reserve_slots( 2 );
	check_empty( map );
	CHECK( map.slot_count() == 2 );
	CHECK( map.capacity() == 0 );
}

TEMPLATE_LIST_TEST_CASE( "DenseSlotMap Reserve Increases Slots And Capacity", "[slot_map]", test_types )
{
	TestType map;
	map.reserve( 2 );
	check_empty( map );
	CHECK( map.capacity() >= 2 );
	CHECK( map.slot_count() == 2 );
}

TEMPLATE_LIST_TEST_CASE( "DenseSlotMap Insert After Reserve No Reallocation", "[slot_map]", test_types )
{
	TestType map;
	( void )map.reserve( 2 );
	( void )map.insert( "5" );
	( void )map.insert( "5" );
	CHECK( map.capacity() >= 2 );
	CHECK( map.slot_count() == 2 );
}

TEMPLATE_LIST_TEST_CASE( "DenseSlotMap Reserve Slots More Than Max Size Throws Length Error", "[slot_map]", test_types )
{
	TestType map;
	CHECK_THROWS_AS( map.reserve_slots( map.max_size() + 1 ), std::length_error );
}

TEMPLATE_LIST_TEST_CASE( "DenseSlotMap Reserve More Than Max Size Throws Length Error", "[slot_map]", test_types )
{
	TestType map;
	CHECK_THROWS_AS( map.reserve( map.max_size() + 1 ), std::length_error );
}

TEMPLATE_LIST_TEST_CASE( "DenseSlotMap Pop Valid Handle Engaged Optional", "[slot_map]", test_types )
{
	TestType map;
	auto handle = map.insert( "42" );
	auto popped = map.pop( handle );
	CHECK_FALSE( map.is_valid( handle ) );
	CHECK( map.lookup( handle ) == nullptr );
	REQUIRE( popped.has_value() );
	CHECK( *popped == "42" );
}

TEMPLATE_LIST_TEST_CASE( "DenseSlotMap Pop Invalid Handle Empty Optional", "[slot_map]", test_types )
{
	TestType map;
	auto handle = map.insert( "42" );
	map.erase( handle );
	auto popped = map.pop( handle );
	CHECK_FALSE( popped.has_value() );
}

TEMPLATE_LIST_TEST_CASE( "DenseSlotMap Pop Valid Iterator Engaged Optional", "[slot_map]", test_types )
{
	TestType map;
	auto handle = map.insert( "42" );
	auto popped = map.pop( map.begin() );
	CHECK_FALSE( map.is_valid( handle ) );
	CHECK( map.lookup( handle ) == nullptr );
	REQUIRE( popped.has_value() );
	CHECK( *popped == "42" );
}

TEMPLATE_LIST_TEST_CASE( "DenseSlotMap Pop End Iterator Empty Optional", "[slot_map]", test_types )
{
	TestType map;
	auto handle = map.insert( "42" );
	auto popped = map.pop( map.end() );
	CHECK_FALSE( popped.has_value() );
}

TEMPLATE_LIST_TEST_CASE( "DenseSlotMap Clear Destroys Objects", "[slot_map]", test_types )
{
	TestType map;
	auto handles = std::vector{ map.insert( "42" ), map.insert( "16" ), map.insert( "99" ) };
	map.clear();
	check_empty( map );
}

TEMPLATE_LIST_TEST_CASE( "DenseSlotMap Insert After Clear Old Handles Invalidated", "[slot_map]", test_types )
{
	TestType map;
	auto initial_handles = std::vector{ map.insert( "42" ), map.insert( "16" ), map.insert( "99" ) };
	map.clear();
	auto new_handles = std::vector{ map.insert( "1" ), map.insert( "2" ), map.insert( "3" ) };
	for ( const auto handle : initial_handles )
	{
		CHECK_FALSE( map.is_valid( handle ) );
		CHECK( map.lookup( handle ) == nullptr );
	}
	using pointer = typename TestType::const_pointer;
	int val = 1;
	for ( const auto handle : new_handles )
	{
		CHECK( map.is_valid( handle ) );
		const pointer ptr = map.lookup( handle );
		REQUIRE( ptr != nullptr );
		CHECK( *ptr == std::to_string( val ) );
		++val;
	}
}

TEMPLATE_LIST_TEST_CASE( "DenseSlotMap Reset Destroys Objects", "[slot_map]", test_types )
{
	TestType map;
	auto handles = std::vector{ map.insert( "42" ), map.insert( "16" ), map.insert( "99" ) };
	map.reset();
	check_empty( map );
}

TEMPLATE_LIST_TEST_CASE( "DenseSlotMap Member Swap Is Swapped", "[slot_map]", test_types )
{
	TestType map;
	( void )map.insert( "42" );
	TestType map2;
	( void )map2.insert( "99" );
	map.swap( map2 );
	CHECK( map.front() == "99" );
	CHECK( map2.front() == "42" );
}

TEMPLATE_LIST_TEST_CASE( "DenseSlotMap Free Function Swap Is Swapped", "[slot_map]", test_types )
{
	TestType map;
	( void )map.insert( "42" );
	TestType map2;
	( void )map2.insert( "99" );
	using std::swap;
	swap( map, map2 );
	CHECK( map.front() == "99" );
	CHECK( map2.front() == "42" );
}

TEMPLATE_LIST_TEST_CASE( "DenseSlotMap Iterate Expected Values", "[slot_map]", test_types )
{
	TestType map;
	std::vector handles{ map.insert( "42" ), map.insert( "16" ), map.insert( "99" ) };
	constexpr std::array initialRange{ "42", "16", "99" };
	CHECK_THAT( map, UnorderedRangeEquals( initialRange ) );
	map.erase( handles.front() );
	handles.front() = map.insert( "202" );
	constexpr std::array modifiedRange{ "202", "16", "99" };
	CHECK_THAT( map, UnorderedRangeEquals( modifiedRange ) );
}

TEMPLATE_LIST_TEST_CASE( "DenseSlotMap Get Handle For End Iterator Null Handle", "[slot_map]", test_types )
{
	TestType map;
	auto handle = map.get_handle( map.end() );
	CHECK( handle.is_null() );
}

TEMPLATE_LIST_TEST_CASE( "DenseSlotMap Get Handle For Valid Iterator Expected Handle", "[slot_map]", test_types )
{
	TestType map;
	( void )map.insert( "5" );
	( void )map.insert( "11" );
	( void )map.insert( "-20" );
	auto it = map.begin() + 1;
	auto handle = map.get_handle( it );
	CHECK_FALSE( handle.is_null() );
	CHECK( map.is_valid( handle ) );
	using pointer = typename TestType::const_pointer;
	const pointer ptr = map.lookup( handle );
	REQUIRE( ptr != nullptr );
	CHECK( ptr == std::pointer_traits<pointer>::pointer_to( *it ) );
	CHECK( *ptr == *it );
}

TEMPLATE_LIST_TEST_CASE( "DenseSlotMap Erase If Erases Expected Handles", "[slot_map]", test_types )
{
	TestType map;
	( void )map.insert( "32" );
	( void )map.insert( "5" );
	( void )map.insert( "5" );
	( void )map.insert( "11" );
	( void )map.insert( "-20" );
	( void )map.insert( "5" );
	auto count = std::erase_if( map, []( const std::string& value ) { return value == "5"; } );
	CHECK( count == 3 );
	CHECK( map.size() == 3 );
	constexpr std::array expectedValues{ "32", "11", "-20" };
	CHECK_THAT( map, UnorderedRangeEquals( expectedValues ) );
}

TEMPLATE_LIST_TEST_CASE(
	"DenseSlotMap Copy Construct Original Unmodified Copy Identical Values", "[slot_map]", test_types
)
{
	constexpr std::array expectedValues{ "42", "16", "99" };
	TestType map1;
	for ( const auto& value : expectedValues )
	{
		( void )map1.insert( value );
	}
	TestType map2 = map1;
	check_not_empty( map1 );
	check_not_empty( map2 );
	CHECK( map1.size() == map2.size() );
	CHECK_THAT( map1, UnorderedRangeEquals( expectedValues ) );
	CHECK_THAT( map2, UnorderedRangeEquals( expectedValues ) );
}

TEMPLATE_LIST_TEST_CASE( "DenseSlotMap Move Construct Original Empty Move Takes Values", "[slot_map]", test_types )
{
	constexpr std::array expectedValues{ "42", "16", "99" };
	TestType map1;
	for ( const auto& value : expectedValues )
	{
		( void )map1.insert( value );
	}
	TestType map2 = std::move( map1 );
	check_empty( map1 );
	CHECK( map1.slot_count() == 0 );
	CHECK( map1.capacity() == 0 );
	check_not_empty( map2 );
	CHECK( map2.slot_count() == 3 );
	CHECK( map2.capacity() >= 3 );
	CHECK( map2.size() == 3 );
	CHECK_THAT( map2, UnorderedRangeEquals( expectedValues ) );
}

TEMPLATE_LIST_TEST_CASE(
	"DenseSlotMap Copy Assign Original Unmodified Copy Identical Values", "[slot_map]", test_types
)
{
	constexpr std::array expectedValues{ "42", "16", "99" };
	TestType map1;
	for ( const auto& value : expectedValues )
	{
		( void )map1.insert( value );
	}
	TestType map2;
	( void )map2.insert( "1" );
	map2 = map1;
	check_not_empty( map1 );
	check_not_empty( map2 );
	CHECK( map1.size() == map2.size() );
	CHECK_THAT( map1, UnorderedRangeEquals( expectedValues ) );
	CHECK_THAT( map2, UnorderedRangeEquals( expectedValues ) );
}

TEMPLATE_LIST_TEST_CASE( "DenseSlotMap Fuzz Testing Works Correctly", "[slot_map]", test_types )
{
	TestType map;
	std::mt19937_64 rng{ 0 };
	std::uniform_int_distribution<std::size_t> dist{ 0u, 99 };
	std::unordered_set<typename TestType::handle_type> handles;
	for ( std::size_t index = 0; index < 5000; ++index )
	{
		auto random = dist( rng );
		if ( random < 25 && !map.empty() )
		{
			auto handle = *std::next( handles.begin(), random % handles.size() );
			handles.erase( handle );
			map.erase( handle );
		}
		else if ( random < 50 && !map.empty() )
		{
			auto it = map.begin() + ( random % map.size() );
			handles.erase( map.get_handle( it ) );
			map.erase( it );
		}
		else
		{
			handles.insert( map.insert( std::to_string( index ) ) );
		}
	}
}

TEMPLATE_LIST_TEST_CASE(
	"dense_slot_map handle type, hash different handles, different hashes", "[slot_map]", test_types
)
{
	using handle_type = typename TestType::handle_type;
	TestType map;
	const handle_type handle = map.insert( "42" );
	const handle_type handle2 = map.insert( "16" );

	const auto null_handle_hash = std::hash<handle_type>{}( handle_type{} );
	const auto handle1_hash = std::hash<handle_type>{}( handle );
	const auto handle2_hash = std::hash<handle_type>{}( handle2 );

	CHECK( null_handle_hash != handle1_hash );
	CHECK( null_handle_hash != handle2_hash );
	CHECK( handle1_hash != handle2_hash );
}

TEST_CASE( "empty dense_slot_map, clear, does not crash", "[slot_map]" )
{
	mclo::dense_slot_map<int> map;
	map.clear();
	CHECK( map.empty() );
	CHECK( map.slot_count() == 0 );

	const auto h = map.insert( 42 );
	REQUIRE( map.lookup( h ) != nullptr );
	CHECK( *map.lookup( h ) == 42 );
}

TEST_CASE( "dense_slot_map with wrapped generation, stale handle, rejects unoccupied slot", "[slot_map]" )
{
	mclo::dense_slot_map<int, 8, 1> map;
	const auto old = map.insert( 1 );
	map.clear();

	SECTION( "no live entries" )
	{
		map.clear();
		CHECK_FALSE( map.is_valid( old ) );
		CHECK( map.lookup( old ) == nullptr );
	}

	SECTION( "another slot occupies the former data index" )
	{
		const auto reused = map.insert( 2 );
		const auto live = map.insert( 3 );
		map.erase( reused );

		CHECK_FALSE( map.is_valid( old ) );
		CHECK( std::as_const( map ).lookup( old ) == nullptr );
		CHECK_FALSE( map.pop( old ).has_value() );
		map.erase( old );
		REQUIRE( map.lookup( live ) != nullptr );
		CHECK( *map.lookup( live ) == 3 );
	}
}

TEST_CASE( "dense_slot_map with narrow allocator, combined allocation exceeds limit, rejects reserve", "[slot_map]" )
{
	using value_type = std::array<char, 1024>;
	mclo::dense_slot_map<value_type, 32, 8, narrow_allocator<value_type>> map;

	CHECK( map.max_size() < 256 );
	CHECK_THROWS_AS( map.reserve( 256 ), std::length_error );
	CHECK( map.slot_count() == 0 );
}

TEST_CASE( "nonempty dense_slot_map, empty braces select the null handle, keeps live entries", "[slot_map]" )
{
	test_map map;
	const auto handle = map.emplace( "first" );
	( void )map.emplace( "second" );

	map.erase( {} );
	CHECK_FALSE( map.pop( {} ).has_value() );

	REQUIRE( map.size() == 2 );
	CHECK( map.lookup( handle ) == map.data() );
	map.erase( map.cbegin() );
	CHECK( map.pop( map.cbegin() ) == "second" );
}

TEST_CASE(
	"dense_slot_map with potentially throwing pointer_to, lookup and handle pop, allow exceptions", "[slot_map]"
)
{
	fancy_test_map map;
	const auto handle = map.emplace( "value" );

	STATIC_CHECK_FALSE( noexcept( map.lookup( handle ) ) );
	STATIC_CHECK_FALSE( noexcept( std::as_const( map ).lookup( handle ) ) );
	STATIC_CHECK_FALSE( noexcept( map.pop( handle ) ) );
	STATIC_CHECK( noexcept( map.pop( map.begin() ) ) );
}

TEST_CASE( "dense_slot_map with five available slots, geometric growth, limits the data allocation", "[slot_map]" )
{
	tracked_map map;
	map.get_allocator().state->max_slots = 5;
	map.reserve( 4 );

	SECTION( "explicit reserve" )
	{
		map.reserve( 5 );
	}
	SECTION( "automatic growth" )
	{
		for ( int i = 0; i < 5; ++i )
		{
			( void )map.emplace( "value" );
		}
		CHECK_THROWS_AS( map.emplace( "overflow" ), std::length_error );
	}

	CHECK( map.capacity() == 5 );
	CHECK_NOTHROW( map.reserve( map.capacity() ) );
}

TEMPLATE_TEST_CASE(
	"dense_slot_map with a custom destroy hook only, relocation throws, rolls back through the allocator",
	"[slot_map]",
	throwing_relocation<true>,
	throwing_relocation<false>
)
{
	mclo::dense_slot_map<TestType, 32, 8, slot_allocator<TestType>> map;
	const auto state = map.get_allocator().state;
	map.reserve( 2 );
	( void )map.emplace( false );
	( void )map.emplace( true );

	CHECK_THROWS_AS( map.reserve( 4 ), std::runtime_error );

	CHECK( state->destroyed_values == 1 );
	CHECK( map.size() == 2 );
	map.clear();
	CHECK( state->destroyed_values == 3 );
}

TEST_CASE( "dense_slot_map with explicit move-only values, pop, returns engaged optional", "[slot_map]" )
{
	struct element
	{
		explicit element( int i )
			: value( i )
		{
		}
		explicit element( element&& ) noexcept = default;
		element& operator=( element&& ) noexcept = default;
		int value;
	};
	mclo::dense_slot_map<element> map;
	const auto handle = map.emplace( 42 );
	( void )map.emplace( 17 );

	const auto first = map.pop( handle );
	const auto second = map.pop( map.begin() );

	REQUIRE( first.has_value() );
	REQUIRE( second.has_value() );
	CHECK( first->value == 42 );
	CHECK( second->value == 17 );
}

TEST_CASE( "dense_slot_map with POCCA only, copy assignment, commits allocator and handles together", "[slot_map]" )
{
	tracked_map source;
	const auto handle = source.emplace( "source" );
	tracked_map target;
	const auto old = target.emplace( "target" );
	const auto allocator = target.get_allocator();
	const auto state = source.get_allocator().state;
	const int blocks = state->blocks;

	SECTION( "value construction fails" )
	{
		state->fail_value = true;
	}
	SECTION( "slot construction fails after copying values" )
	{
		state->fail_slot = true;
	}

	CHECK_THROWS_AS( target = source, std::runtime_error );
	CHECK( state->blocks == blocks );
	CHECK( state->indices == 1 );
	CHECK( target.get_allocator() == allocator );
	REQUIRE( target.lookup( old ) != nullptr );
	CHECK( *target.lookup( old ) == "target" );

	state->fail_slot = state->fail_value = false;
	target = source;
	CHECK( target.get_allocator() == source.get_allocator() );
	REQUIRE( target.lookup( handle ) != nullptr );
	CHECK( *target.lookup( handle ) == "source" );
}

TEST_CASE( "dense_slot_map with unequal allocators, move construction throws, releases destination", "[slot_map]" )
{
	tracked_map source;
	const auto handle = source.emplace( "source" );
	const tracked_map::allocator_type allocator;
	allocator.state->fail_value = true;

	CHECK_THROWS_AS( tracked_map( std::move( source ), allocator ), std::runtime_error );

	CHECK( allocator.state->blocks == 0 );
	CHECK( allocator.state->indices == 0 );
	REQUIRE( source.lookup( handle ) != nullptr );
	CHECK( *source.lookup( handle ) == "source" );
}

TEST_CASE( "dense_slot_map with a fresh allocator per selection, slot failure, preserves aliased value", "[slot_map]" )
{
	tracked_map original;
	const auto handle = original.emplace( "original" );
	tracked_map copy = original;
	CHECK_FALSE( copy.get_allocator() == original.get_allocator() );

	for ( tracked_map* map : { &original, &copy } )
	{
		const auto capacity = map->capacity();
		const auto data = map->data();
		map->get_allocator().state->fail_slot = true;

		CHECK_THROWS_AS( map->insert( std::move( map->front() ) ), std::runtime_error );

		CHECK( map->capacity() == capacity );
		CHECK( map->data() == data );
		REQUIRE( map->lookup( handle ) != nullptr );
		CHECK( *map->lookup( handle ) == "original" );
	}
}

TEST_CASE( "dense_slot_map with throwing allocator, partial index construction, rolls back changes", "[slot_map]" )
{
	tracked_map map;
	const auto state = map.get_allocator().state;
	const auto first = map.emplace( "first" );
	const auto second = map.emplace( "second" );

	SECTION( "reallocation fails partway through copying indices" )
	{
		state->fail_at_index = 3;
		CHECK_THROWS_AS( map.emplace( "third" ), std::runtime_error );
		CHECK( map.slot_count() == 2 );
	}
	SECTION( "in-place index construction fails before moving an aliased argument" )
	{
		map.reserve( 3 );
		state->fail_at_index = 2;
		CHECK_THROWS_AS( map.insert( std::move( map.front() ) ), std::runtime_error );
	}
	SECTION( "in-place value construction fails after constructing an index" )
	{
		map.reserve( 3 );
		state->fail_value = true;
		CHECK_THROWS_AS( map.emplace( "third" ), std::runtime_error );
	}

	CHECK( state->indices == 2 );
	CHECK( map.size() == 2 );
	REQUIRE( map.lookup( first ) != nullptr );
	REQUIRE( map.lookup( second ) != nullptr );
	CHECK( *map.lookup( first ) == "first" );
	CHECK( *map.lookup( second ) == "second" );
}

TEST_CASE( "dense_slot_map<uint8_t>, grow across capacities, aligns reverse map and preserves values", "[slot_map]" )
{
	mclo::dense_slot_map<std::uint8_t> byte_map;
	std::vector<decltype( byte_map )::handle_type> handles;

	for ( std::uint8_t i = 0; i < 15; ++i )
	{
		handles.push_back( byte_map.insert( i ) );
	}

	for ( std::uint8_t i = 0; i < 15; ++i )
	{
		REQUIRE( byte_map.lookup( handles[ i ] ) != nullptr );
		CHECK( *byte_map.lookup( handles[ i ] ) == i );
	}
}

TEST_CASE( "dense_slot_map with over-aligned fancy storage, grow and reserve, preserves both arrays", "[slot_map]" )
{
	struct alignas( 128 ) element
	{
		explicit element( int i )
			: values{ i }
		{
		}
		element( element&& ) noexcept = default;
		element& operator=( element&& ) noexcept = default;
		std::array<int, 128 / sizeof( int )> values;
	};

	mclo::dense_slot_map<element, 32, 8, fancy_allocator<element>> map;
	const auto first = map.emplace( 17 );
	const auto second = map.emplace( 23 );
	map.reserve( 33 );
	map.erase( first );

	CHECK( reinterpret_cast<std::uintptr_t>( map.data() ) % alignof( element ) == 0 );
	REQUIRE( map.lookup( second ) != nullptr );
	CHECK( std::to_address( map.lookup( second ) ) == map.data() );
	CHECK( map.lookup( second )->values.front() == 23 );
	CHECK( map.get_handle( map.begin() ) == second );
}

TEST_CASE( "dense_slot_map of tracked objects, reserve and move assign, destroys all moved-from objects", "[slot_map]" )
{
	struct tracked
	{
		int* live = nullptr;
		explicit tracked( int& counter ) noexcept
			: live( &counter )
		{
			++( *live );
		}
		tracked( tracked&& other ) noexcept
			: live( other.live )
		{
			if ( live )
			{
				++( *live );
			}
		}
		tracked& operator=( tracked&& ) noexcept = default;
		~tracked()
		{
			if ( live )
			{
				--( *live );
			}
		}
	};

	int live_count = 0;
	{
		mclo::dense_slot_map<tracked> source;
		mclo::dense_slot_map<tracked> destination;
		for ( int i = 0; i < 10; ++i )
		{
			( void )source.emplace( live_count );
		}
		CHECK( live_count == 10 );

		source.reserve( 32 );
		CHECK( live_count == 10 );

		( void )destination.emplace( live_count );
		destination = std::move( source );
		CHECK( live_count == 10 );
	}
	CHECK( live_count == 0 );
}

TEST_CASE( "narrow default-constructed slot_map_handle, is_null, evaluates true at compile time", "[slot_map]" )
{
	static constexpr mclo::slot_map_handle<int, 8, 2> narrow_null{};

	STATIC_CHECK( narrow_null.is_null() );
}

TEST_CASE( "moved-from dense_slot_map, insert, resets free list and stores new element safely", "[slot_map]" )
{
	mclo::dense_slot_map<int> original;
	( void )original.insert( 1 );
	( void )original.insert( 2 );
	( void )original.insert( 3 );
	mclo::dense_slot_map<int> moved_to( std::move( original ) );
	REQUIRE( moved_to.size() == 3 );

	const auto reused_handle = original.insert( 99 );

	REQUIRE( original.lookup( reused_handle ) != nullptr );
	CHECK( *original.lookup( reused_handle ) == 99 );
}

TEST_CASE( "pmr::dense_slot_map, allocator-extended copy and move construct, preserves handle lookup", "[slot_map]" )
{
	std::pmr::monotonic_buffer_resource resource1( 1024 );
	std::pmr::monotonic_buffer_resource resource2( 1024 );
	mclo::pmr::dense_slot_map<int> source( &resource1 );
	const auto handle = source.insert( 123 );

	mclo::pmr::dense_slot_map<int> copied( source, &resource2 );
	mclo::pmr::dense_slot_map<int> moved( std::move( source ), &resource2 );

	REQUIRE( copied.lookup( handle ) != nullptr );
	CHECK( *copied.lookup( handle ) == 123 );
	REQUIRE( moved.lookup( handle ) != nullptr );
	CHECK( *moved.lookup( handle ) == 123 );
}

TEST_CASE(
	"pmr::dense_slot_map with different resources, copy and move assign, transfers values cleanly", "[slot_map]"
)
{
	std::pmr::monotonic_buffer_resource resource1( 1024 );
	std::pmr::monotonic_buffer_resource resource2( 1024 );
	mclo::pmr::dense_slot_map<int> source( &resource2 );
	const auto handle = source.insert( 123 );
	mclo::pmr::dense_slot_map<int> target( &resource1 );

	target = source;
	REQUIRE( target.lookup( handle ) != nullptr );
	CHECK( *target.lookup( handle ) == 123 );

	target = std::move( source );
	REQUIRE( target.lookup( handle ) != nullptr );
	CHECK( *target.lookup( handle ) == 123 );
	CHECK( source.empty() );
}

TEST_CASE(
	"pmr::dense_slot_map of pmr::string, reserve copy and cross-resource move, propagates memory resource to elements",
	"[slot_map]"
)
{
	std::pmr::monotonic_buffer_resource resource1( 4096 );
	std::pmr::monotonic_buffer_resource resource2( 4096 );
	mclo::pmr::dense_slot_map<std::pmr::string> source( &resource1 );
	const auto handle = source.emplace( "a long string that bypasses small string optimization" );

	source.reserve( 16 );
	REQUIRE( source.lookup( handle ) != nullptr );
	CHECK( source.lookup( handle )->get_allocator().resource() == &resource1 );

	mclo::pmr::dense_slot_map<std::pmr::string> copied( source, &resource2 );
	REQUIRE( copied.lookup( handle ) != nullptr );
	CHECK( copied.lookup( handle )->get_allocator().resource() == &resource2 );
	CHECK( *copied.lookup( handle ) == "a long string that bypasses small string optimization" );

	mclo::pmr::dense_slot_map<std::pmr::string> moved( std::move( source ), &resource2 );
	REQUIRE( moved.lookup( handle ) != nullptr );
	CHECK( moved.lookup( handle )->get_allocator().resource() == &resource2 );
	CHECK( *moved.lookup( handle ) == "a long string that bypasses small string optimization" );
}

static_assert( std::same_as<mclo::dense_slot_map<int, 8, 2>::size_type, std::uint8_t> );
static_assert( std::same_as<mclo::dense_slot_map<int, 16, 4>::size_type, std::uint16_t> );

TEST_CASE(
	"dense_slot_map with throwing move-assign, erase throws, preserves invariants and handle validity", "[slot_map]"
)
{
	struct throw_on_move_assign
	{
		int value = 0;
		bool* should_throw = nullptr;

		throw_on_move_assign( const int v, bool& flag ) noexcept
			: value( v )
			, should_throw( &flag )
		{
		}
		throw_on_move_assign( throw_on_move_assign&& other ) noexcept = default;
		throw_on_move_assign& operator=( throw_on_move_assign&& other )
		{
			if ( should_throw && *should_throw )
			{
				throw std::runtime_error( "move assign failed" );
			}
			value = other.value;
			should_throw = other.should_throw;
			return *this;
		}
	};

	static_assert( std::is_nothrow_move_constructible_v<throw_on_move_assign> );
	static_assert( !std::is_nothrow_move_assignable_v<throw_on_move_assign> );
	static_assert( !noexcept( std::declval<mclo::dense_slot_map<throw_on_move_assign>&>().pop(
		mclo::dense_slot_map<throw_on_move_assign>::handle_type{}
	) ) );

	bool should_throw = false;
	mclo::dense_slot_map<throw_on_move_assign> map;
	const auto h1 = map.emplace( 10, should_throw );
	const auto h2 = map.emplace( 20, should_throw );

	should_throw = true;
	CHECK_THROWS_AS( map.erase( h1 ), std::runtime_error );

	CHECK( map.size() == 2 );
	CHECK( map.is_valid( h1 ) );
	CHECK( map.is_valid( h2 ) );
	REQUIRE( map.lookup( h1 ) != nullptr );
	REQUIRE( map.lookup( h2 ) != nullptr );
	CHECK( map.lookup( h1 )->value == 10 );
	CHECK( map.lookup( h2 )->value == 20 );

	should_throw = false;
	map.erase( h1 );
	CHECK( map.size() == 1 );
	CHECK_FALSE( map.is_valid( h1 ) );
	REQUIRE( map.lookup( h2 ) != nullptr );
	CHECK( map.lookup( h2 )->value == 20 );
}

TEST_CASE(
	"dense_slot_map at capacity, insert self-aliased element causing reallocation, preserves original value",
	"[slot_map]"
)
{
	mclo::dense_slot_map<std::string> map;
	const auto h0 = map.emplace( "a long heap-allocated string to catch use-after-free" );

	// Fill to exact capacity so the next insert must reallocate
	while ( map.size() < map.capacity() )
	{
		( void )map.emplace( "filler" );
	}
	REQUIRE( map.size() == map.capacity() );

	const auto h_dup = map.insert( *map.lookup( h0 ) );

	REQUIRE( map.lookup( h0 ) != nullptr );
	REQUIRE( map.lookup( h_dup ) != nullptr );
	CHECK( *map.lookup( h0 ) == "a long heap-allocated string to catch use-after-free" );
	CHECK( *map.lookup( h_dup ) == "a long heap-allocated string to catch use-after-free" );
}

TEST_CASE(
	"pmr::dense_slot_map with failing destination resource, cross-allocator move, leaves source intact", "[slot_map]"
)
{
	class toggle_fail_resource final : public std::pmr::memory_resource
	{
	public:
		bool should_fail = false;

	private:
		void* do_allocate( const std::size_t bytes, const std::size_t alignment ) override
		{
			if ( should_fail )
			{
				throw std::bad_alloc();
			}
			return std::pmr::new_delete_resource()->allocate( bytes, alignment );
		}
		void do_deallocate( void* ptr, const std::size_t bytes, const std::size_t alignment ) override
		{
			std::pmr::new_delete_resource()->deallocate( ptr, bytes, alignment );
		}
		bool do_is_equal( const std::pmr::memory_resource& other ) const noexcept override
		{
			return this == &other;
		}
	};

	std::pmr::monotonic_buffer_resource source_resource( 2048 );
	mclo::pmr::dense_slot_map<int> source( &source_resource );
	const auto h1 = source.insert( 42 );
	const auto h2 = source.insert( 99 );

	toggle_fail_resource dest_resource;
	mclo::pmr::dense_slot_map<int> dest( &dest_resource );
	dest_resource.should_fail = true;

	CHECK_THROWS_AS( ( dest = std::move( source ) ), std::bad_alloc );
	CHECK( dest.empty() );
	CHECK( source.size() == 2 );
	REQUIRE( source.lookup( h1 ) != nullptr );
	REQUIRE( source.lookup( h2 ) != nullptr );
	CHECK( *source.lookup( h1 ) == 42 );
	CHECK( *source.lookup( h2 ) == 99 );

	CHECK_THROWS_AS( ( mclo::pmr::dense_slot_map<int>( std::move( source ), &dest_resource ) ), std::bad_alloc );
	CHECK( source.size() == 2 );
	REQUIRE( source.lookup( h1 ) != nullptr );
	CHECK( *source.lookup( h1 ) == 42 );
}
