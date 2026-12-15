#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_all.hpp>

#include "test_allocators.hpp"
#include "test_lifetime.hpp"

#include "mclo/container/bitset.hpp"
#include "mclo/container/dynamic_bitset.hpp"
#include "mclo/container/small_vector.hpp"
#include "mclo/meta/type_list.hpp"
#include "mclo/platform/warnings.hpp"

#include <sstream>

using namespace Catch::Matchers;

namespace
{
	constexpr std::size_t bitset_size = 34;

	template <typename T>
	concept valid_word = requires {
		typename mclo::bitset<8, T>;
		typename mclo::dynamic_bitset<T>;
	};

	static_assert( valid_word<unsigned char> );
	static_assert( !valid_word<bool> );
	static_assert( !valid_word<char16_t> );
	static_assert( !valid_word<const unsigned> );
	static_assert( !valid_word<volatile unsigned> );

	template <typename Storage>
	concept valid_storage = requires { typename mclo::dynamic_bitset<unsigned, Storage>; };

	struct throwing_clear_storage : std::vector<unsigned>
	{
		void clear() noexcept( false );
	};

	struct non_shrinking_storage : std::vector<unsigned>
	{
		void shrink_to_fit() = delete;
	};

	struct tracked_storage : std::vector<unsigned>
	{
		test::tracked_object<> tracker;
	};

	template <typename T>
	concept can_shrink = requires( T& bits ) { bits.shrink_to_fit(); };

	static_assert( !valid_storage<std::array<unsigned, 1>> );
	static_assert( !valid_storage<std::vector<unsigned short>> );
	static_assert( !valid_storage<throwing_clear_storage> );
	static_assert( can_shrink<mclo::dynamic_bitset<unsigned>> );
	static_assert( !can_shrink<mclo::dynamic_bitset<unsigned, non_shrinking_storage>> );

	struct string_like
	{
		using value_type = char;
		using traits_type = std::char_traits<char>;

		constexpr operator std::string_view() const
		{
			return "101";
		}
	};

	struct rvalue_string_like
	{
		using value_type = char;
		using traits_type = std::char_traits<char>;

		operator std::string_view() &&;
	};

	static_assert( !std::constructible_from<mclo::bitset<8>, rvalue_string_like> );
	static_assert( !std::constructible_from<mclo::dynamic_bitset<>, rvalue_string_like> );

	struct lvalue_callback
	{
		std::size_t& position;

		void operator()( const std::size_t index ) & noexcept
		{
			position = index;
		}
	};

	template <std::unsigned_integral UnderlyingType, typename UnderlyingContainer = std::vector<UnderlyingType>>
	class dynamic_bitset_wrapper : public mclo::dynamic_bitset<UnderlyingType, UnderlyingContainer>
	{
	public:
		using base = mclo::dynamic_bitset<UnderlyingType, UnderlyingContainer>;
		using base::base;

		dynamic_bitset_wrapper()
			: base( bitset_size )
		{
		}
		dynamic_bitset_wrapper( base bs )
			: base( std::move( bs ) )
		{
		}

		[[nodiscard]] constexpr bool operator==( const dynamic_bitset_wrapper& other ) const noexcept = default;
	};

	using test_types = mclo::meta::type_list<
		mclo::bitset<bitset_size, std::uint32_t>,
		dynamic_bitset_wrapper<std::uint32_t>,
		dynamic_bitset_wrapper<std::uint32_t, mclo::small_vector<std::uint32_t, 4>>,
		mclo::bitset<bitset_size, std::uint64_t>,
		dynamic_bitset_wrapper<std::uint64_t>,
		dynamic_bitset_wrapper<std::uint64_t, mclo::small_vector<std::uint64_t, 4>>>;

	template <typename Bitset, std::size_t Size>
	void check_only_these_set( const Bitset& bitset, std::array<std::size_t, Size> indices )
	{
		using size_type = typename Bitset::size_type;
		std::ranges::sort( indices );
		size_type indices_index = 0;

		bitset.for_each_set( [ & ]( const size_type set_index ) { CHECK( set_index == indices[ indices_index++ ] ); } );
		CHECK( indices_index == Size );
	}

	template <std::size_t... indices>
	constexpr std::array<std::size_t, sizeof...( indices )> index_array()
	{
		return { indices... };
	}

	template <typename CharT, std::size_t Size>
	static std::basic_string<CharT> make_string_for_bits(
		const std::array<std::size_t, Size>& set_indices, const CharT unset_char, const CharT set_char
	)
	{
		std::basic_string<CharT> str( bitset_size, unset_char );
		for ( const std::size_t index : set_indices )
		{
			str[ index ] = set_char;
		}
		std::reverse( str.begin(), str.end() );
		return str;
	}

	template <typename Container, std::size_t Size>
	static void fill_bool_container_for_bits( const std::array<std::size_t, Size>& set_indices, Container& container )
	{
		auto first = container.begin();
		std::size_t current_position = 0;
		for ( const std::size_t index : set_indices )
		{
			std::advance( first, index - current_position );
			*first = true;
			current_position = index; // Track where we actually are
		}
	}

	template <template <typename...> typename Container, std::size_t Size>
	static Container<bool> make_bool_container_for_bits( const std::array<std::size_t, Size>& set_indices )
	{
		Container<bool> container( bitset_size );
		fill_bool_container_for_bits( set_indices, container );
		return container;
	}
}

template <std::unsigned_integral UnderlyingType, typename UnderlyingContainer>
struct std::hash<dynamic_bitset_wrapper<UnderlyingType, UnderlyingContainer>>
{
	using type = dynamic_bitset_wrapper<UnderlyingType, UnderlyingContainer>;
	[[nodiscard]] std::size_t operator()( const type& wrapper ) const noexcept
	{
		return std::hash<typename type::base>()( wrapper );
	}
};

TEMPLATE_LIST_TEST_CASE( "bitset default constructor", "[bitset]", test_types )
{
	using size_type = typename TestType::size_type;
	const TestType set;
	CHECK( set.size() == bitset_size );
	CHECK_FALSE( set.all() );
	CHECK_FALSE( set.any() );
	CHECK( set.none() );
	CHECK( set.count() == 0 );
	CHECK( set.find_first_set() == TestType::npos );
	CHECK( set.find_first_unset() == 0 );

	bool any = false;
	set.for_each_set( [ &any ]( const size_type ) { any = true; } );

	for ( size_type index = 0; index < set.size(); ++index )
	{
		CHECK_FALSE( set.test( index ) );
	}
}

TEMPLATE_LIST_TEST_CASE( "Bitset, construct from string, correct are set", "[bitset]", test_types )
{
	constexpr auto set_indices = index_array<0, 1, 4, 32, 33>();
	constexpr const char set_char = 'a';
	constexpr const char unset_char = '*';
	const std::string str = make_string_for_bits( set_indices, unset_char, set_char );

	const TestType set( str, unset_char, set_char );

	check_only_these_set( set, set_indices );
}

TEMPLATE_LIST_TEST_CASE(
	"Bitset, construct from string with invalid set char, throws invalid_argument", "[bitset]", test_types
)
{
	constexpr auto set_indices = index_array<0, 1, 4, 32, 33>();
	constexpr const char set_char = 'a';
	constexpr const char unset_char = '*';
	const std::string str = make_string_for_bits( set_indices, unset_char, 'q' );

	const auto func = [ & ] { [[maybe_unused]] const TestType set( str, unset_char, set_char ); };

	CHECK_THROWS_AS( func(), std::invalid_argument );
}

TEMPLATE_LIST_TEST_CASE(
	"Bitset, construct from string with invalid unset char, throws invalid_argument", "[bitset]", test_types
)
{
	constexpr auto set_indices = index_array<0, 1, 4, 32, 33>();
	constexpr const char set_char = 'a';
	constexpr const char unset_char = '*';
	const std::string str = make_string_for_bits( set_indices, '1', set_char );

	const auto func = [ & ] { [[maybe_unused]] const TestType set( str, unset_char, set_char ); };

	CHECK_THROWS_AS( func(), std::invalid_argument );
}

TEMPLATE_LIST_TEST_CASE( "Bitset, construct from bool convertible range, correct are set", "[bitset]", test_types )
{
	constexpr auto set_indices = index_array<0, 1, 4, 32, 33>();
	const auto container = make_bool_container_for_bits<std::vector>( set_indices );

	const TestType set( container );

	check_only_these_set( set, set_indices );
}

TEMPLATE_LIST_TEST_CASE( "Bitset, construct from bool convertible list, correct are set", "[bitset]", test_types )
{
	constexpr auto set_indices = index_array<0, 1, 4, 32, 33>();
	const auto container = make_bool_container_for_bits<std::list>( set_indices );

	const TestType set( container );

	check_only_these_set( set, set_indices );
}

TEST_CASE( "Bitset, construct from bool convertible forward list, correct are set", "[bitset]" )
{
	// Dynamic bitset must allocate so it requires a sized_range which forward_list is not
	constexpr auto set_indices = index_array<0, 1, 4, 32, 33>();
	const auto container = make_bool_container_for_bits<std::forward_list>( set_indices );

	const mclo::bitset<bitset_size> set( container );

	check_only_these_set( set, set_indices );
}

TEMPLATE_LIST_TEST_CASE( "Bitset, construct from bool convertible array, correct are set", "[bitset]", test_types )
{
	constexpr auto set_indices = index_array<0, 1, 4, 32, 33>();
	std::array<bool, bitset_size> container{};
	fill_bool_container_for_bits( set_indices, container );

	const TestType set( container );

	check_only_these_set( set, set_indices );
}

TEST_CASE( "Bitset, construct from too large bool convertible range, extra are ignored", "[bitset]" )
{
	constexpr auto set_indices = index_array<0, 1, 4>();
	std::array<bool, bitset_size> container{};
	fill_bool_container_for_bits( set_indices, container );
	container[ 16 ] = true;

	const mclo::bitset<8> set( container );

	check_only_these_set( set, set_indices );
}

TEST_CASE( "bitset, construct from a stream, consumes only the requested bits", "[bitset]" )
{
	std::istringstream stream( "1 0 42 99" );
	auto input = std::views::istream<int>( stream );

	const mclo::bitset<0> empty( input );
	const mclo::bitset<2> bits( input );

	CHECK( empty.none() );
	CHECK( bits.to_mask() == 1 );
	int next = 0;
	REQUIRE( stream >> next );
	CHECK( next == 42 );
}

TEMPLATE_LIST_TEST_CASE( "bitset set", "[bitset]", test_types )
{
	using size_type = typename TestType::size_type;
	TestType set;

	set.set( 32 );
	CHECK( set.test( 32 ) );
	CHECK_FALSE( set.all() );
	CHECK( set.any() );
	CHECK_FALSE( set.none() );
	CHECK( set.count() == 1 );
	CHECK( set.find_first_set() == 32 );
	CHECK( set.find_first_unset() == 0 );

	set.for_each_set( []( const size_type index ) { CHECK( index == 32 ); } );

	for ( size_type index = 0; index < set.size(); ++index )
	{
		if ( index == 32 )
		{
			continue;
		}
		CHECK_FALSE( set.test( index ) );
	}
}

TEMPLATE_LIST_TEST_CASE( "bitset find_first_set loop", "[bitset]", test_types )
{
	using size_type = typename TestType::size_type;
	TestType set;
	set.set( 4 ).set( 32 );

	for ( size_type index = set.find_first_set(); index != TestType::npos; index = set.find_first_set( index + 1 ) )
	{
		CHECK( ( index == 4 || index == 32 ) );
	}
}

TEMPLATE_LIST_TEST_CASE( "bitset find_first_unset loop", "[bitset]", test_types )
{
	using size_type = typename TestType::size_type;
	TestType set;
	set.set().reset( 4 ).reset( 32 ).reset( 33 );

	size_type count = 0;
	for ( size_type index = set.find_first_unset(); index != TestType::npos; index = set.find_first_unset( index + 1 ) )
	{
		CHECK( ( index == 4 || index == 32 || index == 33 ) );
		++count;
	}

	CHECK( count == 3 );
}

TEMPLATE_LIST_TEST_CASE( "bitset operator&=", "[bitset]", test_types )
{
	TestType set;
	set.set( 4 ).set( 32 ).set( 33 );

	TestType other;
	other.set( 4 ).set( 33 );

	set &= other;
	check_only_these_set( set, index_array<4, 33>() );
}

TEMPLATE_LIST_TEST_CASE( "bitset operator&", "[bitset]", test_types )
{
	TestType set;
	set.set( 4 ).set( 32 ).set( 33 );

	TestType other;
	other.set( 4 ).set( 33 );

	check_only_these_set( set & other, index_array<4, 33>() );
}

TEMPLATE_LIST_TEST_CASE( "bitset operator|=", "[bitset]", test_types )
{
	TestType set;
	set.set( 4 ).set( 32 ).set( 33 );

	TestType other;
	other.set( 2 ).set( 16 ).set( 32 );

	set |= other;
	check_only_these_set( set, index_array<2, 4, 16, 32, 33>() );
}

TEMPLATE_LIST_TEST_CASE( "bitset operator|", "[bitset]", test_types )
{
	TestType set;
	set.set( 4 ).set( 32 ).set( 33 );

	TestType other;
	other.set( 2 ).set( 16 ).set( 32 );

	check_only_these_set( set | other, index_array<2, 4, 16, 32, 33>() );
}

TEMPLATE_LIST_TEST_CASE( "bitset operator^=", "[bitset]", test_types )
{
	TestType set;
	set.set( 4 ).set( 32 ).set( 33 );

	TestType other;
	other.set( 2 ).set( 16 ).set( 32 );

	set ^= other;
	check_only_these_set( set, index_array<2, 4, 16, 33>() );
}

TEMPLATE_LIST_TEST_CASE( "bitset operator^", "[bitset]", test_types )
{
	TestType set;
	set.set( 4 ).set( 32 ).set( 33 );

	TestType other;
	other.set( 2 ).set( 16 ).set( 32 );

	check_only_these_set( set ^ other, index_array<2, 4, 16, 33>() );
}

TEMPLATE_LIST_TEST_CASE( "bitset operator~", "[bitset]", test_types )
{
	TestType set;
	set.set( 4 ).set( 32 ).set( 33 );

	const TestType flipped( ~set );

	set.flip();
	CHECK( set == flipped );
}

TEST_CASE( "dynamic_bitset, complement, copies storage only once", "[bitset]" )
{
	test::lifetime_counters counters;
	const mclo::dynamic_bitset<unsigned, tracked_storage> bits(
		3, tracked_storage{ { 1u }, test::tracked_object<>( counters ) }
	);

	const auto flipped = ~bits;

	CHECK( counters.m_copies == 1 );
	CHECK( flipped.to_string() == "110" );
}

TEMPLATE_LIST_TEST_CASE( "bitset operator<<=", "[bitset]", test_types )
{
	TestType set;
	set.set( 0 ).set( 1 ).set( 4 ).set( 32 ).set( 33 );

	SECTION( "Shift small" )
	{
		set <<= 10;
		check_only_these_set( set, index_array<10, 11, 14>() );
	}
	SECTION( "Shift large" )
	{
		set <<= 33;
		check_only_these_set( set, index_array<33>() );
	}
}

TEMPLATE_LIST_TEST_CASE( "bitset operator>>=", "[bitset]", test_types )
{
	TestType set;
	set.set( 0 ).set( 1 ).set( 4 ).set( 32 ).set( 33 );

	SECTION( "Shift small" )
	{
		set >>= 10;
		check_only_these_set( set, index_array<22, 23>() );
	}
	SECTION( "Shift large" )
	{
		set >>= 33;
		check_only_these_set( set, index_array<0>() );
	}
}

TEMPLATE_LIST_TEST_CASE( "bitset operator<<", "[bitset]", test_types )
{
	TestType set;
	set.set( 0 ).set( 1 ).set( 4 ).set( 32 ).set( 33 );

	check_only_these_set( set << 10, index_array<10, 11, 14>() );

	check_only_these_set( set << 33, index_array<33>() );
}

TEMPLATE_LIST_TEST_CASE( "bitset operator>>", "[bitset]", test_types )
{
	TestType set;
	set.set( 0 ).set( 1 ).set( 4 ).set( 32 ).set( 33 );

	check_only_these_set( set >> 10, index_array<22, 23>() );

	check_only_these_set( set >> 33, index_array<0>() );
}

TEMPLATE_LIST_TEST_CASE( "Bitset, to string, result matches", "[bitset]", test_types )
{
	constexpr auto set_indices = index_array<0, 1, 4, 32, 33>();
	constexpr const char set_char = 'a';
	constexpr const char unset_char = '*';
	const std::string expected = make_string_for_bits( set_indices, unset_char, set_char );
	const TestType set( expected, unset_char, set_char );

	const std::string str = set.to_string( unset_char, set_char );

	CHECK( expected == str );
}

TEMPLATE_LIST_TEST_CASE( "Bitset, to wide string, result matches", "[bitset]", test_types )
{
	constexpr auto set_indices = index_array<0, 1, 4, 32, 33>();
	constexpr const wchar_t set_char = L'a';
	constexpr const wchar_t unset_char = L'*';
	const std::wstring expected = make_string_for_bits( set_indices, unset_char, set_char );
	const TestType set( expected, unset_char, set_char );

	const std::wstring str = set.to_string( unset_char, set_char );

	CHECK( expected == str );
}

TEMPLATE_LIST_TEST_CASE( "bitset hash", "[bitset]", test_types )
{
	TestType set;
	set.set( 4 ).set( 32 ).set( 33 );

	TestType other;
	other.set( 2 ).set( 16 ).set( 32 );

	using hasher = std::hash<TestType>;

	const std::size_t set_hash = hasher{}( set );
	const std::size_t other_hash = hasher{}( other );

	CHECK( set_hash != other_hash );
}

TEST_CASE( "dynamic bitset equals", "[bitset]" )
{
	mclo::dynamic_bitset<std::uint32_t> set( 32 );
	mclo::dynamic_bitset<std::uint32_t> other( 32 );

	SECTION( "Same size same data" )
	{
		set.set( 4 ).set( 16 );
		other.set( 4 ).set( 16 );

		CHECK( set == other );
	}
	SECTION( "Same size different data" )
	{
		set.set( 4 ).set( 16 );
		other.set( 4 ).set( 20 );

		CHECK_FALSE( set == other );
	}
	SECTION( "Different size same data" )
	{
		set.set( 4 ).set( 16 );
		other.resize( 29 ).set( 4 ).set( 16 );

		CHECK_FALSE( set == other );
	}
	SECTION( "Different size different data" )
	{
		set.set( 4 ).set( 16 );
		other.resize( 29 ).set( 4 ).set( 20 );

		CHECK_FALSE( set == other );
	}
}

TEST_CASE( "Dynamic bitset with custom underlying container", "[bitset]" )
{
	mclo::dynamic_bitset<std::size_t, mclo::small_vector<std::size_t, 4>> set( 4 );
	set.set( 0 ).set( 2 ).set( 3 );

	set.resize( 8 );

	CHECK( set.size() == 8 );
	CHECK( set.count() == 3 );
}

TEST_CASE( "Dynamic bitset from underlying container", "[bitset]" )
{
	const mclo::dynamic_bitset<> set( std::size_t( 10 ), std::vector<std::uint64_t>{ 255 } );

	CHECK( set.size() == 10 );
	CHECK( set.count() == 8 );
}

TEST_CASE( "Dynamic bitset copy from underlying container", "[bitset]" )
{
	const std::vector<std::uint64_t> vec{ 255 };
	const mclo::dynamic_bitset<> set( std::size_t( 10 ), vec );

	CHECK( set.size() == 10 );
	CHECK( set.count() == 8 );
}

TEST_CASE( "bitset constructed from underlying mask, trims unused upper bits", "[bitset]" )
{
	const mclo::bitset<5> bs( static_cast<std::uint8_t>( 0xFF ) );

	CHECK( bs.count() == 5 );
	CHECK( bs.all() );
	CHECK( bs.to_mask() == 0b11111u );
	CHECK( bs.find_first_unset() == mclo::bitset<5>::npos );
}

TEST_CASE( "bitset, construct from mutable storage, interprets packed words rather than booleans", "[bitset]" )
{
	using bits = mclo::bitset<10, std::uint8_t>;
	bits::underlying_container words{ 0x80, 0xfe };

	const bits bs( words );

	CHECK( bs == bits( std::as_const( words ) ) );
	check_only_these_set( bs, index_array<7, 9>() );
}

TEST_CASE( "bitset, construct from a string-like object without size, uses the converted view", "[bitset]" )
{
	CHECK( mclo::bitset<3>( string_like{} ).to_mask() == 5 );
	CHECK( mclo::dynamic_bitset<>( string_like{} ).to_string() == "101" );
}

TEST_CASE( "bitset, construct with identical zero and one characters, zero takes precedence", "[bitset]" )
{
	CHECK( mclo::bitset<3>( "xxx", 'x', 'x' ).none() );
	CHECK( mclo::dynamic_bitset<>( "xxx", 'x', 'x' ).none() );
}

TEST_CASE( "bitset, iterate with an lvalue-only callback, invokes the named callable", "[bitset]" )
{
	std::size_t position = 0;
	mclo::bitset<8> bs;
	bs.set( 5 );

	bs.for_each_set( lvalue_callback{ position } );

	CHECK( position == 5 );
}

TEST_CASE( "dynamic_bitset, move, leaves an empty reusable source", "[bitset]" )
{
	mclo::dynamic_bitset<> source( 65 );
	source.set( 64 );
	const auto expected = source;

	SECTION( "Move construction" )
	{
		const auto destination = std::move( source );
		CHECK( destination == expected );
	}
	SECTION( "Move assignment" )
	{
		mclo::dynamic_bitset<> destination( 3 );
		destination = std::move( source );
		CHECK( destination == expected );
	}
	SECTION( "Self move assignment" )
	{
		MCLO_DISABLE_WARNINGS( MCLO_WARNING_SELF_MOVE )
		source = std::move( source );
		MCLO_RESTORE_WARNINGS
		CHECK( source == expected );
		return;
	}

	REQUIRE( source.size() == 0 );
	CHECK( source.underlying().empty() );
	CHECK( source.all() );
	CHECK( source.resize( 65 ).none() );
}

TEST_CASE(
	"dynamic_bitset with unequal PMR resources, assignment fails, storage and size remain consistent", "[bitset]"
)
{
	using bits = mclo::dynamic_bitset<unsigned, std::pmr::vector<unsigned>>;
	test::failing_memory_resource resource;
	std::pmr::vector<unsigned> words( &resource );
	words.push_back( 1 );
	bits destination( 5, std::move( words ) );
	bits source( 1024 );
	source.set();
	resource.m_remaining = 0;

	SECTION( "Copy assignment" )
	{
		CHECK_THROWS_AS( destination = source, std::bad_alloc );
		CHECK( source.all() );
		CHECK( source.size() == 1024 );
	}
	SECTION( "Move assignment" )
	{
		CHECK_THROWS_AS( destination = std::move( source ), std::bad_alloc );
		CHECK( source.size() == 0 );
		CHECK( source.underlying().empty() );
	}

	CHECK( destination.size() == 0 );
	CHECK( destination.underlying().empty() );
	resource.m_remaining = 1;
	CHECK( destination.resize( 5 ).none() );
}

TEST_CASE( "dynamic_bitset with nonzero default insertion, growth, zeroes new words", "[bitset]" )
{
	mclo::dynamic_bitset<unsigned, std::vector<unsigned, test::nonzero_allocator<unsigned>>> bs( 5 );
	CHECK( bs.none() );

	bs.set( 3 ).resize( 70 );

	check_only_these_set( bs, index_array<3>() );
}

TEST_CASE( "dynamic_bitset with narrow size, oversized range or string, throws before narrowing", "[bitset]" )
{
	using bits = mclo::dynamic_bitset<std::uint8_t, test::narrow_storage>;

	CHECK_THROWS_AS( bits( std::views::iota( 0, 256 ) ), std::length_error );
	CHECK_THROWS_AS( bits( std::string( 256, 'x' ) ), std::length_error );
	CHECK( bits( std::string( 255, '1' ) ).count() == 255 );
}

TEST_CASE( "dynamic_bitset, shrink then grow via resize, trims stale bits", "[bitset]" )
{
	mclo::dynamic_bitset<std::uint8_t> bs( 16 );
	bs.set();

	bs.resize( 5 );
	CHECK( bs.count() == 5 );
	CHECK( bs.all() );
	CHECK( bs.find_first_set( 5 ) == mclo::dynamic_bitset<std::uint8_t>::npos );

	bs.resize( 16 );
	CHECK( bs.count() == 5 );
	CHECK_FALSE( bs.test( 5 ) );
	CHECK_FALSE( bs.test( 15 ) );
}

TEST_CASE( "empty dynamic_bitset, shifts/set/reset/equality, are safe", "[bitset]" )
{
	mclo::dynamic_bitset<> a;
	mclo::dynamic_bitset<> b;

	a.set();
	a.reset();
	a <<= 3;
	a >>= 3;

	CHECK( a == b );
	CHECK( a.find_first_set() == mclo::dynamic_bitset<>::npos );
	CHECK( a.find_first_unset() == mclo::dynamic_bitset<>::npos );
}

TEST_CASE( "bitset, find_first_unset with start_pos >= size, returns npos", "[bitset]" )
{
	mclo::bitset<10, std::uint8_t> bs;
	bs.set( 9 );

	CHECK( bs.find_first_unset( 10 ) == mclo::bitset<10, std::uint8_t>::npos );
	CHECK( bs.find_first_unset( 16 ) == mclo::bitset<10, std::uint8_t>::npos );
	CHECK( bs.find_first_set( 10 ) == mclo::bitset<10, std::uint8_t>::npos );
}

TEST_CASE( "dynamic_bitset mismatched sizes, bitwise &= |= ^=, trim and zero upper words", "[bitset]" )
{
	mclo::dynamic_bitset<std::uint8_t> small( 5 );
	mclo::dynamic_bitset<std::uint8_t> big( 16 );
	big.set();

	small |= big;
	CHECK( small.count() == 5 );
	CHECK( small.all() );

	small.reset();
	small ^= big;
	CHECK( small.count() == 5 );
	CHECK( small.all() );

	big &= small;
	CHECK( big.count() == 5 );
	CHECK_FALSE( big.test( 8 ) );
}

static_assert( !std::is_convertible_v<std::vector<std::size_t>, mclo::dynamic_bitset<>> );
static_assert( noexcept( std::declval<const mclo::bitset<16>&>() & std::declval<const mclo::bitset<16>&>() ) );
static_assert(
	!noexcept( std::declval<const mclo::dynamic_bitset<>&>() & std::declval<const mclo::dynamic_bitset<>&>() )
);
static_assert( !noexcept( std::declval<const mclo::dynamic_bitset<>&>() << std::size_t{ 1 } ) );

TEST_CASE( "bitset and dynamic_bitset, construct from string literal, parses zero and one characters", "[bitset]" )
{
	const mclo::bitset<8> fixed_zeros( "00000000" );
	CHECK( fixed_zeros.none() );
	CHECK( fixed_zeros.count() == 0 );

	const mclo::bitset<8> fixed_bits( "10100101" );
	CHECK( fixed_bits.to_mask() == 0b10100101u );

	const mclo::dynamic_bitset<> dyn_zeros( "0000" );
	CHECK( dyn_zeros.size() == 4 );
	CHECK( dyn_zeros.none() );

	const mclo::dynamic_bitset<> dyn_bits( "1010" );
	CHECK( dyn_bits.size() == 4 );
	CHECK( dyn_bits.count() == 2 );
	CHECK_FALSE( dyn_bits.test( 0 ) );
	CHECK( dyn_bits.test( 1 ) );
	CHECK_FALSE( dyn_bits.test( 2 ) );
	CHECK( dyn_bits.test( 3 ) );
}

TEST_CASE(
	"dynamic_bitset constructed from oversized underlying container, truncates extra words and trims bits", "[bitset]"
)
{
	const std::vector<std::uint64_t> raw{ 0xFF, 0xFF, 0xFF };
	const mclo::dynamic_bitset<std::uint64_t> bs( 5, raw );

	CHECK( bs.size() == 5 );
	CHECK( bs.underlying().size() == 1 );
	CHECK( bs.count() == 5 );
	CHECK( bs.all() );

	std::vector<std::size_t> visited;
	bs.for_each_set( [ & ]( const std::size_t idx ) { visited.push_back( idx ); } );
	CHECK_THAT( visited, RangeEquals( std::vector<std::size_t>{ 0, 1, 2, 3, 4 } ) );
}
