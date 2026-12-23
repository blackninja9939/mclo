#pragma once

#include "mclo/platform/attributes.hpp"

#include <concepts>
#include <functional>
#include <type_traits>
#include <utility>

namespace mclo
{
	template <typename Derived>
	struct pipeable_closure;

	namespace detail
	{
		struct pipeable_closure_base;

		template <typename T>
		concept is_pipeable_closure = std::derived_from<std::remove_cvref_t<T>, pipeable_closure_base>;

		template <typename First, typename Second>
		struct composed_pipeable;

		struct pipeable_closure_base
		{
			template <typename Lhs, typename Closure>
				requires( !is_pipeable_closure<Lhs> && is_pipeable_closure<Closure> && std::invocable<Closure, Lhs> )
			[[nodiscard]] friend constexpr decltype( auto ) operator|(
				Lhs&& lhs, Closure&& closure
			) noexcept( std::is_nothrow_invocable_v<Closure, Lhs> )
			{
				return std::invoke( std::forward<Closure>( closure ), std::forward<Lhs>( lhs ) );
			}

			template <typename First, typename Second>
				requires(
					is_pipeable_closure<First> && is_pipeable_closure<Second>
					&& std::constructible_from<std::decay_t<First>, First>
					&& std::constructible_from<std::decay_t<Second>, Second>
				)
			[[nodiscard]] friend constexpr auto operator|( First&& first, Second&& second ) noexcept(
				std::is_nothrow_constructible_v<std::decay_t<First>, First>
				&& std::is_nothrow_constructible_v<std::decay_t<Second>, Second>
			)
			{
				return composed_pipeable<std::decay_t<First>, std::decay_t<Second>>(
					std::forward<First>( first ), std::forward<Second>( second )
				);
			}
		};

		template <typename First, typename Second>
		struct composed_pipeable : pipeable_closure<composed_pipeable<First, Second>>
		{
			MCLO_NO_UNIQUE_ADDRESS First m_first;
			MCLO_NO_UNIQUE_ADDRESS Second m_second;

			template <typename F, typename S>
			constexpr composed_pipeable(
				F&& first, S&& second
			) noexcept( std::is_nothrow_constructible_v<First, F> && std::is_nothrow_constructible_v<Second, S> )
				: m_first( std::forward<F>( first ) )
				, m_second( std::forward<S>( second ) )
			{
			}

			template <typename Arg>
				requires( std::invocable<First&, Arg> && std::invocable<Second&, std::invoke_result_t<First&, Arg>> )
			[[nodiscard]] constexpr decltype( auto ) operator()( Arg&& arg ) & noexcept(
				std::is_nothrow_invocable_v<First&, Arg>
				&& std::is_nothrow_invocable_v<Second&, std::invoke_result_t<First&, Arg>>
			)
			{
				return std::invoke( m_second, std::invoke( m_first, std::forward<Arg>( arg ) ) );
			}

			template <typename Arg>
				requires(
					std::invocable<const First&, Arg>
					&& std::invocable<const Second&, std::invoke_result_t<const First&, Arg>>
				)
			[[nodiscard]] constexpr decltype( auto ) operator()( Arg&& arg ) const& noexcept(
				std::is_nothrow_invocable_v<const First&, Arg>
				&& std::is_nothrow_invocable_v<const Second&, std::invoke_result_t<const First&, Arg>>
			)
			{
				return std::invoke( m_second, std::invoke( m_first, std::forward<Arg>( arg ) ) );
			}

			template <typename Arg>
				requires( std::invocable<First, Arg> && std::invocable<Second, std::invoke_result_t<First, Arg>> )
			[[nodiscard]] constexpr decltype( auto ) operator()( Arg&& arg ) && noexcept(
				std::is_nothrow_invocable_v<First, Arg>
				&& std::is_nothrow_invocable_v<Second, std::invoke_result_t<First, Arg>>
			)
			{
				return std::invoke(
					std::move( m_second ), std::invoke( std::move( m_first ), std::forward<Arg>( arg ) )
				);
			}

			template <typename Arg>
				requires(
					std::invocable<const First, Arg>
					&& std::invocable<const Second, std::invoke_result_t<const First, Arg>>
				)
			[[nodiscard]] constexpr decltype( auto ) operator()( Arg&& arg ) const&& noexcept(
				std::is_nothrow_invocable_v<const First, Arg>
				&& std::is_nothrow_invocable_v<const Second, std::invoke_result_t<const First, Arg>>
			)
			{
				return std::invoke(
					std::move( m_second ), std::invoke( std::move( m_first ), std::forward<Arg>( arg ) )
				);
			}
		};
	}

	/// @brief CRTP base class enabling @c lhs | closure invocation and @c closure_a | closure_b pipeline composition.
	/// @details Similar to C++23's @c std::ranges::range_adaptor_closure, but works with any left-hand operand type
	/// (ranges, graphs, values, etc.) and is discovered via ADL from any namespace.
	/// @code
	/// struct negate_fn : mclo::pipeable_closure<negate_fn>
	/// {
	///     constexpr int operator()( const int x ) const noexcept { return -x; }
	/// };
	/// inline constexpr negate_fn negate{};
	///
	/// constexpr int y = 5 | negate; // -5
	/// @endcode
	/// @tparam Derived The derived callable type.
	template <typename Derived>
	struct pipeable_closure : detail::pipeable_closure_base
	{
	};

	/// @brief Wraps an arbitrary callable into a @ref pipeable_closure supporting both direct calls and @c | piping.
	/// @code
	/// constexpr auto times_two = mclo::pipeable( []( const int x ) { return x * 2; } );
	/// constexpr auto add_one = mclo::pipeable( []( const int x ) { return x + 1; } );
	/// constexpr auto pipeline = times_two | add_one;
	/// constexpr int value = 5 | pipeline; // 11
	/// @endcode
	/// @tparam Fn Callable type to wrap.
	template <typename Fn>
	struct pipeable : pipeable_closure<pipeable<Fn>>
	{
		MCLO_NO_UNIQUE_ADDRESS Fn m_fn;

		/// @brief Constructs a pipeable wrapper from @p fn.
		/// @param fn Callable to store.
		template <typename F>
			requires( !std::same_as<std::remove_cvref_t<F>, pipeable> && std::constructible_from<Fn, F> )
		constexpr explicit pipeable( F&& fn ) noexcept( std::is_nothrow_constructible_v<Fn, F> )
			: m_fn( std::forward<F>( fn ) )
		{
		}

		/// @brief Invokes the wrapped callable with @p args.
		template <typename... Args>
			requires std::invocable<Fn&, Args...>
		[[nodiscard]] constexpr decltype( auto ) operator()(
			Args&&... args
		) & noexcept( std::is_nothrow_invocable_v<Fn&, Args...> )
		{
			return std::invoke( m_fn, std::forward<Args>( args )... );
		}

		/// @brief Invokes the wrapped callable with @p args.
		template <typename... Args>
			requires std::invocable<const Fn&, Args...>
		[[nodiscard]] constexpr decltype( auto ) operator()(
			Args&&... args
		) const& noexcept( std::is_nothrow_invocable_v<const Fn&, Args...> )
		{
			return std::invoke( m_fn, std::forward<Args>( args )... );
		}

		/// @brief Invokes the wrapped callable with @p args.
		template <typename... Args>
			requires std::invocable<Fn, Args...>
		[[nodiscard]] constexpr decltype( auto ) operator()(
			Args&&... args
		) && noexcept( std::is_nothrow_invocable_v<Fn, Args...> )
		{
			return std::invoke( std::move( m_fn ), std::forward<Args>( args )... );
		}

		/// @brief Invokes the wrapped callable with @p args.
		template <typename... Args>
			requires std::invocable<const Fn, Args...>
		[[nodiscard]] constexpr decltype( auto ) operator()(
			Args&&... args
		) const&& noexcept( std::is_nothrow_invocable_v<const Fn, Args...> )
		{
			return std::invoke( std::move( m_fn ), std::forward<Args>( args )... );
		}
	};

	template <typename Fn>
	pipeable( Fn ) -> pipeable<std::decay_t<Fn>>;
}
