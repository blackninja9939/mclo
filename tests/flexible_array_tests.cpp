#include <catch2/catch_test_macros.hpp>

#include "mclo/memory/flexible_array.hpp"
#include "mclo/platform/warnings.hpp"

#include "mclo/allocator/arena_allocator.hpp"
#include "mclo/container/span.hpp"
#include "mclo/platform/warnings.hpp"

#include <array>
#include <forward_list>
#include <ranges>
#include <scoped_allocator>
#include <string>
#include <vector>

namespace
{
	struct counters
	{
		int constructions = 0;
		int destructions = 0;
		int copies = 0;

		static inline counters* current = nullptr;

		counters()
		{
			MCLO_DEBUG_ASSERT( current == nullptr, "Only one counters instance should be active at a time" );
			current = this;
		}

		~counters()
		{
			current = nullptr;
		}

		void reset()
		{
			constructions = 0;
			destructions = 0;
			copies = 0;
		}

		counters( const counters& ) = delete;
		counters& operator=( const counters& ) = delete;
	};

	struct tracked
	{
		int value = 0;

		tracked()
		{
			MCLO_DEBUG_ASSERT( counters::current, "No active counters instance" );
			++counters::current->constructions;
		}

		explicit tracked( const int v )
			: value( v )
		{
			MCLO_DEBUG_ASSERT( counters::current, "No active counters instance" );
			++counters::current->constructions;
		}

		tracked( const tracked& other )
			: value( other.value )
		{
			MCLO_DEBUG_ASSERT( counters::current, "No active counters instance" );
			++counters::current->constructions;
			++counters::current->copies;
		}

		~tracked()
		{
			MCLO_DEBUG_ASSERT( counters::current, "No active counters instance" );
			++counters::current->destructions;
		}
	};

	MCLO_DISABLE_WARNINGS( MCLO_WARNING_ALIGNMENT_PADDING )
	struct alignas( 32 ) over_aligned
	{
		int value = 0;
	};
	MCLO_RESTORE_WARNINGS

	struct throwing_elem
	{
		static inline int live = 0;
		static inline int remaining_before_throw = 0;

		throwing_elem()
		{
			if ( remaining_before_throw == 0 )
			{
				throw std::runtime_error( "boom" );
			}
			--remaining_before_throw;
			++live;
		}
		~throwing_elem()
		{
			--live;
		}
	};

	struct throwing_copy
	{
		static inline int copies_before_throw = 0;
		int value = 0;

		explicit throwing_copy( int v = 0 ) noexcept
			: value( v )
		{
		}
		throwing_copy( const throwing_copy& other )
			: value( other.value )
		{
			if ( copies_before_throw == 0 )
			{
				throw std::runtime_error( "copy failed" );
			}
			--copies_before_throw;
		}
	};

	template <typename T>
	struct counting_destroy_allocator : std::allocator<T>
	{
		using propagate_on_container_copy_assignment = std::true_type;
		using propagate_on_container_move_assignment = std::false_type;
		using is_always_equal = std::false_type;

		int* destroy_count = nullptr;

		explicit counting_destroy_allocator( int& counter ) noexcept
			: destroy_count( &counter )
		{
		}

		counting_destroy_allocator( const counting_destroy_allocator& ) noexcept = default;
		counting_destroy_allocator& operator=( const counting_destroy_allocator& ) noexcept = default;
		counting_destroy_allocator& operator=( counting_destroy_allocator&& )
		{
			throw std::runtime_error( "unexpected allocator move assignment" );
		}

		template <typename U>
		counting_destroy_allocator( const counting_destroy_allocator<U>& other ) noexcept
			: destroy_count( other.destroy_count )
		{
		}

		template <typename U>
		struct rebind
		{
			using other = counting_destroy_allocator<U>;
		};

		template <typename U>
		void destroy( U* ptr ) noexcept
		{
			++( *destroy_count );
			ptr->~U();
		}

		template <typename U>
		bool operator==( const counting_destroy_allocator<U>& other ) const noexcept
		{
			return destroy_count == other.destroy_count;
		}
	};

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

		T* allocate( size_type )
		{
			throw std::bad_alloc();
		}

		void deallocate( T*, size_type ) noexcept
		{
		}
	};

	struct allocator_only
	{
		using allocator_type = std::pmr::polymorphic_allocator<allocator_only>;
		std::pmr::memory_resource* resource;
		int value;

		allocator_only( std::allocator_arg_t, allocator_type alloc, int v = 0 )
			: resource( alloc.resource() )
			, value( v )
		{
		}

		allocator_only( const allocator_only& ) = delete;
		allocator_only( const allocator_only& other, allocator_type alloc )
			: allocator_only( std::allocator_arg, alloc, other.value )
		{
		}
	};

	struct proxy_equality
	{
		struct result
		{
			operator bool() const
			{
				throw std::runtime_error( "conversion failed" );
			}
		};

		result operator==( const proxy_equality& ) const noexcept
		{
			return {};
		}

		bool operator!=( const proxy_equality& other ) const
		{
			return !( *this == other );
		}
	};
}

// Static assertions
static_assert(
	sizeof( mclo::flexible_array<int> ) == sizeof( void* ), "Empty allocator should be optimized via no_unique_address"
);

// Default construction

TEST_CASE( "flexible_array default construction", "[flexible_array]" )
{
	const mclo::flexible_array<int> arr;

	CHECK( arr.size() == 0 );
	CHECK( arr.data() == nullptr );
}

// Size construction

TEST_CASE( "flexible_array size construction", "[flexible_array]" )
{
	const mclo::flexible_array<int> arr( 5 );

	CHECK( arr.size() == 5 );
	REQUIRE( arr.data() != nullptr );
}

TEST_CASE( "flexible_array size zero construction", "[flexible_array]" )
{
	const mclo::flexible_array<int> arr( std::size_t( 0 ) );

	CHECK( arr.size() == 0 );
}

TEST_CASE( "flexible_array construction destroys on scope exit", "[flexible_array]" )
{
	counters c;

	{
		const mclo::flexible_array<tracked> arr( 3 );

		CHECK( c.constructions == 3 );
		CHECK( c.destructions == 0 );
	}

	CHECK( c.destructions == 3 );
}

// Allocator construction

TEST_CASE( "flexible_array allocator construction", "[flexible_array]" )
{
	mclo::memory_arena arena( 1024 );
	mclo::arena_allocator<int> allocator( arena );

	const mclo::flexible_array<int, std::size_t, mclo::arena_allocator<int>> arr( allocator );

	CHECK( arr.size() == 0 );
	CHECK( arr.data() == nullptr );
	CHECK( arr.get_allocator() == arena );
}

TEST_CASE( "flexible_array size and allocator construction", "[flexible_array]" )
{
	mclo::memory_arena arena( 1024 );
	mclo::arena_allocator<int> allocator( arena );

	const mclo::flexible_array<int, std::size_t, mclo::arena_allocator<int>> arr( 5, allocator );

	CHECK( arr.size() == 5 );
	REQUIRE( arr.data() != nullptr );
	CHECK( arr.get_allocator() == arena );
}

// Element access

TEST_CASE( "flexible_array operator[] read and write", "[flexible_array]" )
{
	mclo::flexible_array<int> arr( 3 );
	arr[ 0 ] = 10;
	arr[ 1 ] = 20;
	arr[ 2 ] = 30;

	CHECK( arr[ 0 ] == 10 );
	CHECK( arr[ 1 ] == 20 );
	CHECK( arr[ 2 ] == 30 );
}

TEST_CASE( "flexible_array const operator[]", "[flexible_array]" )
{
	mclo::flexible_array<int> arr( 3 );
	arr[ 0 ] = 42;

	const auto& const_arr = arr;

	CHECK( const_arr[ 0 ] == 42 );
}

// Data pointer

TEST_CASE( "flexible_array data returns mutable pointer", "[flexible_array]" )
{
	mclo::flexible_array<int> arr( 2 );

	int* ptr = arr.data();
	REQUIRE( ptr != nullptr );
	ptr[ 0 ] = 99;

	CHECK( arr[ 0 ] == 99 );
}

TEST_CASE( "flexible_array const data returns const pointer", "[flexible_array]" )
{
	mclo::flexible_array<int> arr( 2 );
	arr[ 0 ] = 55;

	const auto& const_arr = arr;
	const int* ptr = const_arr.data();

	REQUIRE( ptr != nullptr );
	CHECK( ptr[ 0 ] == 55 );
}

// Copy construction

TEST_CASE( "flexible_array copy construction empty", "[flexible_array]" )
{
	const mclo::flexible_array<int> original;

	const mclo::flexible_array<int> copy( original );

	CHECK( copy.size() == 0 );
	CHECK( copy.data() == nullptr );
}

TEST_CASE( "flexible_array copy construction copies elements", "[flexible_array]" )
{
	mclo::flexible_array<int> original( 3 );
	original[ 0 ] = 10;
	original[ 1 ] = 20;
	original[ 2 ] = 30;

	const mclo::flexible_array<int> copy( original );

	REQUIRE( copy.size() == 3 );
	REQUIRE( copy.data() != nullptr );
	CHECK( copy.data() != original.data() );
	CHECK( copy[ 0 ] == 10 );
	CHECK( copy[ 1 ] == 20 );
	CHECK( copy[ 2 ] == 30 );
}

TEST_CASE( "flexible_array copy construction with non trivial type", "[flexible_array]" )
{
	counters c;
	mclo::flexible_array<tracked> original( 2 );
	original[ 0 ].value = 100;
	original[ 1 ].value = 200;
	c.reset();

	const mclo::flexible_array<tracked> copy( original );

	REQUIRE( copy.size() == 2 );
	CHECK( copy[ 0 ].value == 100 );
	CHECK( copy[ 1 ].value == 200 );
	CHECK( c.copies == 2 );
}

// Copy assignment

TEST_CASE( "flexible_array copy assignment replaces contents", "[flexible_array]" )
{
	mclo::flexible_array<int> arr( 2 );
	arr[ 0 ] = 1;
	arr[ 1 ] = 2;
	mclo::flexible_array<int> other( 3 );
	other[ 0 ] = 10;
	other[ 1 ] = 20;
	other[ 2 ] = 30;

	arr = other;

	REQUIRE( arr.size() == 3 );
	CHECK( arr[ 0 ] == 10 );
	CHECK( arr[ 1 ] == 20 );
	CHECK( arr[ 2 ] == 30 );
	CHECK( arr.data() != other.data() );
}

TEST_CASE( "flexible_array copy self assignment is safe", "[flexible_array]" )
{
	mclo::flexible_array<int> arr( 2 );
	arr[ 0 ] = 42;
	arr[ 1 ] = 43;

	MCLO_DISABLE_WARNINGS( MCLO_WARNING_SELF_ASSIGN )
	arr = arr;
	MCLO_RESTORE_WARNINGS

	CHECK( arr.size() == 2 );
	CHECK( arr[ 0 ] == 42 );
	CHECK( arr[ 1 ] == 43 );
}

TEST_CASE( "flexible_array copy assignment destroys old elements", "[flexible_array]" )
{
	counters c;
	mclo::flexible_array<tracked> arr( 3 );
	mclo::flexible_array<tracked> other( 1 );
	c.reset();

	arr = other;

	CHECK( c.destructions == 3 );
	CHECK( c.copies == 1 );
}

// Move construction

TEST_CASE( "flexible_array move construction transfers ownership", "[flexible_array]" )
{
	mclo::flexible_array<int> original( 3 );
	original[ 0 ] = 10;
	original[ 1 ] = 20;
	original[ 2 ] = 30;
	const int* original_data = original.data();

	mclo::flexible_array<int> moved( std::move( original ) );

	CHECK( moved.size() == 3 );
	CHECK( moved.data() == original_data );
	CHECK( moved[ 0 ] == 10 );
	CHECK( moved[ 1 ] == 20 );
	CHECK( moved[ 2 ] == 30 );
	CHECK( original.size() == 0 );
	CHECK( original.data() == nullptr );
}

TEST_CASE( "flexible_array move construction does not copy elements", "[flexible_array]" )
{
	counters c;
	mclo::flexible_array<tracked> original( 3 );
	c.reset();

	mclo::flexible_array<tracked> moved( std::move( original ) );

	CHECK( c.constructions == 0 );
	CHECK( c.copies == 0 );
}

// Move assignment

TEST_CASE( "flexible_array move assignment transfers ownership", "[flexible_array]" )
{
	mclo::flexible_array<int> arr( 2 );
	arr[ 0 ] = 1;
	mclo::flexible_array<int> other( 3 );
	other[ 0 ] = 10;
	other[ 1 ] = 20;
	other[ 2 ] = 30;
	const int* other_data = other.data();

	arr = std::move( other );

	CHECK( arr.size() == 3 );
	CHECK( arr.data() == other_data );
	CHECK( arr[ 0 ] == 10 );
	CHECK( arr[ 1 ] == 20 );
	CHECK( arr[ 2 ] == 30 );
	CHECK( other.size() == 0 );
	CHECK( other.data() == nullptr );
}

TEST_CASE( "flexible_array move assignment destroys old elements", "[flexible_array]" )
{
	counters c;
	mclo::flexible_array<tracked> arr( 3 );
	mclo::flexible_array<tracked> other( 1 );
	c.reset();

	arr = std::move( other );

	CHECK( c.destructions == 3 );
	CHECK( c.copies == 0 );
}

TEST_CASE( "flexible_array move self assignment is safe", "[flexible_array]" )
{
	mclo::flexible_array<int> arr( 2 );
	arr[ 0 ] = 42;

	MCLO_DISABLE_WARNINGS( MCLO_WARNING_SELF_MOVE )
	arr = std::move( arr );
	MCLO_RESTORE_WARNINGS

	CHECK( arr.size() == 2 );
	CHECK( arr[ 0 ] == 42 );
}

// Swap

TEST_CASE( "flexible_array member swap", "[flexible_array]" )
{
	mclo::flexible_array<int> a( 2 );
	a[ 0 ] = 1;
	a[ 1 ] = 2;
	mclo::flexible_array<int> b( 3 );
	b[ 0 ] = 10;
	b[ 1 ] = 20;
	b[ 2 ] = 30;
	const int* a_data = a.data();
	const int* b_data = b.data();

	a.swap( b );

	CHECK( a.size() == 3 );
	CHECK( a.data() == b_data );
	CHECK( a[ 0 ] == 10 );
	CHECK( b.size() == 2 );
	CHECK( b.data() == a_data );
	CHECK( b[ 0 ] == 1 );
}

TEST_CASE( "flexible_array ADL swap", "[flexible_array]" )
{
	mclo::flexible_array<int> a( 2 );
	a[ 0 ] = 1;
	mclo::flexible_array<int> b( 3 );
	b[ 0 ] = 10;

	using std::swap;
	swap( a, b );

	CHECK( a.size() == 3 );
	CHECK( a[ 0 ] == 10 );
	CHECK( b.size() == 2 );
	CHECK( b[ 0 ] == 1 );
}

TEST_CASE( "flexible_array self swap is safe", "[flexible_array]" )
{
	mclo::flexible_array<int> arr( 2 );
	arr[ 0 ] = 42;

	arr.swap( arr );

	CHECK( arr.size() == 2 );
	CHECK( arr[ 0 ] == 42 );
}

TEST_CASE( "flexible_array swap with empty", "[flexible_array]" )
{
	mclo::flexible_array<int> a( 3 );
	a[ 0 ] = 10;
	mclo::flexible_array<int> b;

	a.swap( b );

	CHECK( a.size() == 0 );
	CHECK( a.data() == nullptr );
	CHECK( b.size() == 3 );
	CHECK( b[ 0 ] == 10 );
}

// Alignment

TEST_CASE( "flexible_array over aligned type data is aligned", "[flexible_array]" )
{
	const mclo::flexible_array<over_aligned> arr( 4 );

	REQUIRE( arr.data() != nullptr );
	CHECK( reinterpret_cast<std::uintptr_t>( arr.data() ) % alignof( over_aligned ) == 0 );
}

TEST_CASE( "flexible_array char type with size_t header is aligned", "[flexible_array]" )
{
	const mclo::flexible_array<char> arr( 15 );

	REQUIRE( arr.data() != nullptr );
	CHECK( arr.size() == 15 );
}

// Custom size type

TEST_CASE( "flexible_array with uint16_t size type", "[flexible_array]" )
{
	mclo::flexible_array<int, std::uint16_t> arr( std::uint16_t( 5 ) );

	CHECK( arr.size() == 5 );
	arr[ 0 ] = 42;
	CHECK( arr[ 0 ] == 42 );
}

TEST_CASE(
	"flexible_array with a narrow allocator, excessive buffer count, rejects before allocation", "[flexible_array]"
)
{
	using array = mclo::flexible_array<std::uint64_t, std::size_t, narrow_allocator<std::uint64_t>>;

	CHECK_THROWS_AS( array( 65536 ), std::bad_array_new_length );
}

TEST_CASE( "flexible_array with oversized range, construct, rejects before narrowing", "[flexible_array]" )
{
	auto values = std::views::iota( std::uint64_t{ 0 } );
	using difference = std::ranges::range_difference_t<decltype( values )>;

	CHECK_THROWS_AS(
		( mclo::flexible_array<std::uint64_t, std::uint8_t>( values.begin(), values.begin() + 257 ) ),
		std::bad_array_new_length
	);

	if constexpr ( std::numeric_limits<difference>::digits > std::numeric_limits<std::size_t>::digits )
	{
		const auto count = static_cast<difference>( std::numeric_limits<std::size_t>::max() ) + 2;
		const std::counted_iterator first( values.begin(), count );
		CHECK_THROWS_AS(
			mclo::flexible_array<std::uint64_t>( first, std::default_sentinel ), std::bad_array_new_length
		);
	}
}

// Non-trivial types

TEST_CASE( "flexible_array with std::string", "[flexible_array]" )
{
	mclo::flexible_array<std::string> arr( 3 );
	arr[ 0 ] = "hello";
	arr[ 1 ] = "world";
	arr[ 2 ] = "test";

	CHECK( arr[ 0 ] == "hello" );
	CHECK( arr[ 1 ] == "world" );
	CHECK( arr[ 2 ] == "test" );
}

TEST_CASE( "flexible_array string copy construction deep copies", "[flexible_array]" )
{
	mclo::flexible_array<std::string> original( 2 );
	original[ 0 ] = "hello";
	original[ 1 ] = "world";

	mclo::flexible_array<std::string> copy( original );

	REQUIRE( copy.size() == 2 );
	CHECK( copy[ 0 ] == "hello" );
	CHECK( copy[ 1 ] == "world" );
	original[ 0 ] = "modified";
	CHECK( copy[ 0 ] == "hello" );
}

// Iterator pair construction

TEST_CASE( "flexible_array iterator pair construction from array", "[flexible_array]" )
{
	const std::array<int, 4> source = { 10, 20, 30, 40 };

	const mclo::flexible_array<int> arr( source.begin(), source.end() );

	REQUIRE( arr.size() == 4 );
	CHECK( arr[ 0 ] == 10 );
	CHECK( arr[ 1 ] == 20 );
	CHECK( arr[ 2 ] == 30 );
	CHECK( arr[ 3 ] == 40 );
}

TEST_CASE( "flexible_array iterator pair construction from vector", "[flexible_array]" )
{
	const std::vector<std::string> source = { "hello", "world", "test" };

	const mclo::flexible_array<std::string> arr( source.begin(), source.end() );

	REQUIRE( arr.size() == 3 );
	CHECK( arr[ 0 ] == "hello" );
	CHECK( arr[ 1 ] == "world" );
	CHECK( arr[ 2 ] == "test" );
}

TEST_CASE( "flexible_array iterator pair empty range", "[flexible_array]" )
{
	const std::vector<int> source;

	const mclo::flexible_array<int> arr( source.begin(), source.end() );

	CHECK( arr.size() == 0 );
	CHECK( arr.data() == nullptr );
}

TEST_CASE( "flexible_array iterator pair with allocator", "[flexible_array]" )
{
	mclo::memory_arena arena( 4096 );
	mclo::arena_allocator<int> allocator( arena );
	const std::array<int, 3> source = { 1, 2, 3 };

	const mclo::flexible_array<int, std::size_t, mclo::arena_allocator<int>> arr(
		source.begin(), source.end(), allocator
	);

	REQUIRE( arr.size() == 3 );
	CHECK( arr[ 0 ] == 1 );
	CHECK( arr[ 1 ] == 2 );
	CHECK( arr[ 2 ] == 3 );
	CHECK( arr.get_allocator() == arena );
}

TEST_CASE( "flexible_array iterator pair from forward_list", "[flexible_array]" )
{
	const std::forward_list<int> source = { 5, 10, 15 };

	const mclo::flexible_array<int> arr( source.begin(), source.end() );

	REQUIRE( arr.size() == 3 );
	CHECK( arr[ 0 ] == 5 );
	CHECK( arr[ 1 ] == 10 );
	CHECK( arr[ 2 ] == 15 );
}

TEST_CASE( "flexible_array iterator pair constructs elements", "[flexible_array]" )
{
	counters c;
	mclo::flexible_array<tracked> source( 3 );
	source[ 0 ].value = 10;
	source[ 1 ].value = 20;
	source[ 2 ].value = 30;
	c.reset();

	const mclo::flexible_array<tracked> arr( source.data(), source.data() + source.size() );

	REQUIRE( arr.size() == 3 );
	CHECK( arr[ 0 ].value == 10 );
	CHECK( arr[ 1 ].value == 20 );
	CHECK( arr[ 2 ].value == 30 );
	CHECK( c.copies == 3 );
}

// Range construction

TEST_CASE( "flexible_array range construction from vector", "[flexible_array]" )
{
	const std::vector<int> source = { 1, 2, 3, 4, 5 };

	const mclo::flexible_array<int> arr( source );

	REQUIRE( arr.size() == 5 );
	CHECK( arr[ 0 ] == 1 );
	CHECK( arr[ 1 ] == 2 );
	CHECK( arr[ 2 ] == 3 );
	CHECK( arr[ 3 ] == 4 );
	CHECK( arr[ 4 ] == 5 );
}

TEST_CASE( "flexible_array range construction from array", "[flexible_array]" )
{
	const std::array<int, 3> source = { 10, 20, 30 };

	const mclo::flexible_array<int> arr( source );

	REQUIRE( arr.size() == 3 );
	CHECK( arr[ 0 ] == 10 );
	CHECK( arr[ 1 ] == 20 );
	CHECK( arr[ 2 ] == 30 );
}

TEST_CASE( "flexible_array range construction from span", "[flexible_array]" )
{
	const int raw[] = { 7, 8, 9 };
	const mclo::span<const int> source( raw );

	const mclo::flexible_array<int> arr( source );

	REQUIRE( arr.size() == 3 );
	CHECK( arr[ 0 ] == 7 );
	CHECK( arr[ 1 ] == 8 );
	CHECK( arr[ 2 ] == 9 );
}

TEST_CASE( "flexible_array range construction empty range", "[flexible_array]" )
{
	const std::vector<int> source;

	const mclo::flexible_array<int> arr( source );

	CHECK( arr.size() == 0 );
	CHECK( arr.data() == nullptr );
}

TEST_CASE( "flexible_array range construction with allocator", "[flexible_array]" )
{
	mclo::memory_arena arena( 4096 );
	mclo::arena_allocator<int> allocator( arena );
	const std::vector<int> source = { 1, 2, 3 };

	const mclo::flexible_array<int, std::size_t, mclo::arena_allocator<int>> arr( source, allocator );

	REQUIRE( arr.size() == 3 );
	CHECK( arr[ 0 ] == 1 );
	CHECK( arr[ 1 ] == 2 );
	CHECK( arr[ 2 ] == 3 );
	CHECK( arr.get_allocator() == arena );
}

TEST_CASE( "flexible_array range construction from forward_list", "[flexible_array]" )
{
	const std::forward_list<int> source = { 100, 200 };

	const mclo::flexible_array<int> arr( source );

	REQUIRE( arr.size() == 2 );
	CHECK( arr[ 0 ] == 100 );
	CHECK( arr[ 1 ] == 200 );
}

// Custom allocator

TEST_CASE( "flexible_array with arena allocator", "[flexible_array]" )
{
	mclo::memory_arena arena( 4096 );
	mclo::arena_allocator<int> allocator( arena );

	mclo::flexible_array<int, std::size_t, mclo::arena_allocator<int>> arr( 5, allocator );
	arr[ 0 ] = 42;

	CHECK( arr.size() == 5 );
	CHECK( arr[ 0 ] == 42 );
	CHECK( arr.get_allocator() == arena );
}

TEST_CASE( "flexible_array copy with arena allocator uses select_on_copy", "[flexible_array]" )
{
	mclo::memory_arena arena( 4096 );
	mclo::arena_allocator<int> allocator( arena );
	mclo::flexible_array<int, std::size_t, mclo::arena_allocator<int>> original( 3, allocator );
	original[ 0 ] = 10;

	const auto copy( original );

	REQUIRE( copy.size() == 3 );
	CHECK( copy[ 0 ] == 10 );
	CHECK( copy.get_allocator() == arena );
}

TEST_CASE( "flexible_array move with arena allocator transfers allocator", "[flexible_array]" )
{
	mclo::memory_arena arena( 4096 );
	mclo::arena_allocator<int> allocator( arena );
	mclo::flexible_array<int, std::size_t, mclo::arena_allocator<int>> original( 3, allocator );
	original[ 0 ] = 10;
	const int* original_data = original.data();

	auto moved( std::move( original ) );

	CHECK( moved.size() == 3 );
	CHECK( moved.data() == original_data );
	CHECK( moved[ 0 ] == 10 );
	CHECK( moved.get_allocator() == arena );
	CHECK( original.size() == 0 );
}

// Destructor

TEST_CASE( "flexible_array destructor destroys all elements", "[flexible_array]" )
{
	counters c;

	{
		mclo::flexible_array<tracked> arr( 5 );
	}

	CHECK( c.constructions == 5 );
	CHECK( c.destructions == 5 );
}

TEST_CASE( "flexible_array destructor on empty is safe", "[flexible_array]" )
{
	{
		const mclo::flexible_array<int> arr;
	}
	// No crash = success
}

TEST_CASE( "flexible_array destructor on moved from is safe", "[flexible_array]" )
{
	mclo::flexible_array<int> arr( 3 );
	auto moved = std::move( arr );

	// arr destructor runs on moved-from state, should not crash
}

TEST_CASE(
	"flexible_array with throwing element constructor, construct, destroys partial elements without leaking",
	"[flexible_array]"
)
{
	throwing_elem::live = 0;
	throwing_elem::remaining_before_throw = 2;

	CHECK_THROWS_AS( ( mclo::flexible_array<throwing_elem>( 5 ) ), std::runtime_error );
	CHECK( throwing_elem::live == 0 );
}

TEST_CASE(
	"flexible_array, throwing copy assignment, preserves original elements (strong guarantee)", "[flexible_array]"
)
{
	mclo::flexible_array<throwing_copy> target( 2 );
	target[ 0 ].value = 10;
	target[ 1 ].value = 20;
	mclo::flexible_array<throwing_copy> source( 3 );
	source[ 0 ].value = 1;
	source[ 1 ].value = 2;
	source[ 2 ].value = 3;
	throwing_copy::copies_before_throw = 1;

	CHECK_THROWS_AS( target = source, std::runtime_error );
	REQUIRE( target.size() == 2 );
	CHECK( target[ 0 ].value == 10 );
	CHECK( target[ 1 ].value == 20 );
}

TEST_CASE(
	"pmr::flexible_array with unequal resources, move construct and move assign, element-wise moves cleanly",
	"[flexible_array]"
)
{
	std::pmr::monotonic_buffer_resource resource1( 1024 );
	std::pmr::monotonic_buffer_resource resource2( 1024 );
	mclo::pmr::flexible_array<int> source( { 10, 20, 30 }, &resource1 );

	mclo::pmr::flexible_array<int> moved_ctor( std::move( source ), &resource2 );

	CHECK( source.empty() );
	REQUIRE( moved_ctor.size() == 3 );
	CHECK( moved_ctor[ 0 ] == 10 );
	CHECK( moved_ctor[ 2 ] == 30 );

	mclo::pmr::flexible_array<int> moved_assign( &resource1 );
	moved_assign = std::move( moved_ctor );

	CHECK( moved_ctor.empty() );
	REQUIRE( moved_assign.size() == 3 );
	CHECK( moved_assign[ 1 ] == 20 );
}

TEST_CASE(
	"flexible_array, initializer_list and fill ctors plus container accessors and comparisons, work as expected",
	"[flexible_array]"
)
{
	const mclo::flexible_array<int> from_init{ 1, 2, 3 };
	const mclo::flexible_array<int> from_fill( 3, 2 );

	CHECK_FALSE( from_init.empty() );
	CHECK( from_init.front() == 1 );
	CHECK( from_init.back() == 3 );
	CHECK( from_init.at( 1 ) == 2 );
	CHECK_THROWS_AS( ( void )from_init.at( 3 ), std::out_of_range );
	CHECK( std::distance( from_init.begin(), from_init.end() ) == 3 );
	CHECK( *from_init.rbegin() == 3 );
	CHECK( from_init == mclo::flexible_array<int>{ 1, 2, 3 } );
	CHECK( from_init < from_fill );
}

TEST_CASE(
	"flexible_array with custom destroy allocator and trivial T, destroy, still invokes allocator destroy",
	"[flexible_array]"
)
{
	static_assert( mclo::detail::allocator_can_skip_destroy<std::allocator<int>, int> );
	static_assert( mclo::detail::allocator_can_skip_destroy<std::pmr::polymorphic_allocator<int>, int> );
	static_assert( !mclo::detail::allocator_can_skip_destroy<counting_destroy_allocator<int>, int> );

	int destroy_calls = 0;
	{
		const counting_destroy_allocator<int> alloc( destroy_calls );
		const mclo::flexible_array<int, std::size_t, counting_destroy_allocator<int>> arr( 4, alloc );
		CHECK( destroy_calls == 0 );
	}

	CHECK( destroy_calls == 4 );
}

TEST_CASE( "flexible_array with custom destroy, construction throws, rolls back through allocator", "[flexible_array]" )
{
	using allocator = counting_destroy_allocator<throwing_elem>;
	int destroyed = 0;
	throwing_elem::remaining_before_throw = 2;

	CHECK_THROWS_AS(
		( mclo::flexible_array<throwing_elem, std::size_t, allocator>( 3, allocator( destroyed ) ) ), std::runtime_error
	);

	CHECK( destroyed == 2 );
	CHECK( throwing_elem::live == 0 );
}

TEST_CASE( "flexible_array with copy propagation, copy assign, does not move assign allocator", "[flexible_array]" )
{
	using allocator = counting_destroy_allocator<int>;
	using array = mclo::flexible_array<int, std::size_t, allocator>;
	int source_destroyed = 0;
	int target_destroyed = 0;
	const array source( 2, 42, allocator( source_destroyed ) );
	array target( 1, allocator( target_destroyed ) );

	target = source;

	CHECK( target == source );
	CHECK( target.get_allocator().destroy_count == &source_destroyed );
	CHECK( target_destroyed == 1 );
}

TEST_CASE( "flexible_array owning another array, move assign from child, keeps child allocation", "[flexible_array]" )
{
	struct node
	{
		std::unique_ptr<mclo::flexible_array<node>> children;
	};
	mclo::flexible_array<node> parent( 1 );
	parent.front().children = std::make_unique<mclo::flexible_array<node>>( 2 );
	const auto* data = parent.front().children->data();

	parent = std::move( *parent.front().children );

	CHECK( parent.data() == data );
	CHECK( parent.size() == 2 );
}

TEST_CASE( "flexible_array with throwing equality conversion, compare, propagates exception", "[flexible_array]" )
{
	const mclo::flexible_array<proxy_equality> a( 1 ), b( 1 );

	STATIC_CHECK_FALSE( noexcept( a == b ) );
	CHECK_THROWS_AS( ( void )( a == b ), std::runtime_error );
}

TEST_CASE(
	"flexible_array with allocator-only elements, construct and copy, passes destination allocator", "[flexible_array]"
)
{
	std::pmr::monotonic_buffer_resource first, second;
	const std::array values{ 12, 34 };
	using array = mclo::pmr::flexible_array<allocator_only>;
	const array source( values, &first );
	array target( 1, &second );

	CHECK( target.front().resource == &second );
	const array copy( source, &second );
	CHECK( copy.back().value == 34 );
	CHECK( copy.back().resource == &second );
	target = source;
	CHECK( target.front().value == 12 );
	CHECK( target.front().resource == &second );

	using scoped = std::scoped_allocator_adaptor<std::allocator<allocator_only>, allocator_only::allocator_type>;
	const scoped alloc( std::allocator<allocator_only>{}, &first );
	const mclo::flexible_array<allocator_only, std::size_t, scoped> filled( 2, copy.front(), alloc );
	CHECK( filled.back().resource == &first );
	CHECK( filled.back().value == 12 );

	const mclo::pmr::flexible_array<std::pair<allocator_only, int>> pairs( 1, &second );
	CHECK( pairs.front().first.resource == &second );
}

static_assert( !std::is_copy_constructible_v<mclo::flexible_array<std::unique_ptr<int>>> );
static_assert( !std::is_copy_constructible_v<mclo::pmr::flexible_array<std::unique_ptr<int>>> );
static_assert( !std::is_copy_assignable_v<mclo::flexible_array<std::unique_ptr<int>>> );
static_assert( std::is_move_constructible_v<mclo::flexible_array<std::unique_ptr<int>>> );
static_assert( std::same_as<decltype( mclo::flexible_array<int, std::uint16_t>::max_size() ), std::uint16_t> );
