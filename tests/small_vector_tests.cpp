#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_all.hpp>

#include "test_alignment.hpp"
#include "test_iterators.hpp"
#include "test_lifetime.hpp"

#include "mclo/container/small_vector.hpp"
#include "mclo/container/span.hpp"
#include "mclo/debug/asan.hpp"

#include <array>
#include <ranges>
#include <sstream>

using namespace Catch::Matchers;

namespace
{
	struct incomplete;
	static_assert( requires( const mclo::small_vector_base<incomplete>& vec ) { vec.size(); } );

	template <bool Explicit>
	struct throwing_conversion
	{
		explicit( Explicit ) throwing_conversion( const int v )
			: value( v )
		{
			if ( v == 9 )
			{
				throw std::invalid_argument( "Invalid value" );
			}
		}

		int value;
	};

	struct throwing_move_only
	{
		explicit throwing_move_only( const int v ) noexcept
			: value( v )
		{
		}
		throwing_move_only( throwing_move_only&& other ) noexcept( false )
			: value( std::exchange( other.value, -1 ) )
		{
		}
		throwing_move_only& operator=( throwing_move_only&& ) = default;

		int value;
	};

	using move_only_vector = mclo::small_vector<throwing_move_only, 1>;
	static_assert( !std::is_copy_constructible_v<move_only_vector> );
	static_assert( !std::is_copy_assignable_v<move_only_vector> );
	static_assert( std::is_nothrow_move_assignable_v<mclo::small_vector<int, 4>> );
}

struct MoveFromTester
{
	MoveFromTester() noexcept = default;
	explicit MoveFromTester( const int value ) noexcept
		: mValue( value )
	{
	}

	MoveFromTester( MoveFromTester&& other ) noexcept
		: mValue( other.mValue )
	{
		other.mWasMoved = true;
	}

	MoveFromTester& operator=( MoveFromTester&& other ) noexcept
	{
		other.mWasMoved = true;
		mWasMoved = false;
		mValue = other.mValue;
		return *this;
	}

	[[nodiscard]] constexpr auto operator<=>( const MoveFromTester& other ) const noexcept
	{
		return mValue <=> other.mValue;
	}
	[[nodiscard]] constexpr bool operator==( const MoveFromTester& other ) const noexcept
	{
		return mValue == other.mValue;
	}

	int mValue = 0;
	bool mWasMoved = false;
};

using EmptyArray = std::array<int, 0>;

void _expectVectorEmpty( const mclo::small_vector_base<int>& vec )
{
	CHECK( vec.empty() );
	CHECK( 0u == vec.size() );
	CHECK_THAT( vec, RangeEquals( EmptyArray{} ) );
	CHECK_THROWS_AS( vec.at( 0 ), std::out_of_range );
}

static_assert( std::is_convertible_v<mclo::small_vector<int, 40>&, mclo::small_vector_base<int>&> );
static_assert( std::is_convertible_v<mclo::small_vector<int, 40>&, const mclo::small_vector_base<int>&> );
static_assert( std::is_convertible_v<const mclo::small_vector<int, 40>&, const mclo::small_vector_base<int>&> );
static_assert( !std::is_convertible_v<const mclo::small_vector<int, 40>&, mclo::small_vector_base<int>&> );

static_assert( std::is_convertible_v<mclo::small_vector<int, 40>&, mclo::span<int>> );
static_assert( std::is_convertible_v<mclo::small_vector<int, 40>&, mclo::span<const int>> );
static_assert( std::is_convertible_v<const mclo::small_vector<int, 40>&, mclo::span<const int>> );
static_assert( !std::is_convertible_v<const mclo::small_vector<int, 40>&, mclo::span<int>> );

TEST_CASE( "SmallVector_DefaultConstructed_IsEmpty", "[small_vector]" )
{
	const mclo::small_vector<int, 4> vec;

	_expectVectorEmpty( vec );
	CHECK( 4u == vec.capacity() );
}

TEST_CASE( "small_vector with deleted element move assignment, assign a brace list, copies directly", "[small_vector]" )
{
	struct element
	{
		element() = default;
		element( const element& ) = default;
		element( element&& ) = default;
		element& operator=( const element& ) = default;
		element& operator=( element&& ) = delete;
		int value = 0;
	};
	mclo::small_vector<element, 2> vec( 1 );
	element item;
	item.value = 42;

	auto& result = ( vec = { item, item } );

	CHECK( &result == &vec );
	REQUIRE( vec.size() == 2 );
	CHECK( vec.front().value == 42 );
	CHECK( vec.back().value == 42 );
}

TEST_CASE( "SmallVector_CopyAssignment_IsCorrect", "[small_vector]" )
{
	const std::initializer_list<int> initList{ 4, 9, 10, 16, 1 };
	const mclo::small_vector<int, 4> vec( initList );
	mclo::small_vector<int, 4> vec2( 6 );

	vec2 = vec;

	CHECK_THAT( vec, RangeEquals( initList ) );
	CHECK_THAT( vec2, RangeEquals( initList ) );
	CHECK( vec == vec2 );
	CHECK( vec.data() != vec2.data() );
}

TEST_CASE( "SmallVector_MoveAssignmentInBufferSameOrSmaller_IsCorrect", "[small_vector]" )
{
	const std::initializer_list<int> initList{ 4, 9 };
	mclo::small_vector<int, 4> vec( initList );
	mclo::small_vector<int, 4> vec2( 4 );
	const int* const vec2OriginalData = vec2.data();

	vec2 = std::move( vec );

	_expectVectorEmpty( vec );
	CHECK_THAT( vec2, RangeEquals( initList ) );
	CHECK( vec.data() != vec2.data() );
	CHECK( vec2OriginalData == vec2.data() );
}

TEST_CASE( "SmallVector_MoveAssignmentInBufferLarger_IsCorrect", "[small_vector]" )
{
	const std::initializer_list<int> initList{ 4, 9, 10, 16 };
	mclo::small_vector<int, 4> vec( initList );
	mclo::small_vector<int, 4> vec2( 2 );
	const int* const vec2OriginalData = vec2.data();

	vec2 = std::move( vec );

	_expectVectorEmpty( vec );
	CHECK_THAT( vec2, RangeEquals( initList ) );
	CHECK( vec.data() != vec2.data() );
	CHECK( vec2OriginalData == vec2.data() );
}

TEST_CASE( "SmallVector_MoveAssignmentOutOfBuffer_IsCorrect", "[small_vector]" )
{
	const std::initializer_list<int> initList{ 4, 9, 10, 16, 1 };
	mclo::small_vector<int, 4> vec( initList );
	mclo::small_vector<int, 4> vec2( 6 );
	const int* const vecOriginalData = vec.data();

	vec2 = std::move( vec );

	_expectVectorEmpty( vec );
	CHECK_THAT( vec2, RangeEquals( initList ) );
	CHECK( vec.data() != vec2.data() );
	CHECK( vecOriginalData == vec2.data() );
}

TEST_CASE( "SmallVector_ConstructorResize_IsCorrect", "[small_vector]" )
{
	const mclo::small_vector<int, 4> vec( 3 );

	CHECK( 3u == vec.size() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 0, 0, 0 } ) ) );
}

TEST_CASE( "SmallVector_ConstructorResizeInitValue_IsCorrect", "[small_vector]" )
{
	const mclo::small_vector<int, 4> vec( 3, 8 );

	CHECK( 3u == vec.size() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 8, 8, 8 } ) ) );
}

TEST_CASE( "SmallVector_ConstructorInitializerList_IsCorrect", "[small_vector]" )
{
	const mclo::small_vector<int, 4> vec{ 4, 9, 10, 16, 1 };

	CHECK( 5u == vec.size() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 4, 9, 10, 16, 1 } ) ) );
}

TEST_CASE( "small_vector, range distance exceeds size_t, rejects before narrowing", "[small_vector]" )
{
	const auto it = std::views::iota( std::uint64_t{ 0 } ).begin();
	using difference_type = std::iter_difference_t<decltype( it )>;
	if constexpr ( std::numeric_limits<difference_type>::digits > std::numeric_limits<std::size_t>::digits )
	{
		const auto count = static_cast<difference_type>( std::numeric_limits<std::size_t>::max() ) + 1;
		const std::counted_iterator first{ it, count };
		const std::counted_iterator last{ it, difference_type{ 0 } };
		using vector = mclo::small_vector<std::uint64_t, 2>;
		vector vec{ 1, 2 };

		CHECK_THROWS_AS( vector( first, last ), std::length_error );
		CHECK_THROWS_AS( vec.assign( first, last ), std::length_error );
		CHECK_THROWS_AS( vec.insert( vec.begin(), first, last ), std::length_error );
		CHECK_THAT( vec, RangeEquals( { 1u, 2u } ) );
	}
}

TEST_CASE( "SmallVector_ConstructorIterators_IsCorrect", "[small_vector]" )
{
	constexpr std::array arr{ 4, 9, 10, 16, 1 };
	const mclo::small_vector<int, 4> vec( arr.begin(), arr.end() );

	CHECK( 5u == vec.size() );
	CHECK_THAT( vec, RangeEquals( arr ) );
}

TEST_CASE( "SmallVector_PushBackLValue_HasObject", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec;
	const int value = 2;

	const int& ref = vec.push_back( value );

	CHECK_FALSE( vec.empty() );
	CHECK( 1u == vec.size() );
	REQUIRE( vec.data() );
	CHECK( value == *vec.data() );
	CHECK( value == vec.front() );
	CHECK( value == vec.back() );
	CHECK( value == vec[ 0 ] );
	CHECK( value == vec.at( 0 ) );
	CHECK_THAT( vec, RangeEquals( std::array{ value } ) );
	CHECK( &ref == vec.data() );
}

TEST_CASE( "SmallVector_PushBackRValue_HasObjectMoved", "[small_vector]" )
{
	mclo::small_vector<MoveFromTester, 4> vec;
	const int value = 2;
	MoveFromTester tester( value );
	REQUIRE_FALSE( tester.mWasMoved );

	const MoveFromTester& ref = vec.push_back( std::move( tester ) );

	CHECK( tester.mWasMoved );
	CHECK_FALSE( vec.empty() );
	CHECK( 1u == vec.size() );
	REQUIRE( vec.data() );
	CHECK( value == vec.data()->mValue );
	CHECK( value == vec.front().mValue );
	CHECK( value == vec.back().mValue );
	CHECK( value == vec[ 0 ].mValue );
	CHECK( value == vec.at( 0 ).mValue );
	CHECK_THAT( vec, RangeEquals( std::array{ MoveFromTester( value ) } ) );
	CHECK( &ref == vec.data() );
}

TEST_CASE( "SmallVector_EmplaceBack_HasObject", "[small_vector]" )
{
	mclo::small_vector<MoveFromTester, 4> vec;
	const int value = 2;

	const MoveFromTester& ref = vec.emplace_back( value );

	CHECK_FALSE( vec.empty() );
	CHECK( 1u == vec.size() );
	REQUIRE( vec.data() );
	CHECK( value == vec.data()->mValue );
	CHECK( value == vec.front().mValue );
	CHECK( value == vec.back().mValue );
	CHECK( value == vec[ 0 ].mValue );
	CHECK( value == vec.at( 0 ).mValue );
	CHECK_THAT( vec, RangeEquals( std::array{ MoveFromTester( value ) } ) );
	CHECK( &ref == vec.data() );
}

TEST_CASE( "SmallVector_EmplaceBackMultipleInBuffer_HasObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec;

	vec.emplace_back( 1 );
	vec.emplace_back( 2 );
	vec.emplace_back( 3 );
	vec.emplace_back( 4 );

	CHECK_FALSE( vec.empty() );
	CHECK( 4u == vec.size() );
	REQUIRE( vec.data() );
	CHECK( 1 == *vec.data() );
	CHECK( 1 == vec.front() );
	CHECK( 4 == vec.back() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 1, 2, 3, 4 } ) ) );
	for ( std::uint32_t i = 0; i < vec.size(); ++i )
	{
		const int next = i + 1;
		CHECK( next == vec[ i ] );
		CHECK( next == vec.at( i ) );
		CHECK( &vec[ i ] == vec.data() + i );
	}
}

TEST_CASE( "SmallVector_EmplaceBackMultipleOutOfBuffer_HasObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec;

	vec.emplace_back( 1 );
	vec.emplace_back( 2 );
	vec.emplace_back( 3 );
	vec.emplace_back( 4 );
	vec.emplace_back( 5 );
	vec.emplace_back( 6 );

	CHECK_FALSE( vec.empty() );
	CHECK( 6u == vec.size() );
	REQUIRE( vec.data() );
	CHECK( 1 == *vec.data() );
	CHECK( 1 == vec.front() );
	CHECK( 6 == vec.back() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 1, 2, 3, 4, 5, 6 } ) ) );
	for ( std::uint32_t i = 0; i < vec.size(); ++i )
	{
		const int next = i + 1;
		CHECK( next == vec[ i ] );
		CHECK( next == vec.at( i ) );
		CHECK( &vec[ i ] == vec.data() + i );
	}
}

TEST_CASE( "SmallVector_ReserveOnEmpty_IsEmpty", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec;

	vec.reserve( 8 );

	_expectVectorEmpty( vec );
	CHECK( vec.capacity() >= 8u );
}

TEST_CASE( "SmallVector_ReserveMoreNonEmpty_SameObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec{ 1, 2 };

	vec.reserve( 8 );

	CHECK_FALSE( vec.empty() );
	CHECK( 2u == vec.size() );
	CHECK( vec.capacity() >= 8u );
	REQUIRE( vec.data() );
	CHECK( 1 == *vec.data() );
	CHECK( 1 == vec.front() );
	CHECK( 2 == vec.back() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 1, 2 } ) ) );
}

TEST_CASE( "SmallVector_ReserveLessNonEmpty_IsNoop", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec;
	vec.reserve( 8 );
	vec.push_back( 1 );
	vec.push_back( 2 );

	vec.reserve( 2 );

	CHECK_FALSE( vec.empty() );
	CHECK( 2u == vec.size() );
	CHECK( vec.capacity() >= 8u );
	REQUIRE( vec.data() );
	CHECK( 1 == *vec.data() );
	CHECK( 1 == vec.front() );
	CHECK( 2 == vec.back() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 1, 2 } ) ) );
}

TEST_CASE( "SmallVector_ResizeMore_Grows", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec;

	vec.resize( 8 );

	CHECK_FALSE( vec.empty() );
	CHECK( 8u == vec.size() );
	CHECK( vec.capacity() >= 8u );
	REQUIRE( vec.data() );
	CHECK( 0 == *vec.data() );
	CHECK( 0 == vec.front() );
	CHECK( 0 == vec.back() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 0, 0, 0, 0, 0, 0, 0, 0 } ) ) );
}

TEST_CASE( "SmallVector_ResizeLess_Shrinks", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec( 8 );

	vec.resize( 2 );

	CHECK_FALSE( vec.empty() );
	CHECK( 2u == vec.size() );
	CHECK( vec.capacity() >= 8u );
	REQUIRE( vec.data() );
	CHECK( 0 == *vec.data() );
	CHECK( 0 == vec.front() );
	CHECK( 0 == vec.back() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 0, 0 } ) ) );
}

TEST_CASE( "SmallVector_ResizeFillValueMore_Grows", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec;

	vec.resize( 8, 42 );

	CHECK_FALSE( vec.empty() );
	CHECK( 8u == vec.size() );
	CHECK( vec.capacity() >= 8u );
	REQUIRE( vec.data() );
	CHECK( 42 == *vec.data() );
	CHECK( 42 == vec.front() );
	CHECK( 42 == vec.back() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 42, 42, 42, 42, 42, 42, 42, 42 } ) ) );
}

TEST_CASE( "SmallVector_ResizeFillValueLess_Shrinks", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec( 8 );

	vec.resize( 2, 42 );

	CHECK_FALSE( vec.empty() );
	CHECK( 2u == vec.size() );
	CHECK( vec.capacity() >= 8u );
	REQUIRE( vec.data() );
	CHECK( 0 == *vec.data() );
	CHECK( 0 == vec.front() );
	CHECK( 0 == vec.back() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 0, 0 } ) ) );
}

TEST_CASE( "SmallVector_ShrinkToFitInternal_Noop", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec{ 1 };

	vec.shrink_to_fit();

	CHECK( 4u == vec.capacity() );
}

TEST_CASE( "SmallVector_ShrinkToFitExternal_Shrinks", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec{ 1, 2, 3, 4, 5, 6, 7, 8 };
	vec.erase( vec.begin(), vec.begin() + 3 ); // size 5 > inline capacity 4

	vec.shrink_to_fit();
	CHECK( 5u == vec.capacity() );

	vec.erase( vec.begin(), vec.begin() + 2 ); // size 3 <= inline capacity 4
	vec.shrink_to_fit();
	CHECK( 4u == vec.capacity() );
}

// I did try to test that push_back after resize( max_size() ) throws but that just crashes for using so much
// memory anyway

TEST_CASE( "SmallVector_EmplaceOneAtEnd_HasObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec{ 1, 2, 3, 4, 5 };

	const auto it = vec.emplace( vec.end(), 6 );

	CHECK_FALSE( vec.empty() );
	CHECK( 6u == vec.size() );
	REQUIRE( vec.data() );
	CHECK( 1 == *vec.data() );
	CHECK( 1 == vec.front() );
	CHECK( 6 == vec.back() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 1, 2, 3, 4, 5, 6 } ) ) );
	CHECK( 6 == *it );
	CHECK( vec.end() - 1 == it );
	for ( std::uint32_t i = 0; i < vec.size(); ++i )
	{
		const int next = i + 1;
		CHECK( next == vec[ i ] );
		CHECK( next == vec.at( i ) );
		CHECK( &vec[ i ] == vec.data() + i );
	}
}

TEST_CASE( "SmallVector_EmplaceOneAtStart_HasObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec{ 1, 2, 3, 4, 5 };

	const auto it = vec.emplace( vec.begin(), 6 );

	CHECK_FALSE( vec.empty() );
	CHECK( 6u == vec.size() );
	REQUIRE( vec.data() );
	CHECK( 6 == *vec.data() );
	CHECK( 6 == vec.front() );
	CHECK( 5 == vec.back() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 6, 1, 2, 3, 4, 5 } ) ) );
	CHECK( 6 == *it );
	CHECK( vec.begin() == it );
}

TEST_CASE( "small_vector with spare capacity, emplace at end, bypasses overloaded address-of", "[small_vector]" )
{
	struct element
	{
		element* operator&() = delete;
	};
	mclo::small_vector<element, 2> vec;

	const auto it = vec.emplace( vec.end() );

	CHECK( it == vec.begin() );
}

TEST_CASE( "SmallVector_EmplaceOneAtEndReallocate_HasObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec{ 1, 2, 3, 4 };

	const auto it = vec.emplace( vec.end(), 6 );

	CHECK_FALSE( vec.empty() );
	CHECK( 5u == vec.size() );
	REQUIRE( vec.data() );
	CHECK( 1 == *vec.data() );
	CHECK( 1 == vec.front() );
	CHECK( 6 == vec.back() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 1, 2, 3, 4, 6 } ) ) );
	CHECK( 6 == *it );
	CHECK( vec.end() - 1 == it );
}

TEST_CASE( "SmallVector_EmplaceOneAtStartReallocate_HasObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec{ 1, 2, 3, 4 };

	const auto it = vec.emplace( vec.begin(), 6 );

	CHECK_FALSE( vec.empty() );
	CHECK( 5u == vec.size() );
	REQUIRE( vec.data() );
	CHECK( 6 == *vec.data() );
	CHECK( 6 == vec.front() );
	CHECK( 4 == vec.back() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 6, 1, 2, 3, 4 } ) ) );
	CHECK( 6 == *it );
	CHECK( vec.begin() == it );
}

TEST_CASE( "SmallVector_InsertCountZero_Noop", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec{ 1, 2, 3, 4 };

	const auto it = vec.insert( vec.begin(), 0, 6 );

	CHECK_FALSE( vec.empty() );
	CHECK( 4u == vec.size() );
	REQUIRE( vec.data() );
	CHECK( 1 == *vec.data() );
	CHECK( 1 == vec.front() );
	CHECK( 4 == vec.back() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 1, 2, 3, 4 } ) ) );
	CHECK( vec.begin() == it );
}

TEST_CASE( "SmallVector_InsertCountReallocate_HasObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec{ 1, 2, 3, 4 };

	const auto it = vec.insert( vec.begin(), 3, 6 );

	CHECK_FALSE( vec.empty() );
	CHECK( 7u == vec.size() );
	REQUIRE( vec.data() );
	CHECK( 6 == *vec.data() );
	CHECK( 6 == vec.front() );
	CHECK( 4 == vec.back() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 6, 6, 6, 1, 2, 3, 4 } ) ) );
	CHECK( vec.begin() == it );
}

TEST_CASE( "SmallVector_InsertCountAsOneAtEnd_HasObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec{ 1, 2, 3 };

	const auto it = vec.insert( vec.end(), 1, 6 );

	CHECK_FALSE( vec.empty() );
	CHECK( 4u == vec.size() );
	REQUIRE( vec.data() );
	CHECK( 1 == *vec.data() );
	CHECK( 1 == vec.front() );
	CHECK( 6 == vec.back() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 1, 2, 3, 6 } ) ) );
	CHECK( vec.end() - 1 == it );
}

TEST_CASE( "SmallVector_InsertCountAtEnd_HasObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec;
	vec.reserve( 8 );
	vec.emplace_back( 1 );
	vec.emplace_back( 2 );
	vec.emplace_back( 3 );
	vec.emplace_back( 4 );
	vec.emplace_back( 5 );

	const auto it = vec.insert( vec.end(), 3, 6 );

	CHECK_FALSE( vec.empty() );
	CHECK( 8u == vec.size() );
	REQUIRE( vec.data() );
	CHECK( 1 == *vec.data() );
	CHECK( 1 == vec.front() );
	CHECK( 6 == vec.back() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 1, 2, 3, 4, 5, 6, 6, 6 } ) ) );
	CHECK( vec.end() - 3 == it );
}

TEST_CASE( "SmallVector_InsertCountAtStart_HasObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec;
	vec.reserve( 8 );
	vec.emplace_back( 1 );
	vec.emplace_back( 2 );
	vec.emplace_back( 3 );
	vec.emplace_back( 4 );
	vec.emplace_back( 5 );

	const auto it = vec.insert( vec.begin(), 3, 6 );

	CHECK_FALSE( vec.empty() );
	CHECK( 8u == vec.size() );
	REQUIRE( vec.data() );
	CHECK( 6 == *vec.data() );
	CHECK( 6 == vec.front() );
	CHECK( 5 == vec.back() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 6, 6, 6, 1, 2, 3, 4, 5 } ) ) );
	CHECK( vec.begin() == it );
}

TEST_CASE( "SmallVector_InsertRangeAtEndReallocates_HasObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec{ 5, 4 };
	constexpr std::array ar{ 1, 2, 3, 2, 1 };

	const auto it = vec.insert( vec.end(), ar.begin(), ar.end() );

	CHECK( 7u == vec.size() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 5, 4, 1, 2, 3, 2, 1 } ) ) );
	CHECK( vec.begin() + 2 == it );
}

TEST_CASE( "SmallVector_InsertRangeAtStartReallocates_HasObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec{ 5, 4 };
	constexpr std::array ar{ 1, 2, 3, 2, 1 };

	const auto it = vec.insert( vec.begin(), ar.begin(), ar.end() );

	CHECK( 7u == vec.size() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 1, 2, 3, 2, 1, 5, 4 } ) ) );
	CHECK( vec.begin() == it );
}

TEST_CASE( "SmallVector_InsertRangeAtEndNoAlloc_HasObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec{ 5, 4 };
	constexpr std::array ar{ 1, 2 };

	const auto it = vec.insert( vec.end(), ar.begin(), ar.end() );

	CHECK( 4u == vec.size() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 5, 4, 1, 2 } ) ) );
	CHECK( vec.begin() + 2 == it );
}

TEST_CASE( "SmallVector_InsertRangeAtStartNoAlloc_HasObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec{ 5, 4 };
	constexpr std::array ar{ 1, 2 };

	const auto it = vec.insert( vec.begin(), ar.begin(), ar.end() );

	CHECK( 4u == vec.size() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 1, 2, 5, 4 } ) ) );
	CHECK( vec.begin() == it );
}

TEST_CASE( "SmallVector_InsertInputIteratorEmptyRange_HasObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec{ 5, 4 };

	const auto it = vec.insert( vec.begin(), std::istream_iterator<int>(), std::istream_iterator<int>() );

	CHECK( 2u == vec.size() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 5, 4 } ) ) );
	CHECK( vec.begin() == it );
}

TEST_CASE( "SmallVector_InsertInputIteratorValidRange_HasObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec{ 5, 4 };
	std::istringstream stream( "1 23 45 99 13" );

	const auto it = vec.insert( vec.begin(), std::istream_iterator<int>( stream ), std::istream_iterator<int>() );

	CHECK( 7u == vec.size() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 1, 23, 45, 99, 13, 5, 4 } ) ) );
	CHECK( vec.begin() == it );
}

TEST_CASE(
	"small_vector, single-pass insertion runs out of memory after overflow, preserves storage", "[small_vector]"
)
{
	struct element
	{
		explicit element( const int v )
			: value( v )
		{
			if ( value == 4 )
			{
				throw std::bad_alloc();
			}
		}
		int value;
	};
	mclo::small_vector<element, 2> vec;
	vec.emplace_back( 1 );
	const auto original = vec.data();
	std::istringstream stream( "2 3 4" );
	using iterator = std::istream_iterator<int>;

	CHECK_THROWS_AS( vec.insert( vec.begin(), iterator{ stream }, iterator{} ), std::bad_alloc );

	CHECK( vec.data() == original );
	CHECK( vec.capacity() == 2 );
	REQUIRE( vec.size() == 1 );
	CHECK( vec.front().value == 1 );
}

TEST_CASE(
	"small_vector, insert forward range with explicit conversion, constructs and moves values", "[small_vector]"
)
{
	mclo::small_vector<MoveFromTester, 6> vec;
	vec.emplace_back( 3 );
	vec.emplace_back( 5 );
	const std::array source{ 1, 2, 4 };

	vec.insert( vec.begin(), source.begin(), source.begin() + 1 );
	vec.insert( vec.begin() + 1, source.begin() + 1, source.begin() + 2 );
	vec.insert( vec.begin() + 3, source.begin() + 2, source.end() );

	REQUIRE( vec.size() == 5 );
	for ( int i = 0; i < 5; ++i )
	{
		CHECK( vec[ i ].mValue == i + 1 );
	}
}

TEMPLATE_TEST_CASE(
	"small_vector with spare capacity, forward range conversion throws, preserves original sequence",
	"[small_vector]",
	throwing_conversion<true>,
	throwing_conversion<false>
)
{
	mclo::small_vector<TestType, 4> vec;
	vec.emplace_back( 1 );
	vec.emplace_back( 2 );
	const auto original = vec.data();
	std::array source{ 3, 9 };

	CHECK_THROWS_AS( vec.insert( vec.begin(), source.begin(), source.end() ), std::invalid_argument );

	CHECK( vec.data() == original );
	REQUIRE( vec.size() == 2 );
	CHECK( vec[ 0 ].value == 1 );
	CHECK( vec[ 1 ].value == 2 );

	source[ 1 ] = 4;
	const auto pos = vec.insert( vec.begin() + 1, source.begin(), source.end() );
	CHECK( pos == original + 1 );
	REQUIRE( vec.size() == 4 );
	CHECK( vec[ 0 ].value == 1 );
	CHECK( vec[ 1 ].value == 3 );
	CHECK( vec[ 2 ].value == 4 );
	CHECK( vec[ 3 ].value == 2 );
}

TEST_CASE( "SmallVector_InsertInitializerListAtEndReallocates_HasObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec{ 5, 4 };

	const auto it = vec.insert( vec.end(), { 1, 2, 3, 2, 1 } );

	CHECK( 7u == vec.size() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 5, 4, 1, 2, 3, 2, 1 } ) ) );
	CHECK( vec.begin() + 2 == it );
}

TEST_CASE( "SmallVector_InsertInitializerListAtStartReallocates_HasObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec{ 5, 4 };

	const auto it = vec.insert( vec.begin(), { 1, 2, 3, 2, 1 } );

	CHECK( 7u == vec.size() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 1, 2, 3, 2, 1, 5, 4 } ) ) );
	CHECK( vec.begin() == it );
}

TEST_CASE( "SmallVector_InsertInitializerListAtEndNoAlloc_HasObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec{ 5, 4 };

	const auto it = vec.insert( vec.end(), { 1, 2 } );

	CHECK( 4u == vec.size() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 5, 4, 1, 2 } ) ) );
	CHECK( vec.begin() + 2 == it );
}

TEST_CASE( "SmallVector_InsertInitializerListAtStartNoAlloc_HasObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec{ 5, 4 };

	const auto it = vec.insert( vec.begin(), { 1, 2 } );

	CHECK( 4u == vec.size() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 1, 2, 5, 4 } ) ) );
	CHECK( vec.begin() == it );
}

TEST_CASE( "SmallVector_PopBackNotEmpty_RemovesLast", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec{ 5, 2 };

	vec.pop_back();

	CHECK_FALSE( vec.empty() );
	CHECK( 1u == vec.size() );
	REQUIRE( vec.data() );
	CHECK( 5 == *vec.data() );
	CHECK( 5 == vec.front() );
	CHECK( 5 == vec.back() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 5 } ) ) );
}

TEST_CASE( "SmallVector_Clear_IsEmpty", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec{ 5, 2 };

	vec.clear();

	_expectVectorEmpty( vec );
}

TEST_CASE( "SmallVector_AssignCountOnEmpty_HasObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec;

	vec.assign( 4, 4 );

	CHECK( 4u == vec.size() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 4, 4, 4, 4 } ) ) );
}

TEST_CASE( "SmallVector_AssignCountNotEmpty_OverwritesObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec( 4, 4 );

	vec.assign( 4, 6 );

	CHECK( 4u == vec.size() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 6, 6, 6, 6 } ) ) );
}

TEST_CASE( "SmallVector_AssignLargerCount_GrowsObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec( 4, 4 );

	vec.assign( 8, 6 );

	CHECK( 8u == vec.size() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 6, 6, 6, 6, 6, 6, 6, 6 } ) ) );
}

TEST_CASE( "SmallVector_AssignSmallerCount_ShrinksObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec( 4, 4 );

	vec.assign( 2, 6 );

	CHECK( 2u == vec.size() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 6, 6 } ) ) );
}

TEST_CASE( "SmallVector_AssignRange_OverwritesObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec( 4, 4 );
	constexpr std::array arr{ 1, 2, 3, 4 };

	vec.assign( arr.begin(), arr.end() );

	CHECK( 4u == vec.size() );
	CHECK_THAT( vec, RangeEquals( arr ) );
}

TEST_CASE( "SmallVector_AssignLargerRange_GrowsObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec( 2, 4 );
	constexpr std::array arr{ 1, 2, 3, 4 };

	vec.assign( arr.begin(), arr.end() );

	CHECK( 4u == vec.size() );
	CHECK_THAT( vec, RangeEquals( arr ) );
}

TEST_CASE( "SmallVector_AssignSmallerRange_ShrinksObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec( 4, 4 );
	constexpr std::array arr{ 1, 2 };

	vec.assign( arr.begin(), arr.end() );

	CHECK( 2u == vec.size() );
	CHECK_THAT( vec, RangeEquals( arr ) );
}

TEST_CASE( "SmallVector_AssignRangeOutOfCapacity_ReallocatesObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec;
	constexpr std::array arr{ 1, 2, 3, 4, 5, 6 };

	vec.assign( arr.begin(), arr.end() );

	CHECK( 6u == vec.size() );
	CHECK_THAT( vec, RangeEquals( arr ) );
}

TEST_CASE( "SmallVector_EraseIterator_RemovesObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec{ 1, 2, 3, 4 };

	const auto it = vec.erase( vec.begin() + 2 );

	CHECK( 3u == vec.size() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 1, 2, 4 } ) ) );
	CHECK( 4 == *it );
}

TEST_CASE( "SmallVector_EraseIteratorRange_RemovesObjects", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec{ 1, 2, 3, 4 };

	const auto it = vec.erase( vec.begin() + 1, vec.begin() + 3 );

	CHECK( 2u == vec.size() );
	CHECK_THAT( vec, RangeEquals( ( std::array{ 1, 4 } ) ) );
	CHECK( 4 == *it );
}

TEST_CASE( "SmallVector_SpanConversion_IsSuccess", "[small_vector]" )
{
	const mclo::small_vector<int, 4> vec{ 1, 2, 3, 4 };

	const mclo::span sp = vec;

	CHECK_THAT( sp, RangeEquals( vec ) );
}

TEST_CASE( "SmallVector_SwapLhsLarger_IsSuccess", "[small_vector]" )
{
	const std::initializer_list<int> lhsList{ 1, 2, 3, 4 };
	const std::initializer_list<int> rhsList{ 9, 8, 7 };
	mclo::small_vector<int, 4> lhs{ lhsList };
	mclo::small_vector<int, 4> rhs{ rhsList };

	lhs.swap( rhs );

	CHECK_THAT( rhs, RangeEquals( lhsList ) );
	CHECK_THAT( lhs, RangeEquals( rhsList ) );
}

TEST_CASE( "SmallVector_SwapRhsLarger_IsSuccess", "[small_vector]" )
{
	const std::initializer_list<int> lhsList{ 1, 2, 3 };
	const std::initializer_list<int> rhsList{ 9, 8, 7, 6 };
	mclo::small_vector<int, 4> lhs{ lhsList };
	mclo::small_vector<int, 4> rhs{ rhsList };

	lhs.swap( rhs );

	CHECK_THAT( rhs, RangeEquals( lhsList ) );
	CHECK_THAT( lhs, RangeEquals( rhsList ) );
}

TEST_CASE( "SmallVector_SwapBothExternal_IsSuccess", "[small_vector]" )
{
	const std::initializer_list<int> lhsList{ 1, 2, 3, 4, 5 };
	const std::initializer_list<int> rhsList{ 9, 8, 7, 6, 5 };
	mclo::small_vector<int, 4> lhs{ lhsList };
	mclo::small_vector<int, 4> rhs{ rhsList };

	lhs.swap( rhs );

	CHECK_THAT( rhs, RangeEquals( lhsList ) );
	CHECK_THAT( lhs, RangeEquals( rhsList ) );
}

TEST_CASE( "SmallVector_SwapSame_IsNoop", "[small_vector]" )
{
	const std::initializer_list<int> initList{ 1, 2, 3, 4, 5 };
	mclo::small_vector<int, 4> vec{ initList };

	vec.swap( vec );

	CHECK_THAT( vec, RangeEquals( initList ) );
}

TEST_CASE( "SmallVector_ReverseIterate_IsCorrect", "[small_vector]" )
{
	const mclo::small_vector<int, 4> vec{ 4, 9, 10, 16 };
	mclo::small_vector<int, 4> reversedVec = vec;
	std::reverse( reversedVec.begin(), reversedVec.end() );

	const bool result = std::equal( vec.rbegin(), vec.rend(), reversedVec.begin(), reversedVec.end() );

	CHECK( result );
}

TEST_CASE( "SmallVector_StdEraseOverload_IsCorrect", "[small_vector]" )
{
	mclo::small_vector<int> vec{ 4, 9, 4, 16, 4, 32 };

	const auto countRemoved = std::erase( vec, 4 );

	CHECK( countRemoved == 3 );
	CHECK_THAT( vec, RangeEquals( { 9, 16, 32 } ) );
}

TEST_CASE( "SmallVector_StdEraseIfOverload_IsCorrect", "[small_vector]" )
{
	mclo::small_vector<int> vec{ 4, 9, 4, 16, 4, 32 };

	const auto countRemoved = std::erase_if( vec, []( const int& value ) { return value == 4; } );

	CHECK( countRemoved == 3 );
	CHECK_THAT( vec, RangeEquals( { 9, 16, 32 } ) );
}

// When T is std::byte the two set_data overloads would be identical, so one is constrained away. This asserts the
// specialisation still compiles.
static_assert( std::is_default_constructible_v<mclo::small_vector<std::byte, 4>> );

TEST_CASE( "SmallVector_ByteElementGrowsPastCapacity_ReallocatesObjects", "[small_vector]" )
{
	// Given a byte vector at its internal capacity
	mclo::small_vector<std::byte, 4> vec{ std::byte{ 1 }, std::byte{ 2 }, std::byte{ 3 }, std::byte{ 4 } };
	REQUIRE( 4u == vec.capacity() );

	// Growing past capacity goes through set_data to move onto the heap
	vec.push_back( std::byte{ 5 } );

	CHECK( 5u == vec.size() );
	CHECK( vec.capacity() > 4u );
	CHECK_THAT(
		vec,
		RangeEquals( ( std::array{ std::byte{ 1 }, std::byte{ 2 }, std::byte{ 3 }, std::byte{ 4 }, std::byte{ 5 } } ) )
	);
}

TEST_CASE( "SmallVector_ByteElementMoveAssignExternal_TakesOwnership", "[small_vector]" )
{
	// Given a byte vector whose storage is external (heap allocated)
	const std::initializer_list<std::byte> initList{
		std::byte{ 1 }, std::byte{ 2 }, std::byte{ 3 }, std::byte{ 4 }, std::byte{ 5 }
	};
	mclo::small_vector<std::byte, 4> source{ initList };
	mclo::small_vector<std::byte, 4> dest;

	// Move assignment steals the external buffer via set_data
	dest = std::move( source );

	CHECK( 5u == dest.size() );
	CHECK_THAT( dest, RangeEquals( initList ) );
	CHECK( source.empty() );
	CHECK( source.capacity() == 4u );
}

TEST_CASE( "small_vector of tracked objects, erase single element, destroys removed element", "[small_vector]" )
{
	test::lifetime_counters counters;

	{
		mclo::small_vector<test::tracked_object<>, 4> vec;
		vec.emplace_back( counters );
		vec.emplace_back( counters );
		vec.emplace_back( counters );
		REQUIRE( counters.m_live == 3 );

		vec.erase( vec.begin() + 1 );

		CHECK( vec.size() == 2 );
		CHECK( counters.m_live == 2 );
	}
	CHECK( counters.m_live == 0 );
}

TEST_CASE(
	"small_vector with spare capacity, insert more copies than tail length, preserves displaced elements",
	"[small_vector]"
)
{
	mclo::small_vector<int, 10> vec{ 1, 2 };

	vec.insert( vec.begin(), 5, 99 );

	CHECK_THAT( vec, RangeEquals( { 99, 99, 99, 99, 99, 1, 2 } ) );
}

TEST_CASE( "small_vector of strings, insert self-aliased element, duplicates original value", "[small_vector]" )
{
	mclo::small_vector<std::string, 8> vec{ "alpha", "beta", "gamma" };

	vec.insert( vec.begin(), 2, vec[ 0 ] );

	CHECK_THAT( vec, RangeEquals( std::vector<std::string>{ "alpha", "alpha", "alpha", "beta", "gamma" } ) );
}

TEST_CASE(
	"small_vector, assign from larger pure input iterator range, replaces and appends all elements", "[small_vector]"
)
{
	const std::array source{ 1, 2, 3, 4, 5, 6 };
	mclo::small_vector<int, 4> vec{ 10, 20 };

	vec.assign(
		test::input_iterator<int>{ source.data() }, test::input_iterator<int>{ source.data() + source.size() }
	);

	CHECK_THAT( vec, RangeEquals( source ) );
}

TEST_CASE( "small_vector of overaligned type, grow onto heap, preserves alignment", "[small_vector]" )
{
	mclo::small_vector<test::over_aligned<64>, 1> vec;

	for ( int i = 0; i < 6; ++i )
	{
		vec.emplace_back();
	}

	CHECK( test::is_aligned_ptr( vec.data(), alignof( test::over_aligned<64> ) ) );
}

TEST_CASE( "small_vector, erase or assign away all elements, can reuse the storage", "[small_vector]" )
{
	mclo::small_vector<std::string, 2> vec{ "a", "b" };

	SECTION( "erase full range" )
	{
		const auto it = vec.erase( vec.begin(), vec.end() );
		CHECK( it == vec.end() );
	}
	SECTION( "assign empty input range" )
	{
		using iterator = std::istream_iterator<std::string>;
		vec.assign( iterator{}, iterator{} );
	}

	CHECK( vec.empty() );
	vec.emplace_back( "c" );
	CHECK( vec.front() == "c" );
}

TEST_CASE( "small_vector of non-swappable elements, assign single-pass range, replaces and appends", "[small_vector]" )
{
	struct element
	{
		explicit element( const int v ) noexcept
			: value( v )
		{
		}
		element( element&& ) = default;
		element& operator=( element&& ) = delete;
		element& operator=( const int v ) noexcept
		{
			value = v;
			return *this;
		}
		int value;
	};
	mclo::small_vector<element, 1> vec;
	vec.emplace_back( 0 );
	std::istringstream stream( "1 2" );
	using iterator = std::istream_iterator<int>;

	vec.assign( iterator{ stream }, iterator{} );

	REQUIRE( vec.size() == 2 );
	CHECK( vec[ 0 ].value == 1 );
	CHECK( vec[ 1 ].value == 2 );
}

TEST_CASE( "small_vector, relocate with deleted mutable copy, uses const copy", "[small_vector]" )
{
	struct element
	{
		explicit element( const int v ) noexcept
			: value( v )
		{
		}
		element( element& ) = delete;
		element( const element& ) = default;
		element( element&& other ) noexcept( false )
			: value( other.value )
		{
		}
		int value;
	};
	mclo::small_vector<element, 1> vec;
	vec.emplace_back( 42 );

	vec.reserve( 3 );
	vec.shrink_to_fit();
	vec.emplace_back( 12 );

	REQUIRE( vec.size() == 2 );
	CHECK( vec[ 0 ].value == 42 );
	CHECK( vec[ 1 ].value == 12 );
}

TEST_CASE( "nested small_vector of throwing move-only elements, grow outer vector, preserves values", "[small_vector]" )
{
	mclo::small_vector<move_only_vector, 1> vec;
	vec.emplace_back().emplace_back( 42 );

	vec.emplace_back();

	REQUIRE( vec.size() == 2 );
	REQUIRE( vec.front().size() == 1 );
	CHECK( vec.front().front().value == 42 );
}

TEST_CASE( "two small_vectors of move-only elements with different sizes, swap, exchanges contents", "[small_vector]" )
{
	mclo::small_vector<std::unique_ptr<int>, 4> first;
	first.push_back( std::make_unique<int>( 1 ) );

	mclo::small_vector<std::unique_ptr<int>, 4> second;
	second.push_back( std::make_unique<int>( 2 ) );
	second.push_back( std::make_unique<int>( 3 ) );
	second.push_back( std::make_unique<int>( 4 ) );

	first.swap( second );

	REQUIRE( first.size() == 3 );
	CHECK( *first[ 0 ] == 2 );
	CHECK( *first[ 2 ] == 4 );
	REQUIRE( second.size() == 1 );
	CHECK( *second[ 0 ] == 1 );
}

TEST_CASE(
	"small_vector at capacity, emplace_back with non-copyable lvalue ref, forwards reference without copying",
	"[small_vector]"
)
{
	struct non_copyable_context
	{
		int tag = 0;
		explicit non_copyable_context( int t ) noexcept
			: tag( t )
		{
		}
		non_copyable_context( const non_copyable_context& ) = delete;
	};
	struct consumer
	{
		int* observed = nullptr;
		explicit consumer( non_copyable_context& context ) noexcept
			: observed( &context.tag )
		{
		}
	};

	non_copyable_context context{ 77 };
	mclo::small_vector<consumer, 2> vec;
	vec.emplace_back( context );
	vec.emplace_back( context );

	vec.emplace_back( context ); // Triggers reallocation

	REQUIRE( vec.size() == 3 );
	CHECK( vec[ 2 ].observed == &context.tag );
}

TEST_CASE( "inline and heap small_vectors, swap, transfers heap buffer without reallocation", "[small_vector]" )
{
	mclo::small_vector<int, 4> heap_vec{ 1, 2, 3, 4, 5, 6 };
	REQUIRE( heap_vec.capacity() > 4 );
	const int* const original_heap_ptr = heap_vec.data();
	mclo::small_vector<int, 4> inline_vec{ 10, 20 };

	inline_vec.swap( heap_vec );

	CHECK( inline_vec.data() == original_heap_ptr );
	CHECK_THAT( inline_vec, RangeEquals( { 1, 2, 3, 4, 5, 6 } ) );
	CHECK_THAT( heap_vec, RangeEquals( { 10, 20 } ) );
	CHECK( heap_vec.capacity() == 4 );
}

TEST_CASE( "cleared heap small_vector, shrink_to_fit, returns to inline capacity", "[small_vector]" )
{
	mclo::small_vector<int, 4> vec{ 1, 2, 3, 4, 5 };
	vec.clear();

	vec.shrink_to_fit();

	CHECK( vec.capacity() == 4 );
	CHECK( vec.empty() );
}

TEST_CASE(
	"small_vector, insert count triggering reallocation, inserts in a single pass without move-assignments",
	"[small_vector]"
)
{
	int move_assigns = 0;
	struct counted
	{
		int value = 0;
		int* move_assign_counter = nullptr;

		counted( int v, int& counter ) noexcept
			: value( v )
			, move_assign_counter( &counter )
		{
		}
		counted( const counted& ) = default;
		counted( counted&& ) noexcept = default;
		counted& operator=( const counted& ) = default;
		counted& operator=( counted&& other ) noexcept
		{
			value = other.value;
			move_assign_counter = other.move_assign_counter;
			++( *move_assign_counter );
			return *this;
		}
	};

	mclo::small_vector<counted, 2> vec;
	vec.emplace_back( 1, move_assigns );
	vec.emplace_back( 4, move_assigns );

	const auto it = vec.insert( vec.begin() + 1, 2, counted{ 9, move_assigns } );

	REQUIRE( vec.size() == 4 );
	CHECK( it == vec.begin() + 1 );
	CHECK( vec[ 0 ].value == 1 );
	CHECK( vec[ 1 ].value == 9 );
	CHECK( vec[ 2 ].value == 9 );
	CHECK( vec[ 3 ].value == 4 );
	CHECK( move_assigns == 0 );
}

TEST_CASE(
	"small_vector of non-assignable type, copy move range and initializer_list construct, compiles and preserves "
	"values",
	"[small_vector]"
)
{
	struct non_assignable
	{
		const int value;
		explicit non_assignable( const int v ) noexcept
			: value( v )
		{
		}
		non_assignable( const non_assignable& ) = default;
		non_assignable( non_assignable&& ) noexcept = default;
		non_assignable& operator=( const non_assignable& ) = delete;
		non_assignable& operator=( non_assignable&& ) = delete;
	};
	static_assert( !std::is_copy_assignable_v<non_assignable> );
	static_assert( !std::is_move_assignable_v<non_assignable> );

	const std::array<non_assignable, 3> source{ non_assignable{ 1 }, non_assignable{ 2 }, non_assignable{ 3 } };

	const mclo::small_vector<non_assignable, 2> from_range( source.begin(), source.end() );
	REQUIRE( from_range.size() == 3 );
	CHECK( from_range[ 0 ].value == 1 );
	CHECK( from_range[ 2 ].value == 3 );

	const mclo::small_vector<non_assignable, 4> from_init{ non_assignable{ 4 }, non_assignable{ 5 } };
	const mclo::small_vector<non_assignable, 4> copied( from_init );
	REQUIRE( copied.size() == 2 );
	CHECK( copied[ 0 ].value == 4 );
	CHECK( copied[ 1 ].value == 5 );

	mclo::small_vector<non_assignable, 4> to_move{ non_assignable{ 7 }, non_assignable{ 8 } };
	const mclo::small_vector<non_assignable, 4> moved( std::move( to_move ) );
	REQUIRE( moved.size() == 2 );
	CHECK( moved[ 0 ].value == 7 );
	CHECK( moved[ 1 ].value == 8 );
	CHECK( to_move.empty() );
}

TEST_CASE(
	"small_vector with undersized heap storage, move assign from inline, reuses inline buffer", "[small_vector]"
)
{
	mclo::small_vector<int, 4> dest{ 1 };
	const auto inline_data = dest.data();
	dest.reserve( 10 );
	static_cast<mclo::small_vector_base<int>&>( dest ).shrink_to_fit();
	REQUIRE( dest.capacity() == 1 );
	mclo::small_vector<int, 4> src{ 2, 3, 4 };

	dest = std::move( src );

	CHECK( dest.data() == inline_data );
	CHECK( dest.capacity() == 4 );
	CHECK_THAT( dest, RangeEquals( { 2, 3, 4 } ) );
	CHECK( src.empty() );
}

TEST_CASE(
	"small_vector shrunk to null via small_vector_base, move assign and swap, restores inline capacity without heap "
	"allocation",
	"[small_vector]"
)
{
	mclo::small_vector<int, 4> vec{ 1, 2, 3, 4, 5, 6 };
	vec.clear();
	static_cast<mclo::small_vector_base<int>&>( vec ).shrink_to_fit();
	REQUIRE( vec.capacity() == 0 );

	SECTION( "move assign from inline vector restores inline storage" )
	{
		mclo::small_vector<int, 4> src{ 10, 20 };

		vec = std::move( src );

		CHECK( vec.capacity() == 4 );
		CHECK_THAT( vec, RangeEquals( { 10, 20 } ) );
	}

	SECTION( "swap with inline vector restores inline storage on both" )
	{
		mclo::small_vector<int, 4> other{ 10, 20 };

		vec.swap( other );

		CHECK( vec.capacity() == 4 );
		CHECK_THAT( vec, RangeEquals( { 10, 20 } ) );
		CHECK( other.capacity() == 4 );
		CHECK( other.empty() );
	}

	SECTION( "move construct from null-data vector restores inline storage" )
	{
		mclo::small_vector<int, 4> moved( std::move( vec ) );

		CHECK( moved.capacity() == 4 );
		CHECK( moved.empty() );
		CHECK( vec.capacity() == 4 );
	}
}

#if MCLO_ASAN_ENABLED
TEST_CASE(
	"small_vector under ASan, inline storage operations, poison unused capacity and preserve adjacent fields",
	"[small_vector][asan]"
)
{
	SECTION( "push_back pop_back erase and clear update inline poison boundary" )
	{
		mclo::small_vector<std::uint64_t, 4> vec;
		CHECK( mclo::asan_address_is_poisoned( vec.data() ) );

		vec.push_back( 1 );
		vec.push_back( 2 );
		CHECK( mclo::asan_region_is_poisoned( vec.data(), 2 * sizeof( std::uint64_t ) ) == nullptr );
		CHECK( mclo::asan_address_is_poisoned( vec.data() + 2 ) );

		vec.pop_back();
		CHECK( mclo::asan_region_is_poisoned( vec.data(), sizeof( std::uint64_t ) ) == nullptr );
		CHECK( mclo::asan_address_is_poisoned( vec.data() + 1 ) );

		vec.push_back( 3 );
		vec.push_back( 4 );
		vec.erase( vec.begin() );
		CHECK( mclo::asan_region_is_poisoned( vec.data(), 2 * sizeof( std::uint64_t ) ) == nullptr );
		CHECK( mclo::asan_address_is_poisoned( vec.data() + 2 ) );

		vec.clear();
		CHECK( mclo::asan_address_is_poisoned( vec.data() ) );
	}

	SECTION( "unaligned byte capacity does not poison adjacent struct member" )
	{
		struct wrapper
		{
			mclo::small_vector<std::byte, 5> vec;
			std::uint32_t neighbor = 0x12345678;
		};

		wrapper w;
		w.vec.push_back( std::byte{ 0xAA } );
		w.vec.push_back( std::byte{ 0xBB } );

		CHECK( mclo::asan_region_is_poisoned( w.vec.data(), 2 ) == nullptr );
		CHECK_FALSE( mclo::asan_address_is_poisoned( &w.neighbor ) );
		CHECK( w.neighbor == 0x12345678 );
	}
}

TEST_CASE(
	"small_vector under ASan, heap transitions move and swap, maintain poisoned tails on active storage",
	"[small_vector][asan]"
)
{
	SECTION( "inline to heap and shrink_to_fit back to inline" )
	{
		mclo::small_vector<std::uint64_t, 4> vec{ 1, 2 };
		vec.reserve( 16 );

		REQUIRE( vec.capacity() >= 16 );
		CHECK( mclo::asan_region_is_poisoned( vec.data(), 2 * sizeof( std::uint64_t ) ) == nullptr );
		CHECK( mclo::asan_address_is_poisoned( vec.data() + 2 ) );
		CHECK( mclo::asan_address_is_poisoned( vec.data() + vec.capacity() - 1 ) );

		vec.shrink_to_fit();

		CHECK( vec.capacity() == 4 );
		CHECK( mclo::asan_region_is_poisoned( vec.data(), 2 * sizeof( std::uint64_t ) ) == nullptr );
		CHECK( mclo::asan_address_is_poisoned( vec.data() + 2 ) );
	}

	SECTION( "swap between inline and heap vectors preserves annotations on both" )
	{
		mclo::small_vector<std::uint64_t, 4> inline_vec{ 10 };
		mclo::small_vector<std::uint64_t, 4> heap_vec{ 1, 2, 3, 4, 5 };
		REQUIRE( heap_vec.capacity() > 5 );

		inline_vec.swap( heap_vec );

		CHECK( mclo::asan_region_is_poisoned( inline_vec.data(), 5 * sizeof( std::uint64_t ) ) == nullptr );
		CHECK( mclo::asan_address_is_poisoned( inline_vec.data() + 5 ) );
		CHECK( mclo::asan_region_is_poisoned( heap_vec.data(), sizeof( std::uint64_t ) ) == nullptr );
		CHECK( mclo::asan_address_is_poisoned( heap_vec.data() + 1 ) );
	}

	SECTION( "move construction from heap vector transfers annotations and re-poisons source inline storage" )
	{
		mclo::small_vector<std::uint64_t, 4> src{ 1, 2, 3, 4, 5 };
		REQUIRE( src.capacity() > 5 );

		mclo::small_vector<std::uint64_t, 4> dst( std::move( src ) );

		CHECK( mclo::asan_region_is_poisoned( dst.data(), 5 * sizeof( std::uint64_t ) ) == nullptr );
		CHECK( mclo::asan_address_is_poisoned( dst.data() + 5 ) );
		CHECK( src.empty() );
		CHECK( mclo::asan_address_is_poisoned( src.data() ) );
	}
}

TEST_CASE(
	"small_vector under ASan, throwing construction during in-place growth, restores poisoned tail",
	"[small_vector][asan]"
)
{
	mclo::small_vector<throwing_conversion<false>, 8> vec;
	vec.emplace_back( 1 );
	vec.emplace_back( 2 );

	SECTION( "emplace_back throw restores poisoned slot" )
	{
		CHECK_THROWS_AS( vec.emplace_back( 9 ), std::invalid_argument );

		CHECK( vec.size() == 2 );
		CHECK( mclo::asan_region_is_poisoned( vec.data(), 2 * sizeof( throwing_conversion<false> ) ) == nullptr );
		CHECK( mclo::asan_address_is_poisoned( vec.data() + 2 ) );
	}

	SECTION( "range insert throw restores poisoned slots" )
	{
		// Use heap storage so Clang's __asan_handle_no_return stack-unpoisoning during unwind does not mask rollback.
		vec.reserve( 16 );
		const std::array<int, 3> values{ 3, 9, 4 };

		CHECK_THROWS_AS( vec.insert( vec.begin() + 1, values.begin(), values.end() ), std::invalid_argument );

		CHECK( vec.size() == 2 );
		CHECK( mclo::asan_region_is_poisoned( vec.data(), 2 * sizeof( throwing_conversion<false> ) ) == nullptr );
		CHECK( mclo::asan_address_is_poisoned( vec.data() + 2 ) );
	}
}

TEST_CASE(
	"nested small_vector under ASan, grow across inline and heap storage, preserves inner and outer annotations",
	"[small_vector][asan]"
)
{
	mclo::small_vector<mclo::small_vector<std::uint64_t, 4>, 2> outer;
	outer.emplace_back().push_back( 11 );
	outer.emplace_back().push_back( 22 );
	outer.emplace_back().push_back( 33 );
	outer.emplace_back().push_back( 44 ); // 1.5x growth from 2 -> 3 -> 4+, reserve ensures unused tail

	outer.reserve( outer.size() + 2 );
	REQUIRE( outer.capacity() > outer.size() );
	CHECK( mclo::asan_address_is_poisoned( outer.data() + outer.size() ) );
	CHECK( mclo::asan_region_is_poisoned( outer[ 0 ].data(), sizeof( std::uint64_t ) ) == nullptr );
	CHECK( mclo::asan_address_is_poisoned( outer[ 0 ].data() + 1 ) );
	CHECK( outer[ 3 ][ 0 ] == 44 );
}
#endif
