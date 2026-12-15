#pragma once

#include <concepts>
#include <functional>
#include <iterator>
#include <ranges>
#include <type_traits>
#include <utility>

namespace mclo
{
	namespace detail
	{
		template <typename Scorer, typename It>
		using score_result_t = std::invoke_result_t<Scorer&, std::iter_reference_t<It>>;

		template <typename Scorer, typename It>
		using score_value_t = std::decay_t<score_result_t<Scorer, It>>;

		template <typename It, typename Scorer, typename Compare>
		concept scored_comparable = std::forward_iterator<It> && std::invocable<Scorer&, std::iter_reference_t<It>>
			&& !std::is_void_v<score_result_t<Scorer, It>>
			&& std::constructible_from<score_value_t<Scorer, It>, score_result_t<Scorer, It>>
			&& std::assignable_from<score_value_t<Scorer, It>&, score_result_t<Scorer, It>>
			&& std::move_constructible<score_value_t<Scorer, It>>
			&& std::assignable_from<score_value_t<Scorer, It>&, score_value_t<Scorer, It>>
			&& std::strict_weak_order<Compare&, const score_value_t<Scorer, It>&, const score_value_t<Scorer, It>&>;

		template <typename It, typename Sentinel, typename Scorer, typename Compare>
		constexpr bool is_nothrow_scored_v = std::is_nothrow_copy_constructible_v<It>
			&& std::is_nothrow_copy_assignable_v<It> && std::is_nothrow_move_constructible_v<It>
			&& noexcept( static_cast<bool>( std::declval<It&>() == std::declval<Sentinel&>() ) )
			&& noexcept( static_cast<bool>( std::declval<It&>() != std::declval<Sentinel&>() ) )
			&& noexcept( ++std::declval<It&>() ) && noexcept( *std::declval<It&>() )
			&& noexcept( *std::declval<const It&>() ) && std::is_nothrow_invocable_v<Scorer&, std::iter_reference_t<It>>
			&& std::is_nothrow_constructible_v<score_value_t<Scorer, It>, score_result_t<Scorer, It>>
			&& std::is_nothrow_assignable_v<score_value_t<Scorer, It>&, score_result_t<Scorer, It>>
			&& std::is_nothrow_move_constructible_v<score_value_t<Scorer, It>>
			&& std::is_nothrow_move_assignable_v<score_value_t<Scorer, It>>
			&& noexcept( static_cast<bool>( std::invoke(
				std::declval<Compare&>(),
				std::declval<const score_value_t<Scorer, It>&>(),
				std::declval<const score_value_t<Scorer, It>&>()
			) ) );
	}

	/// @brief Finds the element with the smallest score, as produced by a scoring function.
	/// @details Each element is scored once via @p score and the scores compared with @p compare.
	/// @tparam It Forward iterator type for the input range.
	/// @tparam Sentinel Sentinel type for @p It.
	/// @tparam Scorer Invocable mapping an element to a comparable score.
	/// @tparam Compare Strict weak ordering comparator on scores.
	/// @param first Iterator to the first element of the range.
	/// @param last Sentinel denoting the end of the range.
	/// @param score Functor producing the score for each element.
	/// @param compare Comparator returning @c true when the first score orders before the second.
	/// @return Iterator to the lowest-scored element, or an iterator equal to @p last if the range is empty.
	/// The first such element is returned on ties.
	/// @pre Assigning to a cached score must not modify the input. For @c std::vector<bool>, return a
	/// @c bool by value rather than a writable proxy from @c std::identity.
	template <std::forward_iterator It, std::sentinel_for<It> Sentinel, typename Scorer, typename Compare = std::less<>>
		requires detail::scored_comparable<It, Scorer, Compare>
	[[nodiscard]] constexpr It min_scored(
		It first, Sentinel last, Scorer score, Compare compare = {}
	) noexcept( detail::is_nothrow_scored_v<It, Sentinel, Scorer, Compare> )
	{
		if ( first == last )
		{
			return first;
		}

		It min_it = first;
		decltype( auto ) first_elem = *min_it;
		detail::score_value_t<Scorer, It> min_score(
			std::invoke( score, std::forward<decltype( first_elem )>( first_elem ) )
		);

		++first;

		for ( ; first != last; ++first )
		{
			decltype( auto ) elem = *first;
			decltype( auto ) next_score = std::invoke( score, std::forward<decltype( elem )>( elem ) );
			if ( static_cast<bool>( std::invoke( compare, std::as_const( next_score ), std::as_const( min_score ) ) ) )
			{
				min_it = first;
				min_score = std::forward<decltype( next_score )>( next_score );
			}
		}

		return min_it;
	}

	/// @brief Finds the element with the smallest score in a range, as produced by a scoring function.
	/// @details Each element is scored once via @p score and the scores compared with @p compare.
	/// @tparam Range Forward range type.
	/// @tparam Scorer Invocable mapping an element to a comparable score.
	/// @tparam Compare Strict weak ordering comparator on scores.
	/// @param range Input range to search.
	/// @param score Functor producing the score for each element.
	/// @param compare Comparator returning @c true when the first score orders before the second.
	/// @return Iterator to the lowest-scored element, or @c std::ranges::end(range) if the range is empty
	/// (or @c std::ranges::dangling if @p range is a non-borrowed rvalue). The first such element is returned on ties.
	/// @pre Assigning to a cached score must not modify the input. For @c std::vector<bool>, return a
	/// @c bool by value rather than a writable proxy from @c std::identity.
	template <std::ranges::forward_range Range, typename Scorer, typename Compare = std::less<>>
		requires detail::scored_comparable<std::ranges::iterator_t<Range>, Scorer, Compare>
	[[nodiscard]] constexpr std::ranges::borrowed_iterator_t<Range>
	min_scored( Range&& range, Scorer score, Compare compare = {} ) noexcept( noexcept( mclo::min_scored(
		std::ranges::begin( range ), std::ranges::end( range ), std::move( score ), std::move( compare )
	) ) )
	{
		if constexpr ( std::ranges::borrowed_range<Range> )
		{
			return mclo::min_scored(
				std::ranges::begin( range ), std::ranges::end( range ), std::move( score ), std::move( compare )
			);
		}
		else
		{
			( void )mclo::min_scored(
				std::ranges::begin( range ), std::ranges::end( range ), std::move( score ), std::move( compare )
			);
			return std::ranges::dangling{};
		}
	}

	/// @brief Finds the element with the largest score, as produced by a scoring function.
	/// @details Each element is scored once via @p score and the scores compared with @p compare.
	/// @tparam It Forward iterator type for the input range.
	/// @tparam Sentinel Sentinel type for @p It.
	/// @tparam Scorer Invocable mapping an element to a comparable score.
	/// @tparam Compare Strict weak ordering comparator on scores.
	/// @param first Iterator to the first element of the range.
	/// @param last Sentinel denoting the end of the range.
	/// @param score Functor producing the score for each element.
	/// @param compare Comparator returning @c true when the first score orders before the second.
	/// @return Iterator to the highest-scored element, or an iterator equal to @p last if the range is empty.
	/// The first such element is returned on ties.
	/// @pre Assigning to a cached score must not modify the input. For @c std::vector<bool>, return a
	/// @c bool by value rather than a writable proxy from @c std::identity.
	template <std::forward_iterator It, std::sentinel_for<It> Sentinel, typename Scorer, typename Compare = std::less<>>
		requires detail::scored_comparable<It, Scorer, Compare>
	[[nodiscard]] constexpr It max_scored(
		It first, Sentinel last, Scorer score, Compare compare = {}
	) noexcept( detail::is_nothrow_scored_v<It, Sentinel, Scorer, Compare> )
	{
		if ( first == last )
		{
			return first;
		}

		It max_it = first;
		decltype( auto ) first_elem = *max_it;
		detail::score_value_t<Scorer, It> max_score(
			std::invoke( score, std::forward<decltype( first_elem )>( first_elem ) )
		);

		++first;

		for ( ; first != last; ++first )
		{
			decltype( auto ) elem = *first;
			decltype( auto ) next_score = std::invoke( score, std::forward<decltype( elem )>( elem ) );
			if ( static_cast<bool>( std::invoke( compare, std::as_const( max_score ), std::as_const( next_score ) ) ) )
			{
				max_it = first;
				max_score = std::forward<decltype( next_score )>( next_score );
			}
		}

		return max_it;
	}

	/// @brief Finds the element with the largest score in a range, as produced by a scoring function.
	/// @details Each element is scored once via @p score and the scores compared with @p compare.
	/// @tparam Range Forward range type.
	/// @tparam Scorer Invocable mapping an element to a comparable score.
	/// @tparam Compare Strict weak ordering comparator on scores.
	/// @param range Input range to search.
	/// @param score Functor producing the score for each element.
	/// @param compare Comparator returning @c true when the first score orders before the second.
	/// @return Iterator to the highest-scored element, or @c std::ranges::end(range) if the range is empty
	/// (or @c std::ranges::dangling if @p range is a non-borrowed rvalue). The first such element is returned on ties.
	/// @pre Assigning to a cached score must not modify the input. For @c std::vector<bool>, return a
	/// @c bool by value rather than a writable proxy from @c std::identity.
	template <std::ranges::forward_range Range, typename Scorer, typename Compare = std::less<>>
		requires detail::scored_comparable<std::ranges::iterator_t<Range>, Scorer, Compare>
	[[nodiscard]] constexpr std::ranges::borrowed_iterator_t<Range>
	max_scored( Range&& range, Scorer score, Compare compare = {} ) noexcept( noexcept( mclo::max_scored(
		std::ranges::begin( range ), std::ranges::end( range ), std::move( score ), std::move( compare )
	) ) )
	{
		if constexpr ( std::ranges::borrowed_range<Range> )
		{
			return mclo::max_scored(
				std::ranges::begin( range ), std::ranges::end( range ), std::move( score ), std::move( compare )
			);
		}
		else
		{
			( void )mclo::max_scored(
				std::ranges::begin( range ), std::ranges::end( range ), std::move( score ), std::move( compare )
			);
			return std::ranges::dangling{};
		}
	}

	/// @brief Finds the elements with the smallest and largest scores in a single pass.
	/// @details Each element is scored once via @p score and elements are compared pairwise with @p compare
	/// using at most @c 3*N/2 comparisons, matching @c std::minmax_element tie-breaking semantics.
	/// @tparam It Forward iterator type for the input range.
	/// @tparam Sentinel Sentinel type for @p It.
	/// @tparam Scorer Invocable mapping an element to a comparable score.
	/// @tparam Compare Strict weak ordering comparator on scores.
	/// @param first Iterator to the first element of the range.
	/// @param last Sentinel denoting the end of the range.
	/// @param score Functor producing the score for each element.
	/// @param compare Comparator returning @c true when the first score orders before the second.
	/// @return A pair of iterators to the lowest- and highest-scored elements respectively, or
	/// @c { first, first } (equal to @p last) if the range is empty. On ties, the first lowest-scored
	/// element and the last highest-scored element are returned.
	/// @pre Assigning to a cached score must not modify the input. For @c std::vector<bool>, return a
	/// @c bool by value rather than a writable proxy from @c std::identity.
	/// @pre Scoring the second element of a pair must not invalidate or change the first element's score.
	/// Return a value rather than a reference to scratch storage reused on each call.
	template <std::forward_iterator It, std::sentinel_for<It> Sentinel, typename Scorer, typename Compare = std::less<>>
		requires detail::scored_comparable<It, Scorer, Compare>
	[[nodiscard]] constexpr std::pair<It, It> minmax_scored(
		It first, Sentinel last, Scorer score, Compare compare = {}
	) noexcept( detail::is_nothrow_scored_v<It, Sentinel, Scorer, Compare> )
	{
		if ( first == last )
		{
			return { first, first };
		}

		It min_it = first;
		It max_it = first;

		decltype( auto ) first_elem = *first;
		detail::score_value_t<Scorer, It> min_score(
			std::invoke( score, std::forward<decltype( first_elem )>( first_elem ) )
		);

		if ( ++first == last )
		{
			return { min_it, max_it };
		}

		// Score the second element so min_score and max_score are initialized without copying min_score.
		decltype( auto ) second_elem = *first;
		detail::score_value_t<Scorer, It> max_score(
			std::invoke( score, std::forward<decltype( second_elem )>( second_elem ) )
		);

		if ( static_cast<bool>( std::invoke( compare, std::as_const( max_score ), std::as_const( min_score ) ) ) )
		{
			min_it = first;
			auto temp = std::move( min_score );
			min_score = std::move( max_score );
			max_score = std::move( temp );
		}
		else
		{
			max_it = first;
		}

		++first;

		while ( first != last )
		{
			const It it1 = first;
			decltype( auto ) elem1 = *it1;
			decltype( auto ) score1 = std::invoke( score, std::forward<decltype( elem1 )>( elem1 ) );

			if ( ++first == last )
			{
				if ( static_cast<bool>( std::invoke( compare, std::as_const( score1 ), std::as_const( min_score ) ) ) )
				{
					min_it = it1;
					min_score = std::forward<decltype( score1 )>( score1 );
				}
				else if ( !static_cast<bool>(
							  std::invoke( compare, std::as_const( score1 ), std::as_const( max_score ) )
						  ) )
				{
					max_it = it1;
					max_score = std::forward<decltype( score1 )>( score1 );
				}
				break;
			}

			const It it2 = first;
			decltype( auto ) elem2 = *it2;
			decltype( auto ) score2 = std::invoke( score, std::forward<decltype( elem2 )>( elem2 ) );
			++first;

			if ( static_cast<bool>( std::invoke( compare, std::as_const( score2 ), std::as_const( score1 ) ) ) )
			{
				if ( static_cast<bool>( std::invoke( compare, std::as_const( score2 ), std::as_const( min_score ) ) ) )
				{
					min_it = it2;
					min_score = std::forward<decltype( score2 )>( score2 );
				}
				if ( !static_cast<bool>( std::invoke( compare, std::as_const( score1 ), std::as_const( max_score ) ) ) )
				{
					max_it = it1;
					max_score = std::forward<decltype( score1 )>( score1 );
				}
			}
			else
			{
				if ( static_cast<bool>( std::invoke( compare, std::as_const( score1 ), std::as_const( min_score ) ) ) )
				{
					min_it = it1;
					min_score = std::forward<decltype( score1 )>( score1 );
				}
				if ( !static_cast<bool>( std::invoke( compare, std::as_const( score2 ), std::as_const( max_score ) ) ) )
				{
					max_it = it2;
					max_score = std::forward<decltype( score2 )>( score2 );
				}
			}
		}

		return { min_it, max_it };
	}

	/// @brief Finds the elements with the smallest and largest scores in a range in a single pass.
	/// @details Each element is scored once via @p score and elements are compared pairwise with @p compare
	/// using at most @c 3*N/2 comparisons, matching @c std::minmax_element tie-breaking semantics.
	/// @tparam Range Forward range type.
	/// @tparam Scorer Invocable mapping an element to a comparable score.
	/// @tparam Compare Strict weak ordering comparator on scores.
	/// @param range Input range to search.
	/// @param score Functor producing the score for each element.
	/// @param compare Comparator returning @c true when the first score orders before the second.
	/// @return A pair of iterators to the lowest- and highest-scored elements respectively, or a pair equal to
	/// @c std::ranges::end(range) if the range is empty (or @c std::ranges::dangling if @p range is a
	/// non-borrowed rvalue). On ties, the first lowest-scored element and the last highest-scored element are returned.
	/// @pre Assigning to a cached score must not modify the input. For @c std::vector<bool>, return a
	/// @c bool by value rather than a writable proxy from @c std::identity.
	/// @pre Scoring the second element of a pair must not invalidate or change the first element's score.
	/// Return a value rather than a reference to scratch storage reused on each call.
	template <std::ranges::forward_range Range, typename Scorer, typename Compare = std::less<>>
		requires detail::scored_comparable<std::ranges::iterator_t<Range>, Scorer, Compare>
	[[nodiscard]] constexpr std::pair<std::ranges::borrowed_iterator_t<Range>, std::ranges::borrowed_iterator_t<Range>>
	minmax_scored( Range&& range, Scorer score, Compare compare = {} ) noexcept( noexcept( mclo::minmax_scored(
		std::ranges::begin( range ), std::ranges::end( range ), std::move( score ), std::move( compare )
	) ) )
	{
		if constexpr ( std::ranges::borrowed_range<Range> )
		{
			return mclo::minmax_scored(
				std::ranges::begin( range ), std::ranges::end( range ), std::move( score ), std::move( compare )
			);
		}
		else
		{
			( void )mclo::minmax_scored(
				std::ranges::begin( range ), std::ranges::end( range ), std::move( score ), std::move( compare )
			);
			return { std::ranges::dangling{}, std::ranges::dangling{} };
		}
	}
}
