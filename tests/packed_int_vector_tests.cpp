#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include "mclo/container/packed_int_vector.hpp"
#include "mclo/container/small_vector.hpp"
#include "mclo/meta/type_list.hpp"

#include <memory_resource>

namespace
{
	using pmr_vector = mclo::packed_int_vector<5, unsigned, std::pmr::vector<unsigned>>;
	static_assert( std::same_as<pmr_vector::allocator_type, std::pmr::polymorphic_allocator<pmr_vector::value_type>> );
	static_assert(
		std::same_as<decltype( std::declval<const pmr_vector&>().get_allocator() ), pmr_vector::allocator_type>
	);
	static_assert( std::uses_allocator_v<pmr_vector, std::pmr::polymorphic_allocator<pmr_vector>> );
	static_assert(
		std::is_nothrow_swappable_v<pmr_vector> == std::is_nothrow_swappable_v<pmr_vector::underlying_container>
	);
	static_assert( std::is_nothrow_swappable_v<mclo::packed_int_vector<32>> );

	template <typename T>
	void accept_vector( T );

	template <typename T>
	concept implicit_size_allocator = requires( typename T::size_type size, typename T::allocator_type alloc ) {
		accept_vector<T>( { size, alloc } );
	};

	static_assert( !implicit_size_allocator<pmr_vector> );

	template <typename T>
	struct nonzero_allocator : std::allocator<T>
	{
		using propagate_on_container_swap = std::true_type;
		using propagate_on_container_move_assignment = std::true_type;
		using is_always_equal = std::false_type;

		int id;

		explicit nonzero_allocator( const int id = 0 ) noexcept
			: id( id )
		{
		}

		template <typename U>
		nonzero_allocator( const nonzero_allocator<U>& other ) noexcept
			: id( other.id )
		{
		}

		bool operator==( const nonzero_allocator& other ) const noexcept
		{
			return id == other.id;
		}

		void construct( unsigned* ptr )
		{
			std::construct_at( ptr, 42u );
		}
	};

	struct narrow_storage : std::vector<std::uint8_t>
	{
		using size_type = std::uint8_t;

		size_type max_size() const noexcept
		{
			return 255;
		}

		size_type size() const noexcept
		{
			return static_cast<size_type>( std::vector<std::uint8_t>::size() );
		}
	};

	template <typename ContainerType>
	struct test_wrapper
	{
		using vec_type = ContainerType;
		using value_type = typename ContainerType::value_type;
		static constexpr std::size_t bit_width = ContainerType::bit_width;
	};

	// clang-format off
	using test_types = mclo::meta::type_list<
		// Different bit widths with default std::vector<std::size_t>
		test_wrapper<mclo::packed_int_vector<1>>,
		test_wrapper<mclo::packed_int_vector<3>>,
		test_wrapper<mclo::packed_int_vector<7>>,
		test_wrapper<mclo::packed_int_vector<8>>,
		test_wrapper<mclo::packed_int_vector<13>>,
		// Different underlying types
		test_wrapper<mclo::packed_int_vector<7, std::uint8_t>>,
		test_wrapper<mclo::packed_int_vector<7, std::uint16_t>>,
		test_wrapper<mclo::packed_int_vector<7, std::uint32_t>>,
		test_wrapper<mclo::packed_int_vector<7, std::uint64_t>>,
		// BitWidth == bits_per_underlying (no packing)
		test_wrapper<mclo::packed_int_vector<8, std::uint8_t>>,
		test_wrapper<mclo::packed_int_vector<32, std::uint32_t>>,
		// small_vector as underlying container
		test_wrapper<mclo::packed_int_vector<7, std::uint32_t, mclo::small_vector<std::uint32_t, 8>>>,
		test_wrapper<mclo::packed_int_vector<3, std::uint64_t, mclo::small_vector<std::uint64_t, 4>>>
	>;
	// clang-format on
}

TEST_CASE( "packed_int_vector max_value is correct for specific configurations", "[packed_int_vector]" )
{
	// 7-bit max = 0b1111111 = 127
	static_assert( mclo::packed_int_vector<7, std::uint8_t>::max_value == 0b1111111 );
	static_assert( mclo::packed_int_vector<7, std::size_t>::max_value == 0b1111111 );
	static_assert(
		mclo::packed_int_vector<7, std::size_t, mclo::small_vector<std::size_t, 4>>::max_value == 0b1111111
	);

	// 18-bit max = 0x3FFFF = 262143
	static_assert( mclo::packed_int_vector<18, std::uint32_t>::max_value == 0x3FFFF );
	static_assert( mclo::packed_int_vector<18, std::size_t>::max_value == 0x3FFFF );
	static_assert( mclo::packed_int_vector<18, std::size_t, mclo::small_vector<std::size_t, 4>>::max_value == 0x3FFFF );
}

TEMPLATE_LIST_TEST_CASE(
	"packed_int_vector constructed with size, has correct size", "[packed_int_vector]", test_types
)
{
	using vec_type = typename TestType::vec_type;

	vec_type vec( 100 );

	CHECK( vec.size() == 100 );
	CHECK( vec.capacity() >= 100 );
}

TEMPLATE_LIST_TEST_CASE( "packed_int_vector default initialized, get returns zero", "[packed_int_vector]", test_types )
{
	using vec_type = typename TestType::vec_type;

	vec_type vec( 16 );

	for ( std::size_t i = 0; i < 16; ++i )
	{
		CHECK( vec.get( static_cast<typename vec_type::size_type>( i ) ) == 0 );
	}
}

TEMPLATE_LIST_TEST_CASE( "packed_int_vector, set then get, round trips", "[packed_int_vector]", test_types )
{
	using vec_type = typename TestType::vec_type;
	using value_type = typename TestType::value_type;
	constexpr auto max_val = vec_type::max_value;

	vec_type vec( 32 );

	SECTION( "set first element" )
	{
		vec.set( 0, static_cast<value_type>( 1 ) );

		CHECK( vec.get( 0 ) == 1 );
	}

	SECTION( "set last element" )
	{
		vec.set( 31, max_val );

		CHECK( vec.get( 31 ) == max_val );
	}

	SECTION( "set other element" )
	{
		vec.set( 5, max_val );

		CHECK( vec.get( 5 ) == max_val );
	}

	SECTION( "set multiple elements independently" )
	{
		const auto val1 = static_cast<value_type>( max_val > 1 ? 2 : 0 );
		vec.set( 0, static_cast<value_type>( 1 ) );
		vec.set( 1, val1 );
		vec.set( 2, max_val );

		CHECK( vec.get( 0 ) == 1 );
		CHECK( vec.get( 1 ) == val1 );
		CHECK( vec.get( 2 ) == max_val );
	}
}

TEMPLATE_LIST_TEST_CASE(
	"packed_int_vector, set called twice, overwrites previous value", "[packed_int_vector]", test_types
)
{
	using vec_type = typename TestType::vec_type;
	using value_type = typename TestType::value_type;
	constexpr auto max_val = vec_type::max_value;

	vec_type vec( 8 );

	vec.set( 3, max_val );
	CHECK( vec.get( 3 ) == max_val );

	vec.set( 3, static_cast<value_type>( 0 ) );
	CHECK( vec.get( 3 ) == 0 );

	vec.set( 3, static_cast<value_type>( 1 ) );
	CHECK( vec.get( 3 ) == 1 );
}

TEMPLATE_LIST_TEST_CASE(
	"packed_int_vector, set one element, does not affect neighbors", "[packed_int_vector]", test_types
)
{
	using vec_type = typename TestType::vec_type;
	constexpr auto max_val = vec_type::max_value;

	vec_type vec( 16 );

	vec.set( 7, max_val );

	CHECK( vec.get( 6 ) == 0 );
	CHECK( vec.get( 7 ) == max_val );
	CHECK( vec.get( 8 ) == 0 );
}

TEMPLATE_LIST_TEST_CASE(
	"packed_int_vector, set ascending pattern, get returns correct values", "[packed_int_vector]", test_types
)
{
	using vec_type = typename TestType::vec_type;
	using value_type = typename TestType::value_type;
	constexpr auto max_val = vec_type::max_value;
	constexpr std::size_t count = 64;

	vec_type vec( static_cast<typename vec_type::size_type>( count ) );

	for ( std::size_t i = 0; i < count; ++i )
	{
		vec.set(
			static_cast<typename vec_type::size_type>( i ),
			static_cast<value_type>( i % ( static_cast<std::size_t>( max_val ) + 1 ) )
		);
	}

	for ( std::size_t i = 0; i < count; ++i )
	{
		CHECK(
			vec.get( static_cast<typename vec_type::size_type>( i ) )
			== static_cast<value_type>( i % ( static_cast<std::size_t>( max_val ) + 1 ) )
		);
	}
}

TEMPLATE_LIST_TEST_CASE( "packed_int_vector constructed, max_size is positive", "[packed_int_vector]", test_types )
{
	using vec_type = typename TestType::vec_type;

	vec_type vec( 1 );

	CHECK( vec.max_size() > 0 );
}

TEMPLATE_LIST_TEST_CASE( "packed_int_vector, copy constructor", "[packed_int_vector]", test_types )
{
	using vec_type = typename TestType::vec_type;
	constexpr auto max_val = vec_type::max_value;

	vec_type original( 8 );
	original.set( 0, max_val );
	original.set( 4, max_val );

	vec_type copy( original );

	CHECK( copy.size() == 8 );
	CHECK( copy.get( 0 ) == max_val );
	CHECK( copy.get( 4 ) == max_val );
	CHECK( copy.get( 1 ) == 0 );
}

TEMPLATE_LIST_TEST_CASE( "packed_int_vector, copy assignment", "[packed_int_vector]", test_types )
{
	using vec_type = typename TestType::vec_type;
	constexpr auto max_val = vec_type::max_value;

	vec_type original( 8 );
	original.set( 2, max_val );

	vec_type other( 4 );
	other = original;

	CHECK( other.size() == 8 );
	CHECK( other.get( 2 ) == max_val );
}

TEMPLATE_LIST_TEST_CASE( "packed_int_vector, move constructor", "[packed_int_vector]", test_types )
{
	using vec_type = typename TestType::vec_type;
	constexpr auto max_val = vec_type::max_value;

	vec_type original( 8 );
	original.set( 3, max_val );

	vec_type moved( std::move( original ) );

	CHECK( moved.size() == 8 );
	CHECK( moved.get( 3 ) == max_val );
	REQUIRE( original.empty() );
	original.push_back( max_val );
	CHECK( original.front() == max_val );
}

TEMPLATE_LIST_TEST_CASE( "packed_int_vector, move assignment", "[packed_int_vector]", test_types )
{
	using vec_type = typename TestType::vec_type;
	constexpr auto max_val = vec_type::max_value;

	vec_type original( 8 );
	original.set( 5, max_val );

	vec_type other( 4 );
	other = std::move( original );

	CHECK( other.size() == 8 );
	CHECK( other.get( 5 ) == max_val );
	REQUIRE( original.empty() );
	original.resize( 8 );
	CHECK( original.get( 5 ) == 0 );
}

TEST_CASE( "packed_int_vector, self assignment, preserves the contents", "[packed_int_vector]" )
{
	mclo::packed_int_vector<5> v{ 1, 2, 3 };
	const auto copy = v;
	auto& alias = v;

	v = alias;
	CHECK( v == copy );
	v = std::move( alias );
	CHECK( v == copy );
}

TEST_CASE(
	"packed_int_vector, oversized initializer list with narrow size, throws before narrowing", "[packed_int_vector]"
)
{
	const auto construct = []<std::size_t... I>( std::index_sequence<I...> ) {
		return mclo::packed_int_vector<1, std::uint8_t, narrow_storage>{ ( I & 1 )... };
	};

	CHECK_THROWS_AS( construct( std::make_index_sequence<256>{} ), std::length_error );
}

TEST_CASE( "packed_int_vector with nonzero default insertion, growth, zeroes new words", "[packed_int_vector]" )
{
	using vec_type = mclo::packed_int_vector<5, unsigned, std::vector<unsigned, nonzero_allocator<unsigned>>>;
	vec_type v( 1 );
	CHECK( v.front() == 0 );

	v.resize( 20 );
	CHECK( v == vec_type( 20, 0 ) );

	vec_type appended;
	appended.push_back( 32 );
	CHECK( appended.front() == 0 );
	CHECK( appended.underlying().back() == 0 );
}

TEST_CASE( "packed_int_vector, nested PMR construction, uses the outer resource", "[packed_int_vector]" )
{
	std::pmr::monotonic_buffer_resource resource;
	std::pmr::vector<pmr_vector> vectors( &resource );
	pmr_vector source{ 1, 2, 3 };

	vectors.emplace_back( 4, 7 );
	vectors.push_back( source );
	vectors.push_back( std::move( source ) );

	CHECK( source.empty() );
	CHECK( vectors[ 0 ].front() == 7 );
	CHECK( vectors[ 1 ] == vectors[ 2 ] );
	for ( const auto& v : vectors )
	{
		CHECK( v.get_allocator().resource() == &resource );
	}
}

TEST_CASE( "packed_int_vector, list assignment, retains a propagating allocator and storage", "[packed_int_vector]" )
{
	using vec_type = mclo::packed_int_vector<5, unsigned, std::vector<unsigned, nonzero_allocator<unsigned>>>;
	vec_type v( 20, 7, vec_type::allocator_type( 17 ) );
	const auto* data = v.underlying().data();

	v = { 1, 2, 3 };

	CHECK( v.get_allocator().id == 17 );
	CHECK( v.underlying().data() == data );
	CHECK( v == vec_type{ 1, 2, 3 } );
}

TEST_CASE( "packed_int_vector, swap with propagating allocators, exchanges allocator state", "[packed_int_vector]" )
{
	using vec_type = mclo::packed_int_vector<5, unsigned, std::vector<unsigned, nonzero_allocator<unsigned>>>;
	vec_type a( { 1, 2 }, vec_type::allocator_type( 17 ) );
	vec_type b( 4, 7, vec_type::allocator_type( 23 ) );

	swap( a, b );

	CHECK( a.get_allocator().id == 23 );
	CHECK( b.get_allocator().id == 17 );
	CHECK( a == vec_type( 4, 7 ) );
	CHECK( b == vec_type{ 1, 2 } );
}

TEST_CASE( "packed_int_vector, swap with equal PMR allocators, exchanges buffers", "[packed_int_vector]" )
{
	std::pmr::monotonic_buffer_resource resource;
	pmr_vector a( { 1, 2 }, &resource );
	pmr_vector b( 4, 7, &resource );
	const auto* data = a.underlying().data();

	swap( a, b );

	CHECK( a == pmr_vector( 4, 7 ) );
	CHECK( b == pmr_vector{ 1, 2 } );
	CHECK( b.underlying().data() == data );
}

TEST_CASE(
	"packed_int_vector, allocation failure during transfer, preserves storage invariants", "[packed_int_vector]"
)
{
	std::byte buffer[ 1024 ];
	std::pmr::monotonic_buffer_resource limited( buffer, sizeof( buffer ), std::pmr::null_memory_resource() );
	pmr_vector dst( 2, 9, &limited );
	pmr_vector src( 4096, 7 );

	SECTION( "copy assignment empties the destination" )
	{
		CHECK_THROWS_AS( dst = src, std::bad_alloc );
		CHECK( dst.empty() );
	}
	SECTION( "move assignment empties the destination" )
	{
		CHECK_THROWS_AS( dst = std::move( src ), std::bad_alloc );
		CHECK( dst.empty() );
	}

	CHECK( src == pmr_vector( 4096, 7 ) );
	CHECK( dst.get_allocator().resource() == &limited );
	dst.resize( 3 );
	CHECK( dst.back() == 0 );
}

TEMPLATE_LIST_TEST_CASE( "packed_int_vector, member swap", "[packed_int_vector]", test_types )
{
	using vec_type = typename TestType::vec_type;
	using value_type = typename TestType::value_type;
	constexpr auto max_val = vec_type::max_value;

	vec_type original( 8 );
	original.set( 3, max_val );
	vec_type other( 4 );
	other.set( 3, static_cast<value_type>( 1 ) );

	original.swap( other );

	CHECK( other.size() == 8 );
	CHECK( other.get( 3 ) == max_val );
	CHECK( original.size() == 4 );
	CHECK( original.get( 3 ) == 1 );
}

TEMPLATE_LIST_TEST_CASE( "packed_int_vector, free swap", "[packed_int_vector]", test_types )
{
	using vec_type = typename TestType::vec_type;
	using value_type = typename TestType::value_type;
	constexpr auto max_val = vec_type::max_value;

	vec_type original( 8 );
	original.set( 3, max_val );
	vec_type other( 4 );
	other.set( 3, static_cast<value_type>( 1 ) );

	swap( original, other );

	CHECK( other.size() == 8 );
	CHECK( other.get( 3 ) == max_val );
	CHECK( original.size() == 4 );
	CHECK( original.get( 3 ) == 1 );
}

TEMPLATE_LIST_TEST_CASE( "packed_int_vector, fill, sets all elements to value", "[packed_int_vector]", test_types )
{
	using vec_type = typename TestType::vec_type;
	using value_type = typename TestType::value_type;
	constexpr auto max_val = vec_type::max_value;

	SECTION( "fill on empty vector is a no-op" )
	{
		vec_type vec;
		vec.fill( static_cast<value_type>( 1 ) );
		CHECK( vec.empty() );
	}

	constexpr std::size_t count = 64;

	vec_type vec( static_cast<typename vec_type::size_type>( count ) );

	SECTION( "fill with max value" )
	{
		vec.fill( max_val );

		for ( std::size_t i = 0; i < count; ++i )
		{
			CHECK( vec.get( static_cast<typename vec_type::size_type>( i ) ) == max_val );
		}
	}

	SECTION( "fill with zero" )
	{
		vec.fill( max_val );
		vec.fill( static_cast<value_type>( 0 ) );

		for ( std::size_t i = 0; i < count; ++i )
		{
			CHECK( vec.get( static_cast<typename vec_type::size_type>( i ) ) == 0 );
		}
	}

	SECTION( "fill with one" )
	{
		vec.fill( static_cast<value_type>( 1 ) );

		for ( std::size_t i = 0; i < count; ++i )
		{
			CHECK( vec.get( static_cast<typename vec_type::size_type>( i ) ) == 1 );
		}
	}
}

TEMPLATE_LIST_TEST_CASE( "packed_int_vector default constructed, is empty", "[packed_int_vector]", test_types )
{
	using vec_type = typename TestType::vec_type;

	vec_type vec;

	CHECK( vec.empty() );
	CHECK( vec.size() == 0 );
}

TEMPLATE_LIST_TEST_CASE(
	"packed_int_vector constructed with size and value, all elements have value", "[packed_int_vector]", test_types
)
{
	using vec_type = typename TestType::vec_type;
	constexpr auto max_val = vec_type::max_value;

	vec_type vec( 16, max_val );

	CHECK( vec.size() == 16 );
	for ( std::size_t i = 0; i < 16; ++i )
	{
		CHECK( vec.get( static_cast<typename vec_type::size_type>( i ) ) == max_val );
	}
}

TEMPLATE_LIST_TEST_CASE( "packed_int_vector, front and back, return correct values", "[packed_int_vector]", test_types )
{
	using vec_type = typename TestType::vec_type;
	using value_type = typename TestType::value_type;
	constexpr auto max_val = vec_type::max_value;

	vec_type vec( 8 );
	vec.set( 0, static_cast<value_type>( 1 ) );
	vec.set( 7, max_val );

	CHECK( vec.front() == 1 );
	CHECK( vec.back() == max_val );
}

TEMPLATE_LIST_TEST_CASE( "packed_int_vector, push_back, appends elements", "[packed_int_vector]", test_types )
{
	using vec_type = typename TestType::vec_type;
	using value_type = typename TestType::value_type;
	constexpr auto max_val = vec_type::max_value;

	vec_type vec;

	vec.push_back( static_cast<value_type>( 1 ) );
	CHECK( vec.size() == 1 );
	CHECK( vec.capacity() >= 1 );
	CHECK( vec.get( 0 ) == 1 );

	vec.push_back( max_val );
	CHECK( vec.size() == 2 );
	CHECK( vec.capacity() >= 2 );
	CHECK( vec.get( 0 ) == 1 );
	CHECK( vec.get( 1 ) == max_val );
}

TEMPLATE_LIST_TEST_CASE(
	"packed_int_vector, push_back many elements, preserves values", "[packed_int_vector]", test_types
)
{
	using vec_type = typename TestType::vec_type;
	using value_type = typename TestType::value_type;
	constexpr auto max_val = vec_type::max_value;
	constexpr std::size_t count = 64;

	vec_type vec;

	for ( std::size_t i = 0; i < count; ++i )
	{
		vec.push_back( static_cast<value_type>( i % ( static_cast<std::size_t>( max_val ) + 1 ) ) );
	}

	CHECK( vec.size() == count );
	for ( std::size_t i = 0; i < count; ++i )
	{
		CHECK(
			vec.get( static_cast<typename vec_type::size_type>( i ) )
			== static_cast<value_type>( i % ( static_cast<std::size_t>( max_val ) + 1 ) )
		);
	}
}

TEMPLATE_LIST_TEST_CASE( "packed_int_vector, pop_back, removes last element", "[packed_int_vector]", test_types )
{
	using vec_type = typename TestType::vec_type;
	using value_type = typename TestType::value_type;
	constexpr auto max_val = vec_type::max_value;

	vec_type vec( 4 );
	vec.set( 0, static_cast<value_type>( 1 ) );
	vec.set( 1, max_val );
	vec.set( 2, static_cast<value_type>( 0 ) );
	vec.set( 3, static_cast<value_type>( 1 ) );

	vec.pop_back();

	CHECK( vec.size() == 3 );
	CHECK( vec.get( 0 ) == 1 );
	CHECK( vec.get( 1 ) == max_val );
	CHECK( vec.get( 2 ) == 0 );
}

TEMPLATE_LIST_TEST_CASE(
	"packed_int_vector constructed, capacity reflects physical storage", "[packed_int_vector]", test_types
)
{
	using vec_type = typename TestType::vec_type;

	vec_type vec( 1 );

	CHECK( vec.capacity() >= vec.size() );
}

TEMPLATE_LIST_TEST_CASE( "packed_int_vector, reserve, increases capacity", "[packed_int_vector]", test_types )
{
	using vec_type = typename TestType::vec_type;

	vec_type vec;

	vec.reserve( 100 );

	CHECK( vec.capacity() >= 100 );
	CHECK( vec.size() == 0 );
}

TEMPLATE_LIST_TEST_CASE( "packed_int_vector, resize from empty, fills with zero", "[packed_int_vector]", test_types )
{
	using vec_type = typename TestType::vec_type;

	vec_type vec;

	vec.resize( 16 );

	CHECK( vec.size() == 16 );
	CHECK( vec.capacity() >= 16 );
	for ( std::size_t i = 0; i < 16; ++i )
	{
		CHECK( vec.get( static_cast<typename vec_type::size_type>( i ) ) == 0 );
	}
}

TEMPLATE_LIST_TEST_CASE(
	"packed_int_vector, resize from empty with value, fills with value", "[packed_int_vector]", test_types
)
{
	using vec_type = typename TestType::vec_type;
	constexpr auto max_val = vec_type::max_value;

	vec_type vec;

	vec.resize( 16, max_val );

	CHECK( vec.size() == 16 );
	CHECK( vec.capacity() >= 16 );
	for ( std::size_t i = 0; i < 16; ++i )
	{
		CHECK( vec.get( static_cast<typename vec_type::size_type>( i ) ) == max_val );
	}
}

TEMPLATE_LIST_TEST_CASE( "packed_int_vector, resize", "[packed_int_vector]", test_types )
{
	using vec_type = typename TestType::vec_type;
	using value_type = typename TestType::value_type;
	constexpr auto max_val = vec_type::max_value;

	vec_type vec( 8 );
	vec.set( 0, static_cast<value_type>( 1 ) );
	vec.set( 3, max_val );
	vec.set( 7, max_val );

	SECTION( "same size is a no-op" )
	{
		vec.resize( 8 );

		CHECK( vec.size() == 8 );
		CHECK( vec.get( 0 ) == 1 );
		CHECK( vec.get( 3 ) == max_val );
		CHECK( vec.get( 7 ) == max_val );
	}

	SECTION( "grow fills new elements with zero" )
	{
		vec.resize( 12 );

		CHECK( vec.size() == 12 );
		CHECK( vec.get( 0 ) == 1 );
		CHECK( vec.get( 3 ) == max_val );
		CHECK( vec.get( 7 ) == max_val );
		for ( std::size_t i = 8; i < 12; ++i )
		{
			CHECK( vec.get( static_cast<typename vec_type::size_type>( i ) ) == 0 );
		}
	}

	SECTION( "shrink preserves existing" )
	{
		vec.resize( 4 );

		CHECK( vec.size() == 4 );
		CHECK( vec.get( 0 ) == 1 );
		CHECK( vec.get( 3 ) == max_val );
	}
}

TEMPLATE_LIST_TEST_CASE( "packed_int_vector, resize with value", "[packed_int_vector]", test_types )
{
	using vec_type = typename TestType::vec_type;
	using value_type = typename TestType::value_type;
	constexpr auto max_val = vec_type::max_value;

	vec_type vec( 8 );
	vec.set( 0, static_cast<value_type>( 1 ) );
	vec.set( 3, max_val );
	vec.set( 7, max_val );

	SECTION( "same size is a no-op" )
	{
		vec.resize( 8, static_cast<value_type>( 1 ) );

		CHECK( vec.size() == 8 );
		CHECK( vec.get( 0 ) == 1 );
		CHECK( vec.get( 3 ) == max_val );
		CHECK( vec.get( 7 ) == max_val );
	}

	SECTION( "grow fills new elements with value" )
	{
		vec.resize( 12, max_val );

		CHECK( vec.size() == 12 );
		CHECK( vec.get( 0 ) == 1 );
		CHECK( vec.get( 3 ) == max_val );
		CHECK( vec.get( 7 ) == max_val );
		for ( std::size_t i = 8; i < 12; ++i )
		{
			CHECK( vec.get( static_cast<typename vec_type::size_type>( i ) ) == max_val );
		}
	}

	SECTION( "shrink preserves existing" )
	{
		vec.resize( 4, max_val );

		CHECK( vec.size() == 4 );
		CHECK( vec.get( 0 ) == 1 );
		CHECK( vec.get( 3 ) == max_val );
	}
}

TEMPLATE_LIST_TEST_CASE( "packed_int_vector, shrink_to_fit, reduces capacity", "[packed_int_vector]", test_types )
{
	using vec_type = typename TestType::vec_type;

	vec_type vec;
	vec.reserve( 100 );
	vec.push_back( typename TestType::value_type{ 1 } );

	const auto cap_before = vec.capacity();
	vec.shrink_to_fit();

	CHECK( vec.capacity() <= cap_before );
	CHECK( vec.size() == 1 );
	CHECK( vec.get( 0 ) == 1 );
}

TEMPLATE_LIST_TEST_CASE(
	"packed_int_vector, clear, empties without changing capacity", "[packed_int_vector]", test_types
)
{
	using vec_type = typename TestType::vec_type;
	constexpr auto max_val = vec_type::max_value;

	vec_type vec( 8, max_val );

	const auto cap_before = vec.capacity();
	vec.clear();

	CHECK( vec.empty() );
	CHECK( vec.size() == 0 );
	CHECK( vec.capacity() >= cap_before );
}

TEMPLATE_LIST_TEST_CASE(
	"packed_int_vector, for_each, visits all elements in order", "[packed_int_vector]", test_types
)
{
	using vec_type = typename TestType::vec_type;
	using value_type = typename vec_type::value_type;
	constexpr auto max_val = vec_type::max_value;

	const std::size_t mod = static_cast<std::size_t>( max_val ) + 1;

	vec_type vec( 64 );
	for ( std::size_t i = 0; i < 64; ++i )
	{
		vec.set( static_cast<typename vec_type::size_type>( i ), static_cast<value_type>( i % mod ) );
	}

	std::size_t index = 0;
	vec.for_each( [ & ]( const value_type val ) {
		CHECK( val == static_cast<value_type>( index % mod ) );
		++index;
	} );

	CHECK( index == 64 );
}

TEMPLATE_LIST_TEST_CASE( "packed_int_vector, for_each on empty, is a no-op", "[packed_int_vector]", test_types )
{
	using vec_type = typename TestType::vec_type;

	vec_type vec;

	bool called = false;
	vec.for_each( [ & ]( typename vec_type::value_type ) { called = true; } );

	CHECK_FALSE( called );
}

TEMPLATE_LIST_TEST_CASE(
	"packed_int_vector, initializer list constructed, has correct values", "[packed_int_vector]", test_types
)
{
	using vec_type = typename TestType::vec_type;
	using value_type = typename TestType::value_type;
	constexpr auto max_val = vec_type::max_value;

	SECTION( "single element" )
	{
		vec_type vec{ static_cast<value_type>( 1 ) };

		CHECK( vec.size() == 1 );
		CHECK( vec.get( 0 ) == 1 );
	}

	SECTION( "multiple elements" )
	{
		const auto mid = static_cast<value_type>( max_val / 2 );
		vec_type vec{ static_cast<value_type>( 0 ), static_cast<value_type>( 1 ), mid, max_val };

		CHECK( vec.size() == 4 );
		CHECK( vec.get( 0 ) == 0 );
		CHECK( vec.get( 1 ) == 1 );
		CHECK( vec.get( 2 ) == mid );
		CHECK( vec.get( 3 ) == max_val );
	}
}

TEST_CASE(
	"packed_int_vector<3, uint8_t>, set values crossing physical boundary, underlying matches expected representation",
	"[packed_int_vector]"
)
{
	mclo::packed_int_vector<3, std::uint8_t> vec{ 0b010, 0b011, 0b101, 0b111 };

	const auto data = vec.underlying();

	REQUIRE( data.size() == 2 );
	CHECK( data[ 0 ] == 0b01011010 ); // v[2] low 2 bits | v[1] | v[0]
	CHECK( data[ 1 ] == 0b00001111 ); // padding | v[3] | v[2] high bit
}

TEMPLATE_LIST_TEST_CASE(
	"packed_int_vector, exchange, returns old value and sets new", "[packed_int_vector]", test_types
)
{
	using vec_type = typename TestType::vec_type;
	using value_type = typename TestType::value_type;
	constexpr auto max_val = vec_type::max_value;

	vec_type vec( 8 );
	vec.set( 3, max_val );

	const auto old = vec.exchange( 3, static_cast<value_type>( 1 ) );

	CHECK( old == max_val );
	CHECK( vec.get( 3 ) == 1 );
}

TEMPLATE_LIST_TEST_CASE( "packed_int_vector, exchange, does not affect neighbors", "[packed_int_vector]", test_types )
{
	using vec_type = typename TestType::vec_type;
	using value_type = typename TestType::value_type;
	constexpr auto max_val = vec_type::max_value;

	vec_type vec( 8, max_val );

	static_cast<void>( vec.exchange( 4, static_cast<value_type>( 0 ) ) );

	CHECK( vec.get( 3 ) == max_val );
	CHECK( vec.get( 4 ) == 0 );
	CHECK( vec.get( 5 ) == max_val );
}

// Comparison tests

TEMPLATE_LIST_TEST_CASE(
	"packed_int_vector, equality, default constructed are equal", "[packed_int_vector]", test_types
)
{
	using vec_type = typename TestType::vec_type;

	vec_type a( 8 );
	vec_type b( 8 );

	CHECK( a == b );
	CHECK_FALSE( a != b );
}

TEMPLATE_LIST_TEST_CASE( "packed_int_vector, equality, filled containers are equal", "[packed_int_vector]", test_types )
{
	using vec_type = typename TestType::vec_type;
	constexpr auto max_val = vec_type::max_value;

	vec_type a( 8, max_val );
	vec_type b( 8, max_val );

	CHECK( a == b );
	CHECK_FALSE( a != b );
}

TEMPLATE_LIST_TEST_CASE(
	"packed_int_vector, equality, same values set individually are equal", "[packed_int_vector]", test_types
)
{
	using vec_type = typename TestType::vec_type;
	using value_type = typename TestType::value_type;
	constexpr auto max_val = vec_type::max_value;

	vec_type a( 16 );
	vec_type b( 16 );
	for ( std::size_t i = 0; i < 16; ++i )
	{
		const auto val = static_cast<value_type>( i % ( static_cast<std::size_t>( max_val ) + 1 ) );
		a.set( static_cast<typename vec_type::size_type>( i ), val );
		b.set( static_cast<typename vec_type::size_type>( i ), val );
	}

	CHECK( a == b );
}

TEMPLATE_LIST_TEST_CASE(
	"packed_int_vector filled, single element differs, not equal", "[packed_int_vector]", test_types
)
{
	using vec_type = typename TestType::vec_type;
	using value_type = typename TestType::value_type;
	constexpr auto max_val = vec_type::max_value;

	vec_type a( 8, max_val );
	vec_type b( 8, max_val );

	std::size_t index = 0;
	SECTION( "first element" )
	{
		index = 0;
	}
	SECTION( "middle element" )
	{
		index = 4;
	}
	SECTION( "last element" )
	{
		index = 7;
	}

	b.set( static_cast<typename vec_type::size_type>( index ), static_cast<value_type>( 0 ) );

	CHECK_FALSE( a == b );
	CHECK( a != b );
}

TEMPLATE_LIST_TEST_CASE( "packed_int_vector, equality, empty containers are equal", "[packed_int_vector]", test_types )
{
	using vec_type = typename TestType::vec_type;

	vec_type a;
	vec_type b;

	CHECK( a == b );
	CHECK_FALSE( a != b );
}

TEMPLATE_LIST_TEST_CASE(
	"packed_int_vector, equality, different sizes compare not equal", "[packed_int_vector]", test_types
)
{
	using vec_type = typename TestType::vec_type;

	vec_type a( 8 );
	vec_type b( 16 );

	CHECK_FALSE( a == b );
	CHECK( a != b );
}

TEMPLATE_LIST_TEST_CASE(
	"packed_int_vector, equality, resize down ignores trailing bits", "[packed_int_vector]", test_types
)
{
	using vec_type = typename TestType::vec_type;
	using value_type = typename TestType::value_type;
	constexpr auto max_val = vec_type::max_value;

	// Build a with trailing dirty bits: fill 16 elements, then shrink to 8
	vec_type a( 16, max_val );
	a.resize( 8 );

	// Build b cleanly with 8 zero elements
	vec_type b( 8 );

	// The first 8 values of a were max_val, b's are zero, so they differ
	CHECK_FALSE( a == b );

	// Now set a's first 8 to zero so logical values match, despite a having dirty trailing bits
	for ( std::size_t i = 0; i < 8; ++i )
	{
		a.set( static_cast<typename vec_type::size_type>( i ), static_cast<value_type>( 0 ) );
	}

	CHECK( a == b );
}

TEMPLATE_LIST_TEST_CASE(
	"packed_int_vector, equality, resize down then compare with fresh container", "[packed_int_vector]", test_types
)
{
	using vec_type = typename TestType::vec_type;
	using value_type = typename TestType::value_type;
	constexpr auto max_val = vec_type::max_value;

	// Fill 32 elements with an ascending pattern, then shrink to 16
	vec_type a( 32 );
	for ( std::size_t i = 0; i < 32; ++i )
	{
		a.set(
			static_cast<typename vec_type::size_type>( i ),
			static_cast<value_type>( i % ( static_cast<std::size_t>( max_val ) + 1 ) )
		);
	}
	a.resize( 16 );

	// Build the same 16 values from scratch
	vec_type b( 16 );
	for ( std::size_t i = 0; i < 16; ++i )
	{
		b.set(
			static_cast<typename vec_type::size_type>( i ),
			static_cast<value_type>( i % ( static_cast<std::size_t>( max_val ) + 1 ) )
		);
	}

	CHECK( a == b );
	CHECK( ( a <=> b ) == std::strong_ordering::equal );
}

TEMPLATE_LIST_TEST_CASE( "packed_int_vector, spaceship, equal containers", "[packed_int_vector]", test_types )
{
	using vec_type = typename TestType::vec_type;
	constexpr auto max_val = vec_type::max_value;

	vec_type a( 8, max_val );
	vec_type b( 8, max_val );

	CHECK( a <= b );
	CHECK( a >= b );
	CHECK_FALSE( a < b );
	CHECK_FALSE( a > b );
	CHECK( ( a <=> b ) == std::strong_ordering::equal );
}

TEMPLATE_LIST_TEST_CASE( "packed_int_vector, spaceship, first element differs", "[packed_int_vector]", test_types )
{
	using vec_type = typename TestType::vec_type;
	using value_type = typename TestType::value_type;
	constexpr auto max_val = vec_type::max_value;

	vec_type a( 8 );
	vec_type b( 8 );

	SECTION( "less" )
	{
		if constexpr ( max_val > 1 )
		{
			a.set( 0, static_cast<value_type>( 1 ) );
			b.set( 0, static_cast<value_type>( 2 ) );

			CHECK( a < b );
			CHECK( ( a <=> b ) == std::strong_ordering::less );
		}
	}

	SECTION( "greater" )
	{
		a.set( 0, max_val );
		b.set( 0, static_cast<value_type>( 0 ) );

		CHECK( a > b );
		CHECK( ( a <=> b ) == std::strong_ordering::greater );
	}
}

TEMPLATE_LIST_TEST_CASE(
	"packed_int_vector, spaceship, later element determines ordering", "[packed_int_vector]", test_types
)
{
	using vec_type = typename TestType::vec_type;
	using value_type = typename TestType::value_type;
	constexpr auto max_val = vec_type::max_value;

	vec_type a( 8 );
	vec_type b( 8 );
	for ( std::size_t i = 0; i < 7; ++i )
	{
		a.set( static_cast<typename vec_type::size_type>( i ), static_cast<value_type>( 1 ) );
		b.set( static_cast<typename vec_type::size_type>( i ), static_cast<value_type>( 1 ) );
	}
	a.set( 7, static_cast<value_type>( 0 ) );
	b.set( 7, max_val );

	CHECK( a < b );
	CHECK( ( a <=> b ) == std::strong_ordering::less );
}

TEMPLATE_LIST_TEST_CASE( "packed_int_vector, spaceship, empty containers are equal", "[packed_int_vector]", test_types )
{
	using vec_type = typename TestType::vec_type;

	vec_type a;
	vec_type b;

	CHECK( ( a <=> b ) == std::strong_ordering::equal );
}

TEMPLATE_LIST_TEST_CASE( "packed_int_vector, spaceship, different sizes", "[packed_int_vector]", test_types )
{
	using vec_type = typename TestType::vec_type;
	using value_type = typename TestType::value_type;
	constexpr auto max_val = vec_type::max_value;

	vec_type a( 4 );
	vec_type b( 8 );

	SECTION( "shorter is less when prefix matches" )
	{
		a.set( 0, static_cast<value_type>( 1 ) );
		b.set( 0, static_cast<value_type>( 1 ) );

		CHECK( a < b );
		CHECK( ( a <=> b ) == std::strong_ordering::less );
	}

	SECTION( "shorter can be greater by value" )
	{
		a.set( 0, max_val );
		b.set( 0, static_cast<value_type>( 0 ) );

		CHECK( a > b );
		CHECK( ( a <=> b ) == std::strong_ordering::greater );
	}
}

TEMPLATE_LIST_TEST_CASE(
	"packed_int_vector, spaceship, resize down ignores trailing bits", "[packed_int_vector]", test_types
)
{
	using vec_type = typename TestType::vec_type;
	using value_type = typename TestType::value_type;
	constexpr auto max_val = vec_type::max_value;

	// Fill 16 with ascending, shrink to 8
	vec_type a( 16 );
	for ( std::size_t i = 0; i < 16; ++i )
	{
		a.set(
			static_cast<typename vec_type::size_type>( i ),
			static_cast<value_type>( i % ( static_cast<std::size_t>( max_val ) + 1 ) )
		);
	}
	a.resize( 8 );

	// Build same 8 values from scratch
	vec_type b( 8 );
	for ( std::size_t i = 0; i < 8; ++i )
	{
		b.set(
			static_cast<typename vec_type::size_type>( i ),
			static_cast<value_type>( i % ( static_cast<std::size_t>( max_val ) + 1 ) )
		);
	}

	CHECK( a == b );
	CHECK( ( a <=> b ) == std::strong_ordering::equal );
}

// Comparison optimization path coverage tests
// These use specific types to guarantee exercising the physical vs tail code paths,
// rather than relying on template instantiation choice.

// packed_int_vector<7, uint32_t> with 8 elements:
//   total_bits=56, bits_per_underlying=32, full_physical=1, tail_start=4
//   Physical comparison covers elements 0-3, tail covers elements 4-7.

TEST_CASE( "packed_int_vector, equality, mismatch in physical region", "[packed_int_vector]" )
{
	// full_physical=1, diff at element 0 → std::equal detects physical mismatch
	mclo::packed_int_vector<7, std::uint32_t> a( 8, 127 );
	mclo::packed_int_vector<7, std::uint32_t> b( 8, 127 );
	b.set( 0, 0 );

	CHECK_FALSE( a == b );
}

TEST_CASE( "packed_int_vector, equality, mismatch only in tail region", "[packed_int_vector]" )
{
	// full_physical=1, diff at element 6 → physical matches, tail get() detects mismatch
	mclo::packed_int_vector<7, std::uint32_t> a( 8, 127 );
	mclo::packed_int_vector<7, std::uint32_t> b( 8, 127 );
	b.set( 6, 0 );

	CHECK_FALSE( a == b );
}

TEST_CASE( "packed_int_vector, equality, no tail when exactly aligned", "[packed_int_vector]" )
{
	// packed_int_vector<8, uint8_t> with 8 elements: full_physical=8, tail_start=8
	// Pure physical comparison, no tail at all
	mclo::packed_int_vector<8, std::uint8_t> a( 8, 255 );
	mclo::packed_int_vector<8, std::uint8_t> b( 8, 255 );

	CHECK( a == b );

	b.set( 7, 0 );
	CHECK_FALSE( a == b );
}

TEST_CASE( "packed_int_vector, equality, diff in boundary-crossing element", "[packed_int_vector]" )
{
	// packed_int_vector<7, uint32_t> with 10 elements:
	//   full_physical = (10*7)/32 = 2, tail_start = (2*32)/7 = 9
	//   Element 4 occupies bits 28-34, crossing physical[0]→physical[1].
	//   Physical[0] still matches (bits 0-27 of element 4 are identical),
	//   std::equal detects diff at physical[1], so the fast path catches it.
	mclo::packed_int_vector<7, std::uint32_t> a( 10, 63 );
	mclo::packed_int_vector<7, std::uint32_t> b( 10, 63 );
	b.set( 4, 0 );

	CHECK_FALSE( a == b );
}

TEST_CASE( "packed_int_vector, spaceship, mismatch detected via physical skip", "[packed_int_vector]" )
{
	// packed_int_vector<8, uint8_t> with 8 elements: common_full_physical=8
	// std::mismatch skips equal physical elements then finds diff at physical[5]
	// logical_start = 5, comparison starts at element 5
	mclo::packed_int_vector<8, std::uint8_t> a( 8, 42 );
	mclo::packed_int_vector<8, std::uint8_t> b( 8, 42 );
	a.set( 5, 100 );
	b.set( 5, 50 );

	CHECK( a > b );
	CHECK( ( a <=> b ) == std::strong_ordering::greater );
}

TEST_CASE( "packed_int_vector, spaceship, physical matches and tail determines ordering", "[packed_int_vector]" )
{
	// packed_int_vector<7, uint32_t> with 8 elements: common_full_physical=1, tail_start=4
	// Physical element 0 matches, diff at element 6 (in tail)
	mclo::packed_int_vector<7, std::uint32_t> a( 8, 1 );
	mclo::packed_int_vector<7, std::uint32_t> b( 8, 1 );
	a.set( 6, 0 );
	b.set( 6, 100 );

	CHECK( a < b );
	CHECK( ( a <=> b ) == std::strong_ordering::less );
}

TEST_CASE( "packed_int_vector, spaceship, no tail when exactly aligned", "[packed_int_vector]" )
{
	// packed_int_vector<8, uint8_t> with 4 vs 8 elements: common_full_physical=4
	// All common physical match, ordering decided by size
	mclo::packed_int_vector<8, std::uint8_t> a( 4, 10 );
	mclo::packed_int_vector<8, std::uint8_t> b( 8, 10 );

	CHECK( a < b );
	CHECK( ( a <=> b ) == std::strong_ordering::less );
}

TEST_CASE( "packed_int_vector, spaceship, diff in boundary-crossing element", "[packed_int_vector]" )
{
	// packed_int_vector<7, uint32_t> with 10 elements:
	//   common_full_physical = (10*7)/32 = 2, tail_start = (2*32)/7 = 9
	//   Element 4 occupies bits 28-34, crossing physical boundary 0→1.
	//   Elements 0-8 match, element 9 differs (in the tail after two full physical elements).
	//   But the critical path: if element 4 differed, physical[0] would still match
	//   (element 4's high bits are in physical[1]), std::mismatch returns at physical[1],
	//   logical_start = 32/7 = 4, so element 4 is correctly included in the fallback loop.
	mclo::packed_int_vector<7, std::uint32_t> a( 10, 63 );
	mclo::packed_int_vector<7, std::uint32_t> b( 10, 63 );
	// Differ at element 4 which crosses the physical[0]→physical[1] boundary
	a.set( 4, 0 );

	CHECK( a < b );
	CHECK( ( a <=> b ) == std::strong_ordering::less );
}

TEST_CASE( "packed_int_vector, shrink then resize larger, zero-initializes exposed elements", "[packed_int_vector]" )
{
	mclo::packed_int_vector<4, std::uint64_t> vec{ 15, 15, 15, 15 };

	vec.resize( 1 );
	vec.resize( 4 );

	CHECK( vec.get( 0 ) == 15 );
	CHECK( vec.get( 1 ) == 0 );
	CHECK( vec.get( 2 ) == 0 );
	CHECK( vec.get( 3 ) == 0 );
}

TEST_CASE( "packed_int_vector, clear then resize larger, zero-initializes all elements", "[packed_int_vector]" )
{
	mclo::packed_int_vector<4, std::uint64_t> vec{ 12, 12, 12, 12 };

	vec.clear();
	vec.resize( 4 );

	for ( std::size_t i = 0; i < 4; ++i )
	{
		CHECK( vec.get( i ) == 0 );
	}
}

TEST_CASE( "packed_int_vector, max_size, returns virtual limit without overflowing", "[packed_int_vector]" )
{
	const mclo::packed_int_vector<5, std::uint64_t> vec;

	CHECK( vec.max_size() == std::numeric_limits<std::size_t>::max() / 5 );
}

TEST_CASE( "packed_int_vector, constexpr operations, evaluate at compile time", "[packed_int_vector]" )
{
	constexpr auto sum_constexpr = []() {
		mclo::packed_int_vector<5, std::uint64_t> vec{ 1, 2, 3 };
		vec.push_back( 4 );
		vec.resize( 6 );
		std::size_t total = 0;
		vec.for_each( [ & ]( auto x ) noexcept { total += x; } );
		return total;
	};

	STATIC_CHECK( sum_constexpr() == 10 );
}

TEST_CASE(
	"packed_int_vector with power-of-two bit width, underlying storage, uses no padding word", "[packed_int_vector]"
)
{
	const mclo::packed_int_vector<4, std::uint64_t> vec( 16, 15 );

	CHECK( vec.underlying().size() == 1 );
}

TEST_CASE(
	"packed_int_vector with boundary-crossing width, shrink shrink_to_fit then resize larger, zeroes straddling "
	"element",
	"[packed_int_vector]"
)
{
	mclo::packed_int_vector<7, std::uint8_t> vec;
	vec.resize( 2, 0x7F );

	vec.resize( 1 );
	vec.shrink_to_fit();
	vec.resize( 2 );

	CHECK( vec.get( 0 ) == 0x7F );
	CHECK( vec.get( 1 ) == 0 );
}

TEST_CASE( "packed_int_vector, resize or reserve past max_size, throws length_error", "[packed_int_vector]" )
{
	mclo::packed_int_vector<5, std::uint64_t> vec;
	const auto too_big = vec.max_size() + 1;

	CHECK_THROWS_AS( vec.reserve( too_big ), std::length_error );
	CHECK_THROWS_AS( vec.resize( too_big ), std::length_error );
	CHECK_THROWS_AS( vec.resize( too_big, 1 ), std::length_error );
}
