#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_all.hpp>

#include "test_types.hpp"

#include "mclo/enum/enum_set.hpp"

#include "mclo/container/span.hpp"
#include "mclo/enum/enum_range.hpp"

#include <stdexcept>

using namespace Catch::Matchers;

namespace
{
	void _expectSetContains(
		const mclo::enum_set<test::five_value_enum>& set, mclo::span<const test::five_value_enum> expectedSet
	)
	{
		MCLO_DEBUG_ASSERT( std::is_sorted( expectedSet.begin(), expectedSet.end() ) );

		CHECK( expectedSet.empty() == set.empty() );
		CHECK( expectedSet.size() == set.size() );

		auto expectedSetIt = expectedSet.begin();
		const auto expectedSetEnd = expectedSet.end();
		for ( const test::five_value_enum e : mclo::enum_range<test::five_value_enum>() )
		{
			if ( expectedSetIt != expectedSetEnd && e == *expectedSetIt )
			{
				CHECK( set.contains( e ) );
				expectedSetIt++;
			}
			else
			{
				CHECK_FALSE( set.contains( e ) );
			}
		}

		std::vector<test::five_value_enum> setValues;
		setValues.reserve( expectedSet.size() );
		set.for_each_set( [ &setValues ]( const test::five_value_enum e ) { setValues.push_back( e ); } );
		CHECK_THAT( setValues, RangeEquals( expectedSet ) );
	}
}

TEST_CASE( "nonempty enum_set, visit with mutable callback, preserves state and propagates exceptions", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> set{ test::five_value_enum::first, test::five_value_enum::second };
	int visited = 0;

	set.for_each_set( [ &visited, count = 0 ]( test::five_value_enum ) mutable { visited = ++count; } );

	CHECK( visited == 2 );
	CHECK_THROWS_AS(
		set.for_each_set( []( test::five_value_enum ) { throw std::runtime_error( "visit" ); } ), std::runtime_error
	);
}

TEST_CASE(
	"single enumerator, construct enum_set with parentheses, inserts the value rather than a mask", "[enum_set]"
)
{
	enum unscoped
	{
		first,
		second,
		enum_size,
	};

	constexpr mclo::enum_set<unscoped> zero( first );
	constexpr mclo::enum_set<unscoped> one( second );
	constexpr mclo::enum_set<test::five_value_enum> scoped( test::five_value_enum::third );

	STATIC_CHECK( zero == mclo::enum_set<unscoped>{ first } );
	STATIC_CHECK( one == mclo::enum_set<unscoped>{ second } );
	STATIC_CHECK( scoped.contains( test::five_value_enum::third ) );
}

TEST_CASE( "DefaultSet_Construct_IsEmpty", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> set;

	_expectSetContains( set, {} );
}

TEST_CASE( "DefaultSet_ConstructFromUnderlying_ValuesAreSet", "[enum_set]" )
{
	const mclo::bitset<5> underlying{ 0b10110 };
	const mclo::enum_set<test::five_value_enum> set{ underlying };

	_expectSetContains(
		set, std::array{ test::five_value_enum::second, test::five_value_enum::third, test::five_value_enum::fifth }
	);
	CHECK( set.underlying() == underlying );
}

TEST_CASE( "DefaultSet_ConstructFromIteratorPair_ValuesAreSet", "[enum_set]" )
{
	static constexpr std::array values{
		test::five_value_enum::second, test::five_value_enum::third, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> set{ values.begin(), values.end() };

	_expectSetContains( set, values );
}

TEST_CASE( "DefaultSet_ConstructFromRange_ValuesAreSet", "[enum_set]" )
{
	static constexpr std::array values{
		test::five_value_enum::second, test::five_value_enum::third, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> set{ values };

	_expectSetContains( set, values );
}

TEST_CASE( "DefaultSet_ConstructFromInitializerList_ValuesAreSet", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> set{
		test::five_value_enum::second, test::five_value_enum::third, test::five_value_enum::fifth
	};

	_expectSetContains(
		set, std::array{ test::five_value_enum::second, test::five_value_enum::third, test::five_value_enum::fifth }
	);
}

TEST_CASE( "EmptySet_InsertSingle_ValueIsSet", "[enum_set]" )
{
	mclo::enum_set<test::five_value_enum> set;

	set.insert( test::five_value_enum::second );

	_expectSetContains( set, std::array{ test::five_value_enum::second } );
}

TEST_CASE( "EmptySet_InsertSameValueTwice_OnlyOneSet", "[enum_set]" )
{
	mclo::enum_set<test::five_value_enum> set;

	set.insert( test::five_value_enum::second );
	set.insert( test::five_value_enum::second );

	_expectSetContains( set, std::array{ test::five_value_enum::second } );
}

TEST_CASE( "EmptySet_InsertSingleTwice_ValuesAreSet", "[enum_set]" )
{
	mclo::enum_set<test::five_value_enum> set;

	set.insert( test::five_value_enum::second );
	set.insert( test::five_value_enum::fifth );

	_expectSetContains( set, std::array{ test::five_value_enum::second, test::five_value_enum::fifth } );
}

TEST_CASE( "EmptySet_InsertIteratorPair_ValuesAreSet", "[enum_set]" )
{
	static constexpr std::array values{
		test::five_value_enum::second, test::five_value_enum::third, test::five_value_enum::fifth
	};
	mclo::enum_set<test::five_value_enum> set;

	set.insert( values.begin(), values.end() );

	_expectSetContains( set, values );
}

TEST_CASE( "EmptySet_InsertRange_ValuesAreSet", "[enum_set]" )
{
	static constexpr std::array values{
		test::five_value_enum::second, test::five_value_enum::third, test::five_value_enum::fifth
	};
	mclo::enum_set<test::five_value_enum> set;

	set.insert( values );

	_expectSetContains( set, values );
}

TEST_CASE( "EmptySet_InsertInitializerList_ValuesAreSet", "[enum_set]" )
{
	mclo::enum_set<test::five_value_enum> set;

	set.insert( { test::five_value_enum::second, test::five_value_enum::third, test::five_value_enum::fifth } );

	_expectSetContains(
		set, std::array{ test::five_value_enum::second, test::five_value_enum::third, test::five_value_enum::fifth }
	);
}

TEST_CASE( "SetWithValues_Clear_IsEmpty", "[enum_set]" )
{
	static constexpr std::array values{
		test::five_value_enum::second, test::five_value_enum::third, test::five_value_enum::fifth
	};
	mclo::enum_set<test::five_value_enum> set{ values };

	set.clear();

	_expectSetContains( set, {} );
}

TEST_CASE( "SetWithValues_ErasePresentKey_ValueIsRemoved", "[enum_set]" )
{
	mclo::enum_set<test::five_value_enum> set{
		test::five_value_enum::second, test::five_value_enum::third, test::five_value_enum::fifth
	};

	set.erase( test::five_value_enum::second );

	_expectSetContains( set, std::array{ test::five_value_enum::third, test::five_value_enum::fifth } );
}

TEST_CASE( "SetWithValues_EraseNotPresentKey_Noop", "[enum_set]" )
{
	static constexpr std::array values{
		test::five_value_enum::second, test::five_value_enum::third, test::five_value_enum::fifth
	};
	mclo::enum_set<test::five_value_enum> set{ values };

	set.erase( test::five_value_enum::first );

	_expectSetContains( set, values );
}

TEST_CASE( "TwoEmptySets_CompareSets_AreEqual", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> set1;
	const mclo::enum_set<test::five_value_enum> set2;

	CHECK( set1 == set2 );
}

TEST_CASE( "TwoSetsWithSameValues_CompareSets_AreEqual", "[enum_set]" )
{
	static constexpr std::array values{
		test::five_value_enum::second, test::five_value_enum::third, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> set1{ values };
	const mclo::enum_set<test::five_value_enum> set2{ values };

	CHECK( set1 == set2 );
}

TEST_CASE( "TwoSetsWithDifferentValues_CompareSets_AreNotEqual", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> set1{
		test::five_value_enum::second, test::five_value_enum::third, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> set2{ test::five_value_enum::second, test::five_value_enum::fifth };

	CHECK( set1 != set2 );
}

TEST_CASE( "TwoSetsWithSameValues_Merge_AreEqual", "[enum_set]" )
{
	static constexpr std::array values{
		test::five_value_enum::second, test::five_value_enum::third, test::five_value_enum::fifth
	};
	mclo::enum_set<test::five_value_enum> set1{ values };
	const mclo::enum_set<test::five_value_enum> set2{ values };

	set1.merge( set2 );

	CHECK( set1 == set2 );
}

TEST_CASE( "TwoSetsWithDifferentValues_MergeInPlace_ResultHasAll", "[enum_set]" )
{
	mclo::enum_set<test::five_value_enum> set1{
		test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> set2{
		test::five_value_enum::second, test::five_value_enum::third, test::five_value_enum::fifth
	};

	set1.merge( set2 );

	_expectSetContains(
		set1,
		std::array{
			test::five_value_enum::second,
			test::five_value_enum::third,
			test::five_value_enum::fourth,
			test::five_value_enum::fifth
		}
	);
}

TEST_CASE( "TwoSetsWithDifferentValues_Merge_ResultHasAll", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> set1{
		test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> set2{
		test::five_value_enum::second, test::five_value_enum::third, test::five_value_enum::fifth
	};

	const auto result = set1.merge( set2 );

	_expectSetContains(
		result,
		std::array{
			test::five_value_enum::second,
			test::five_value_enum::third,
			test::five_value_enum::fourth,
			test::five_value_enum::fifth
		}
	);
}

TEST_CASE( "SetWithValues_MergeInPlaceWithEmpty_ResultUnchanged", "[enum_set]" )
{
	mclo::enum_set<test::five_value_enum> set{
		test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> empty;

	set.merge( empty );

	_expectSetContains(
		set, std::array{ test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth }
	);
}

TEST_CASE( "SetWithValues_MergeWithEmpty_ResultUnchanged", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> set{
		test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> empty;

	const auto result = set.merge( empty );

	_expectSetContains(
		result, std::array{ test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth }
	);
}

TEST_CASE( "TwoSetsWithDifferentValues_IntersectInPlace_ResultHasOverlapping", "[enum_set]" )
{
	mclo::enum_set<test::five_value_enum> set1{
		test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> set2{
		test::five_value_enum::second, test::five_value_enum::third, test::five_value_enum::fifth
	};

	set1.intersect( set2 );

	_expectSetContains( set1, std::array{ test::five_value_enum::second, test::five_value_enum::fifth } );
}

TEST_CASE( "TwoSetsWithDifferentValues_Intersect_ResultHasOverlapping", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> set1{
		test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> set2{
		test::five_value_enum::second, test::five_value_enum::third, test::five_value_enum::fifth
	};

	const auto result = set1.intersect( set2 );

	_expectSetContains( result, std::array{ test::five_value_enum::second, test::five_value_enum::fifth } );
}

TEST_CASE( "SetWithValues_IntersectInPlaceWithEmpty_ResultEmpty", "[enum_set]" )
{
	mclo::enum_set<test::five_value_enum> set{
		test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> empty;

	set.intersect( empty );

	_expectSetContains( set, {} );
}

TEST_CASE( "SetWithValues_IntersectWithEmpty_ResultEmpty", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> set{
		test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> empty;

	const auto result = set.intersect( empty );

	_expectSetContains( result, {} );
}

TEST_CASE( "TwoSetsWithDifferentValues_SymmetricDifferenceInPlace_ResultHasSymmetricDifference", "[enum_set]" )
{
	mclo::enum_set<test::five_value_enum> set1{
		test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> set2{
		test::five_value_enum::second, test::five_value_enum::third, test::five_value_enum::fifth
	};

	set1.symmetric_difference( set2 );

	_expectSetContains( set1, std::array{ test::five_value_enum::third, test::five_value_enum::fourth } );
}

TEST_CASE( "TwoSetsWithDifferentValues_SymmetricDifference_ResultHasSymmetricDifference", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> set1{
		test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> set2{
		test::five_value_enum::second, test::five_value_enum::third, test::five_value_enum::fifth
	};

	const auto result = set1.symmetric_difference( set2 );

	_expectSetContains( result, std::array{ test::five_value_enum::third, test::five_value_enum::fourth } );
}

TEST_CASE( "SetWithValues_SymmetricDifferenceInPlaceWithEmpty_ResultUnchanged", "[enum_set]" )
{
	mclo::enum_set<test::five_value_enum> set{
		test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> empty;

	set.symmetric_difference( empty );

	_expectSetContains(
		set, std::array{ test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth }
	);
}

TEST_CASE( "SetWithValues_SymmetricDifferenceWithEmpty_ResultUnchanged", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> set{
		test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> empty;

	const auto result = set.symmetric_difference( empty );

	_expectSetContains(
		result, std::array{ test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth }
	);
}

TEST_CASE( "TwoSetsWithDifferentValues_DifferenceInPlace_ResultHasOnlyInFirst", "[enum_set]" )
{
	mclo::enum_set<test::five_value_enum> set1{
		test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> set2{
		test::five_value_enum::second, test::five_value_enum::third, test::five_value_enum::fifth
	};

	set1.difference( set2 );

	_expectSetContains( set1, std::array{ test::five_value_enum::fourth } );
}

TEST_CASE( "TwoSetsWithDifferentValues_Difference_ResultHasOnlyInFirst", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> set1{
		test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> set2{
		test::five_value_enum::second, test::five_value_enum::third, test::five_value_enum::fifth
	};

	const auto result = set1.difference( set2 );

	_expectSetContains( result, std::array{ test::five_value_enum::fourth } );
}

TEST_CASE( "SetWithValues_DifferenceInPlaceWithEmpty_ResultUnchanged", "[enum_set]" )
{
	mclo::enum_set<test::five_value_enum> set{
		test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> empty;

	set.difference( empty );

	_expectSetContains(
		set, std::array{ test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth }
	);
}

TEST_CASE( "SetWithValues_DifferenceWithEmpty_ResultUnchanged", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> set{
		test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> empty;

	const auto result = set.difference( empty );

	_expectSetContains(
		result, std::array{ test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth }
	);
}

TEST_CASE( "SetWithValues_ComplementInPlace_ResultHasOpposite", "[enum_set]" )
{
	mclo::enum_set<test::five_value_enum> set{ test::five_value_enum::second, test::five_value_enum::fourth };

	set.complement();

	_expectSetContains(
		set, std::array{ test::five_value_enum::first, test::five_value_enum::third, test::five_value_enum::fifth }
	);
}

TEST_CASE( "SetWithValues_Complement_ResultHasOpposite", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> set{ test::five_value_enum::second, test::five_value_enum::fourth };

	const auto result = set.complement();

	_expectSetContains(
		result, std::array{ test::five_value_enum::first, test::five_value_enum::third, test::five_value_enum::fifth }
	);
}

TEST_CASE( "EmptySet_ComplementInPlace_ResultIsFull", "[enum_set]" )
{
	mclo::enum_set<test::five_value_enum> set;

	set.complement();

	_expectSetContains(
		set,
		std::array{
			test::five_value_enum::first,
			test::five_value_enum::second,
			test::five_value_enum::third,
			test::five_value_enum::fourth,
			test::five_value_enum::fifth
		}
	);
}

TEST_CASE( "EmptySet_Complement_ResultIsFull", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> set;

	const auto result = set.complement();

	_expectSetContains(
		result,
		std::array{
			test::five_value_enum::first,
			test::five_value_enum::second,
			test::five_value_enum::third,
			test::five_value_enum::fourth,
			test::five_value_enum::fifth
		}
	);
}

TEST_CASE( "FullSet_ComplementInPlace_ResultIsEmpty", "[enum_set]" )
{
	mclo::enum_set<test::five_value_enum> set{
		test::five_value_enum::first,
		test::five_value_enum::second,
		test::five_value_enum::third,
		test::five_value_enum::fourth,
		test::five_value_enum::fifth
	};

	set.complement();

	_expectSetContains( set, {} );
}

TEST_CASE( "FullSet_Complement_ResultIsEmpty", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> set{
		test::five_value_enum::first,
		test::five_value_enum::second,
		test::five_value_enum::third,
		test::five_value_enum::fourth,
		test::five_value_enum::fifth
	};

	const auto result = set.complement();

	_expectSetContains( result, {} );
}

TEST_CASE( "SetAndSubset_Includes_ReturnsTrue", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> set1{
		test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> set2{ test::five_value_enum::second, test::five_value_enum::fifth };

	CHECK( set1.includes( set2 ) );
}

TEST_CASE( "SetAndOverlappingSet_Includes_ReturnsFalse", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> set1{
		test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> set2{
		test::five_value_enum::second, test::five_value_enum::third, test::five_value_enum::fifth
	};

	CHECK_FALSE( set1.includes( set2 ) );
}

TEST_CASE( "SetAndOverlappingSet_Overlaps_ReturnsTrue", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> set1{
		test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> set2{ test::five_value_enum::second, test::five_value_enum::fifth };

	CHECK( set1.overlaps( set2 ) );
}

TEST_CASE( "SetAndDisjointSet_Overlaps_ReturnsFalse", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> set1{
		test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> set2{ test::five_value_enum::first, test::five_value_enum::third };

	CHECK_FALSE( set1.overlaps( set2 ) );
}

TEST_CASE( "SetAndDisjointSet_Disjoint_ReturnsTrue", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> set1{
		test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> set2{ test::five_value_enum::first, test::five_value_enum::third };

	CHECK( set1.disjoint( set2 ) );
}

TEST_CASE( "SetAndOverlappingSet_Disjoint_ReturnsFalse", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> set1{
		test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> set2{ test::five_value_enum::second, test::five_value_enum::fifth };

	CHECK_FALSE( set1.disjoint( set2 ) );
}

TEST_CASE( "SetAndEmptySet_Includes_ReturnsTrue", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> set{
		test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> empty;

	CHECK( set.includes( empty ) );
}

TEST_CASE( "EmptySetAndEmptySet_Includes_ReturnsTrue", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> empty;

	CHECK( empty.includes( empty ) );
}

TEST_CASE( "SetAndEmptySet_Overlaps_ReturnsFalse", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> set{
		test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> empty;

	CHECK_FALSE( set.overlaps( empty ) );
}

TEST_CASE( "EmptySetAndEmptySet_Overlaps_ReturnsFalse", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> empty;

	CHECK_FALSE( empty.overlaps( empty ) );
}

TEST_CASE( "SetAndEmptySet_Disjoint_ReturnsTrue", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> set{
		test::five_value_enum::second, test::five_value_enum::fourth, test::five_value_enum::fifth
	};
	const mclo::enum_set<test::five_value_enum> empty;

	CHECK( set.disjoint( empty ) );
}

TEST_CASE( "EmptySetAndEmptySet_Disjoint_ReturnsTrue", "[enum_set]" )
{
	const mclo::enum_set<test::five_value_enum> empty;

	CHECK( empty.disjoint( empty ) );
}

TEST_CASE( "constexpr enum_set, fill and assign false, updates size and membership at compile time", "[enum_set]" )
{
	static constexpr auto make_constexpr_set = [] {
		mclo::enum_set<test::five_value_enum> set;
		set.fill();
		set.assign( test::five_value_enum::third, false );
		return set;
	};
	static constexpr auto constexpr_set = make_constexpr_set();

	STATIC_CHECK( mclo::enum_set<test::five_value_enum>::max_size() == 5 );
	STATIC_CHECK_FALSE( constexpr_set.full() );
	STATIC_CHECK( constexpr_set.size() == 4 );
	STATIC_CHECK_FALSE( constexpr_set.contains( test::five_value_enum::third ) );
}

TEST_CASE( "empty enum_set, fill, marks set full with max_size elements", "[enum_set]" )
{
	mclo::enum_set<test::five_value_enum> set;

	set.fill();

	CHECK( set.full() );
	CHECK( set.size() == set.max_size() );
}

TEST_CASE( "enum_set, assign true and false, sets and clears targeted enumerators", "[enum_set]" )
{
	mclo::enum_set<test::five_value_enum> set{ test::five_value_enum::first };

	set.assign( test::five_value_enum::second, true );
	set.assign( test::five_value_enum::first, false );

	CHECK( set.contains( test::five_value_enum::second ) );
	CHECK_FALSE( set.contains( test::five_value_enum::first ) );
}

TEST_CASE( "two distinct enum_sets, std::hash, produce different hash values", "[enum_set]" )
{
	mclo::enum_set<test::five_value_enum> full_set;
	full_set.fill();
	const mclo::enum_set<test::five_value_enum> partial{ test::five_value_enum::second };

	const std::size_t hash_full = std::hash<mclo::enum_set<test::five_value_enum>>{}( full_set );
	const std::size_t hash_partial = std::hash<mclo::enum_set<test::five_value_enum>>{}( partial );

	CHECK( hash_full != hash_partial );
}

TEST_CASE( "two enum_sets, swap, exchanges their contents", "[enum_set]" )
{
	mclo::enum_set<test::five_value_enum> first;
	first.fill();
	mclo::enum_set<test::five_value_enum> second{ test::five_value_enum::second };

	using std::swap;
	swap( first, second );

	CHECK( second.full() );
	CHECK( first.size() == 1 );
	CHECK( first.contains( test::five_value_enum::second ) );
}
