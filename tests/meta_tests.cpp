#include "mclo/meta/all_of.hpp"
#include "mclo/meta/any_of.hpp"
#include "mclo/meta/apply.hpp"
#include "mclo/meta/contains.hpp"
#include "mclo/meta/count.hpp"
#include "mclo/meta/filter.hpp"
#include "mclo/meta/first.hpp"
#include "mclo/meta/flatten.hpp"
#include "mclo/meta/index_of.hpp"
#include "mclo/meta/join.hpp"
#include "mclo/meta/last.hpp"
#include "mclo/meta/none_of.hpp"
#include "mclo/meta/nth_type.hpp"
#include "mclo/meta/pop_first.hpp"
#include "mclo/meta/pop_last.hpp"
#include "mclo/meta/push_first.hpp"
#include "mclo/meta/push_last.hpp"
#include "mclo/meta/repeat.hpp"
#include "mclo/meta/transform.hpp"
#include "mclo/meta/type_aliases.hpp"
#include "mclo/meta/type_id.hpp"
#include "mclo/meta/type_list.hpp"
#include "mclo/meta/type_name.hpp"

#include <type_traits>

namespace
{
	using namespace mclo::meta;

	using test_list = type_list<int, float, bool>;
	using empty_list = type_list<>;
	using single_list = type_list<double>;

	template <typename... Ts>
	struct value_only_count
	{
		static constexpr std::size_t value = sizeof...( Ts );
	};

	template <typename T, typename U>
	struct make_common
	{
		using type = std::common_type_t<T, U>;
	};

	struct custom_named_struct
	{
	};

	template <std::size_t Index, typename List>
	concept has_nth = requires { typename nth<Index, List>; };

	template <typename T, typename List>
	concept has_index_of = requires { index_of<T, List>::value; };

	template <typename List>
	concept has_first = requires { typename first<List>; };

	template <typename List>
	concept has_last = requires { typename last<List>; };

	template <typename List>
	concept has_pop_first = requires { typename pop_first<List>; };

	template <typename List>
	concept has_pop_last = requires { typename pop_last<List>; };

	template <typename... Lists>
	concept has_join = requires { typename join<Lists...>; };

	template <std::size_t Amount, typename List>
	concept has_repeat = requires { typename repeat<Amount, List>; };

	// --- type_list / is_list / list / empty ---
	static_assert( is_list<test_list> );
	static_assert( !is_list<int> );
	static_assert( list<test_list> );
	static_assert( !list<int> );

	static_assert( test_list::size == 3 );
	static_assert( empty_list::size == 0 );

	static_assert( !empty<test_list> );
	static_assert( empty<empty_list> );

	// --- nth ---
	static_assert( std::is_same_v<nth<0, test_list>, int> );
	static_assert( std::is_same_v<nth<1, test_list>, float> );
	static_assert( std::is_same_v<nth<2, test_list>, bool> );
	static_assert( has_nth<2, test_list> );
	static_assert( !has_nth<3, test_list> );
	static_assert( !has_nth<0, empty_list> );

	// --- index_of ---
	static_assert( index_of_v<int, test_list> == 0 );
	static_assert( index_of_v<float, test_list> == 1 );
	static_assert( index_of_v<bool, test_list> == 2 );
	static_assert( index_of_v<int, type_list<char, int, float, int>> == 1 );
	static_assert( has_index_of<int, test_list> );
	static_assert( !has_index_of<double, test_list> );
	static_assert( !has_index_of<int, empty_list> );

	// --- contains ---
	static_assert( contains_v<int, test_list> );
	static_assert( contains_v<bool, test_list> );
	static_assert( !contains_v<double, test_list> );
	static_assert( !contains_v<int, empty_list> );

	// --- count ---
	static_assert( count_v<int, test_list> == 1 );
	static_assert( count_v<float, test_list> == 1 );
	static_assert( count_v<bool, test_list> == 1 );
	static_assert( count_v<double, test_list> == 0 );
	static_assert( count_v<int, empty_list> == 0 );
	static_assert( count_v<int, type_list<int, int, bool, int, char>> == 3 );

	// --- all_of / any_of / none_of ---
	static_assert( all_of_v<std::is_arithmetic, test_list> );
	static_assert( !all_of_v<std::is_integral, test_list> );
	static_assert( all_of_v<std::is_integral, empty_list> );

	static_assert( any_of_v<std::is_floating_point, test_list> );
	static_assert( !any_of_v<std::is_pointer, test_list> );
	static_assert( !any_of_v<std::is_integral, empty_list> );

	static_assert( none_of_v<std::is_pointer, test_list> );
	static_assert( !none_of_v<std::is_floating_point, test_list> );
	static_assert( none_of_v<std::is_integral, empty_list> );

	// --- first / last ---
	static_assert( std::is_same_v<first<test_list>, int> );
	static_assert( std::is_same_v<first<single_list>, double> );
	static_assert( std::is_same_v<last<test_list>, bool> );
	static_assert( std::is_same_v<last<single_list>, double> );
	static_assert( !has_first<empty_list> );
	static_assert( !has_last<empty_list> );

	// --- pop_first / pop_last ---
	static_assert( std::is_same_v<pop_first<test_list>, type_list<float, bool>> );
	static_assert( std::is_same_v<pop_first<single_list>, empty_list> );
	static_assert( std::is_same_v<pop_last<test_list>, type_list<int, float>> );
	static_assert( std::is_same_v<pop_last<single_list>, empty_list> );
	static_assert( !has_pop_first<empty_list> );
	static_assert( !has_pop_last<empty_list> );

	// --- push_first / push_last ---
	static_assert( std::is_same_v<push_first<void, test_list>, type_list<void, int, float, bool>> );
	static_assert( std::is_same_v<push_first<int, empty_list>, type_list<int>> );
	static_assert( std::is_same_v<push_last<void, test_list>, type_list<int, float, bool, void>> );
	static_assert( std::is_same_v<push_last<int, empty_list>, type_list<int>> );

	// --- apply / apply_v ---
	static_assert( std::is_same_v<apply<make_common, type_list<int, double>>, double> );
	static_assert( apply_v<std::is_same, type_list<int, int>> );
	static_assert( !apply_v<std::is_same, type_list<int, float>> );
	static_assert( apply_v<value_only_count, test_list> == 3 );
	static_assert( apply_v<value_only_count, empty_list> == 0 );

	// --- join ---
	static_assert( std::is_same_v<join<>, empty_list> );
	static_assert( std::is_same_v<join<type_list<int>, type_list<float>, type_list<bool>>, test_list> );
	static_assert( std::is_same_v<join<test_list>, test_list> );
	static_assert( std::is_same_v<join<test_list, test_list>, type_list<int, float, bool, int, float, bool>> );
	static_assert( std::is_same_v<
				   join<test_list, test_list, test_list>,
				   type_list<int, float, bool, int, float, bool, int, float, bool>> );
	static_assert( std::is_same_v<
				   join<
					   type_list<char>,
					   type_list<short>,
					   type_list<int>,
					   type_list<long>,
					   type_list<float>,
					   type_list<double>,
					   type_list<bool>,
					   type_list<void>,
					   type_list<int*>>,
				   type_list<char, short, int, long, float, double, bool, void, int*>> );
	static_assert( !has_join<int> );
	static_assert( !has_join<int, float> );

	// --- transform ---
	static_assert(
		std::is_same_v<transform<std::add_const, test_list>, type_list<const int, const float, const bool>>
	);
	static_assert( std::is_same_v<transform<std::add_const, empty_list>, empty_list> );

	// --- filter ---
	static_assert( std::is_same_v<filter<std::is_integral, test_list>, type_list<int, bool>> );
	static_assert( std::is_same_v<filter<std::is_pointer, test_list>, empty_list> );
	static_assert( std::is_same_v<filter<std::is_arithmetic, test_list>, test_list> );
	static_assert( std::is_same_v<filter<std::is_integral, empty_list>, empty_list> );

	// --- repeat ---
	static_assert(
		std::is_same_v<repeat<3, test_list>, type_list<int, float, bool, int, float, bool, int, float, bool>>
	);
	static_assert( std::is_same_v<repeat<2, single_list>, type_list<double, double>> );
	static_assert( std::is_same_v<repeat<1, test_list>, test_list> );
	static_assert( std::is_same_v<repeat<0, test_list>, empty_list> );
	static_assert( repeat<20, test_list>::size == 60 );
	static_assert( !has_repeat<0, int> );

	// --- flatten ---
	static_assert( std::is_same_v<flatten<type_list<int, test_list>>, type_list<int, int, float, bool>> );
	static_assert( std::is_same_v<flatten<type_list<empty_list, int, empty_list>>, type_list<int>> );
	static_assert( std::is_same_v<flatten<empty_list>, empty_list> );

	// --- type_aliases ---
	static_assert( all_of_v<std::is_signed, signed_integers> );
	static_assert( all_of_v<std::is_integral, signed_integers> );
	static_assert( all_of_v<std::is_unsigned, unsigned_integers> );
	static_assert( all_of_v<std::is_integral, unsigned_integers> );
	static_assert( std::is_same_v<integers, join<signed_integers, unsigned_integers>> );
	static_assert( all_of_v<std::is_floating_point, floating_points> );
	static_assert( std::is_same_v<numeric_types, join<integers, floating_points>> );
	static_assert( all_of_v<std::is_integral, char_types> );
	static_assert( contains_v<char, char_types> && contains_v<char32_t, char_types> );

	// --- type_id ---
	constexpr auto type_id_int = type_id<int>;
	static_assert( type_id<int> == type_id_int );
	static_assert( type_id<int> != type_id<float> );
	static_assert( type_id<int> != type_id<const int> );
	static_assert( type_id<int> != type_id<volatile int> );
	static_assert( type_id<int> != type_id<int*> );
	static_assert( type_id<int> != type_id<void> );
	static_assert( test_list::ids[ 0 ] == type_id<int> );
	static_assert( test_list::ids[ 1 ] == type_id<float> );
	static_assert( test_list::ids[ 2 ] == type_id<bool> );

	// --- type_name ---
	static_assert( type_name_v<int> == "int" );
	static_assert( type_name_v<float> == "float" );
	static_assert( type_name_v<const int> != type_name_v<int> );
	static_assert( type_name_v<int*> != type_name_v<int> );
	static_assert( type_name_v<custom_named_struct>.find( "custom_named_struct" ) != std::string_view::npos );
}
