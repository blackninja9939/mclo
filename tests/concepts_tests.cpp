#include "mclo/concepts/always_false.hpp"
#include "mclo/concepts/any_of_type.hpp"
#include "mclo/concepts/arithmetic.hpp"
#include "mclo/concepts/container_compatible_range.hpp"
#include "mclo/concepts/derived_from.hpp"
#include "mclo/concepts/invocable_r.hpp"
#include "mclo/concepts/specialization_of.hpp"

#include <concepts>
#include <string>
#include <vector>

namespace
{
	// --- always_false ---

	static_assert( !mclo::always_false<> );
	static_assert( !mclo::always_false<int> );
	static_assert( !mclo::always_false<int, double, void> );

	// --- any_of_type ---

	static_assert( !mclo::any_of_type<int> );
	static_assert( mclo::any_of_type<int, int> );
	static_assert( mclo::any_of_type<int, float, double, int> );
	static_assert( !mclo::any_of_type<int, float, double> );
	static_assert( !mclo::any_of_type<const int, int> );
	static_assert( !mclo::any_of_type<int&, int> );

	// --- arithmetic & concept subsumption ---

	static_assert( mclo::arithmetic<int> );
	static_assert( mclo::arithmetic<const unsigned long> );
	static_assert( mclo::arithmetic<bool> );
	static_assert( mclo::arithmetic<float> );
	static_assert( mclo::arithmetic<const double> );
	static_assert( !mclo::arithmetic<int*> );
	static_assert( !mclo::arithmetic<int&> );
	static_assert( !mclo::arithmetic<void> );
	static_assert( !mclo::arithmetic<std::string> );

	enum class sample_enum
	{
		a
	};
	static_assert( !mclo::arithmetic<sample_enum> );

	template <mclo::arithmetic T>
	constexpr int classify_arithmetic( T ) noexcept
	{
		return 0;
	}

	template <std::integral T>
	constexpr int classify_arithmetic( T ) noexcept
	{
		return 1;
	}

	template <std::floating_point T>
	constexpr int classify_arithmetic( T ) noexcept
	{
		return 2;
	}

	static_assert( classify_arithmetic( 42 ) == 1 );
	static_assert( classify_arithmetic( 3.14 ) == 2 );

	// --- container_compatible_range ---

	static_assert( mclo::container_compatible_range<std::vector<int>, int> );
	static_assert( mclo::container_compatible_range<std::vector<int>, double> );
	static_assert( mclo::container_compatible_range<const std::vector<const char*>&, std::string> );
	static_assert( !mclo::container_compatible_range<std::vector<std::string>, int> );
	static_assert( !mclo::container_compatible_range<int, int> );

	// --- specialization_of & is_specialization_of_v ---

	template <typename... Ts>
	struct sample_template
	{
	};

	struct public_derived : sample_template<int>
	{
	};

	struct private_derived : private sample_template<int>
	{
	};

	struct ambiguous_derived : sample_template<int>, sample_template<double>
	{
	};

	struct convertible_unrelated
	{
		operator sample_template<int>() const noexcept
		{
			return {};
		}
	};

	static_assert( mclo::is_specialization_of_v<sample_template<int>, sample_template> );
	static_assert( mclo::specialization_of<sample_template<int, double>, sample_template> );
	static_assert( mclo::specialization_of<std::vector<int>, std::vector> );
	static_assert( !mclo::specialization_of<const sample_template<int>, sample_template> );
	static_assert( !mclo::specialization_of<sample_template<int>&, sample_template> );
	static_assert( !mclo::specialization_of<public_derived, sample_template> );
	static_assert( !mclo::specialization_of<int, sample_template> );

	// --- derived_from_specialization ---

	static_assert( mclo::derived_from_specialization<sample_template<int>, sample_template> );
	static_assert( mclo::derived_from_specialization<public_derived, sample_template> );
	static_assert( mclo::derived_from_specialization<const public_derived, sample_template> );
	static_assert( mclo::derived_from_specialization<volatile public_derived, sample_template> );
	static_assert( mclo::derived_from_specialization<const volatile public_derived, sample_template> );
	static_assert( !mclo::derived_from_specialization<public_derived&, sample_template> );
	static_assert( !mclo::derived_from_specialization<const public_derived&, sample_template> );
	static_assert( !mclo::derived_from_specialization<public_derived*, sample_template> );
	static_assert( !mclo::derived_from_specialization<private_derived, sample_template> );
	static_assert( !mclo::derived_from_specialization<ambiguous_derived, sample_template> );
	static_assert( !mclo::derived_from_specialization<convertible_unrelated, sample_template> );
	static_assert( !mclo::derived_from_specialization<int, sample_template> );
	static_assert( !mclo::derived_from_specialization<void, sample_template> );

	// --- invocable_r ---

	struct non_movable
	{
		non_movable() = default;
		non_movable( const non_movable& ) = delete;
		non_movable( non_movable&& ) = delete;
	};

	non_movable make_non_movable();
	int return_int( int );
	void return_void( int );

	static_assert( mclo::invocable_r<int, decltype( return_int ), int> );
	static_assert( mclo::invocable_r<double, decltype( return_int ), int> );
	static_assert( mclo::invocable_r<void, decltype( return_void ), int> );
	static_assert( mclo::invocable_r<void, decltype( return_int ), int> );
	static_assert( mclo::invocable_r<const void, decltype( return_int ), int> );
	static_assert( mclo::invocable_r<non_movable, decltype( make_non_movable )> );
	static_assert( !mclo::invocable_r<int, decltype( return_void ), int> );
	static_assert( !mclo::invocable_r<std::string, decltype( return_int ), int> );
	static_assert( !mclo::invocable_r<int, decltype( return_int ), std::string> );
	static_assert( !mclo::invocable_r<void, int> );
}
