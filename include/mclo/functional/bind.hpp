#pragma once

#include "mclo/platform/attributes.hpp"

#include <cstddef>
#include <functional>
#include <tuple>
#include <type_traits>
#include <utility>
#include <version>

namespace mclo
{
	namespace detail
	{
		template <bool IsFront, typename Func, typename Tuple, std::size_t... Indices, typename... CallArgs>
		constexpr decltype( auto )
		invoke_partial( Func&& func, Tuple&& bound_args, std::index_sequence<Indices...>, CallArgs&&... call_args ) noexcept(
			IsFront ? std::is_nothrow_invocable_v<
						  Func,
						  decltype( std::get<Indices>( std::forward<Tuple>( bound_args ) ) )...,
						  CallArgs...>
					: std::is_nothrow_invocable_v<
						  Func,
						  CallArgs...,
						  decltype( std::get<Indices>( std::forward<Tuple>( bound_args ) ) )...>
		)
		{
			if constexpr ( IsFront )
			{
				return std::invoke(
					std::forward<Func>( func ),
					std::get<Indices>( std::forward<Tuple>( bound_args ) )...,
					std::forward<CallArgs>( call_args )...
				);
			}
			else
			{
				return std::invoke(
					std::forward<Func>( func ),
					std::forward<CallArgs>( call_args )...,
					std::get<Indices>( std::forward<Tuple>( bound_args ) )...
				);
			}
		}

		template <bool IsFront, typename FD, typename... BoundArgs>
		class bind_partial_t
		{
			using index_sequence = std::index_sequence_for<BoundArgs...>;

		public:
			template <typename F, typename... Args>
			constexpr explicit bind_partial_t( std::in_place_t, F&& func, Args&&... bound_args ) noexcept(
				std::is_nothrow_constructible_v<FD, F> && ( std::is_nothrow_constructible_v<BoundArgs, Args> && ... )
			)
				: m_func( std::forward<F>( func ) )
				, m_bound_args( std::forward<Args>( bound_args )... )
			{
			}

			template <typename... CallArgs>
				requires(
					IsFront ? std::is_invocable_v<FD&, BoundArgs&..., CallArgs...>
							: std::is_invocable_v<FD&, CallArgs..., BoundArgs&...>
				)
			constexpr decltype( auto ) operator()( CallArgs&&... call_args ) & noexcept(
				IsFront ? std::is_nothrow_invocable_v<FD&, BoundArgs&..., CallArgs...>
						: std::is_nothrow_invocable_v<FD&, CallArgs..., BoundArgs&...>
			)
			{
				return invoke_partial<IsFront>(
					m_func, m_bound_args, index_sequence{}, std::forward<CallArgs>( call_args )...
				);
			}

			template <typename... CallArgs>
				requires(
					IsFront ? std::is_invocable_v<const FD&, const BoundArgs&..., CallArgs...>
							: std::is_invocable_v<const FD&, CallArgs..., const BoundArgs&...>
				)
			constexpr decltype( auto ) operator()( CallArgs&&... call_args ) const& noexcept(
				IsFront ? std::is_nothrow_invocable_v<const FD&, const BoundArgs&..., CallArgs...>
						: std::is_nothrow_invocable_v<const FD&, CallArgs..., const BoundArgs&...>
			)
			{
				return invoke_partial<IsFront>(
					m_func, m_bound_args, index_sequence{}, std::forward<CallArgs>( call_args )...
				);
			}

			template <typename... CallArgs>
				requires(
					IsFront ? std::is_invocable_v<FD &&, BoundArgs && ..., CallArgs...>
							: std::is_invocable_v<FD &&, CallArgs..., BoundArgs && ...>
				)
			constexpr decltype( auto ) operator()( CallArgs&&... call_args ) && noexcept(
				IsFront ? std::is_nothrow_invocable_v<FD&&, BoundArgs&&..., CallArgs...>
						: std::is_nothrow_invocable_v<FD&&, CallArgs..., BoundArgs&&...>
			)
			{
				return invoke_partial<IsFront>(
					std::move( m_func ),
					std::move( m_bound_args ),
					index_sequence{},
					std::forward<CallArgs>( call_args )...
				);
			}

			template <typename... CallArgs>
				requires(
					IsFront ? std::is_invocable_v<const FD &&, const BoundArgs && ..., CallArgs...>
							: std::is_invocable_v<const FD &&, CallArgs..., const BoundArgs && ...>
				)
			constexpr decltype( auto ) operator()( CallArgs&&... call_args ) const&& noexcept(
				IsFront ? std::is_nothrow_invocable_v<const FD&&, const BoundArgs&&..., CallArgs...>
						: std::is_nothrow_invocable_v<const FD&&, CallArgs..., const BoundArgs&&...>
			)
			{
				return invoke_partial<IsFront>(
					std::move( m_func ),
					std::move( m_bound_args ),
					index_sequence{},
					std::forward<CallArgs>( call_args )...
				);
			}

		private:
			MCLO_NO_UNIQUE_ADDRESS FD m_func;
			MCLO_NO_UNIQUE_ADDRESS std::tuple<BoundArgs...> m_bound_args;
		};

		template <bool IsFront, auto ConstFunc, typename... BoundArgs>
		class bind_partial_nttp_t
		{
			using func_type = const decltype( ConstFunc )&;
			using index_sequence = std::index_sequence_for<BoundArgs...>;

		public:
			template <typename... Args>
			constexpr explicit bind_partial_nttp_t( std::in_place_t, Args&&... bound_args ) noexcept(
				( std::is_nothrow_constructible_v<BoundArgs, Args> && ... )
			)
				: m_bound_args( std::forward<Args>( bound_args )... )
			{
			}

			template <typename... CallArgs>
				requires(
					IsFront ? std::is_invocable_v<func_type, BoundArgs&..., CallArgs...>
							: std::is_invocable_v<func_type, CallArgs..., BoundArgs&...>
				)
			constexpr decltype( auto ) operator()( CallArgs&&... call_args ) & noexcept(
				IsFront ? std::is_nothrow_invocable_v<func_type, BoundArgs&..., CallArgs...>
						: std::is_nothrow_invocable_v<func_type, CallArgs..., BoundArgs&...>
			)
			{
				return invoke_partial<IsFront>(
					static_cast<func_type>( ConstFunc ),
					m_bound_args,
					index_sequence{},
					std::forward<CallArgs>( call_args )...
				);
			}

			template <typename... CallArgs>
				requires(
					IsFront ? std::is_invocable_v<func_type, const BoundArgs&..., CallArgs...>
							: std::is_invocable_v<func_type, CallArgs..., const BoundArgs&...>
				)
			constexpr decltype( auto ) operator()( CallArgs&&... call_args ) const& noexcept(
				IsFront ? std::is_nothrow_invocable_v<func_type, const BoundArgs&..., CallArgs...>
						: std::is_nothrow_invocable_v<func_type, CallArgs..., const BoundArgs&...>
			)
			{
				return invoke_partial<IsFront>(
					static_cast<func_type>( ConstFunc ),
					m_bound_args,
					index_sequence{},
					std::forward<CallArgs>( call_args )...
				);
			}

			template <typename... CallArgs>
				requires(
					IsFront ? std::is_invocable_v<func_type, BoundArgs && ..., CallArgs...>
							: std::is_invocable_v<func_type, CallArgs..., BoundArgs && ...>
				)
			constexpr decltype( auto ) operator()( CallArgs&&... call_args ) && noexcept(
				IsFront ? std::is_nothrow_invocable_v<func_type, BoundArgs&&..., CallArgs...>
						: std::is_nothrow_invocable_v<func_type, CallArgs..., BoundArgs&&...>
			)
			{
				return invoke_partial<IsFront>(
					static_cast<func_type>( ConstFunc ),
					std::move( m_bound_args ),
					index_sequence{},
					std::forward<CallArgs>( call_args )...
				);
			}

			template <typename... CallArgs>
				requires(
					IsFront ? std::is_invocable_v<func_type, const BoundArgs && ..., CallArgs...>
							: std::is_invocable_v<func_type, CallArgs..., const BoundArgs && ...>
				)
			constexpr decltype( auto ) operator()( CallArgs&&... call_args ) const&& noexcept(
				IsFront ? std::is_nothrow_invocable_v<func_type, const BoundArgs&&..., CallArgs...>
						: std::is_nothrow_invocable_v<func_type, CallArgs..., const BoundArgs&&...>
			)
			{
				return invoke_partial<IsFront>(
					static_cast<func_type>( ConstFunc ),
					std::move( m_bound_args ),
					index_sequence{},
					std::forward<CallArgs>( call_args )...
				);
			}

		private:
			MCLO_NO_UNIQUE_ADDRESS std::tuple<BoundArgs...> m_bound_args;
		};
	}

#if defined( __cpp_lib_bind_front ) && ( __cpp_lib_bind_front >= 202306L )
	using std::bind_front;
#else
	/// @brief Binds @p args to the front of the callable @p func.
	/// @details A polyfill for C++20/C++26 @c std::bind_front supporting all cv/ref-qualified call operators, SFINAE
	/// invocability, and conditional @c noexcept propagation.
	/// @tparam Func The callable type to wrap.
	/// @tparam Args The types of the arguments to bind to the front.
	/// @param func The callable to invoke.
	/// @param args The arguments to bind to the front of each call.
	/// @return A forwarding call wrapper invoking @p func with @p args prepended to call-site arguments.
	template <typename Func, typename... Args>
	[[nodiscard]] constexpr auto bind_front( Func&& func, Args&&... args ) noexcept(
		std::is_nothrow_constructible_v<std::decay_t<Func>, Func>
		&& ( std::is_nothrow_constructible_v<std::decay_t<Args>, Args> && ... )
	)
	{
		using fd_t = std::decay_t<Func>;
		static_assert( std::is_constructible_v<fd_t, Func> && std::is_move_constructible_v<fd_t> );
		static_assert(
			( ( std::is_constructible_v<std::decay_t<Args>, Args> && std::is_move_constructible_v<std::decay_t<Args>> )
			  && ... )
		);
		return detail::bind_partial_t<true, fd_t, std::decay_t<Args>...>(
			std::in_place, std::forward<Func>( func ), std::forward<Args>( args )...
		);
	}

	/// @brief Binds @p args to the front of the compile-time callable @p ConstFunc.
	/// @details Like @c std::bind_front but the callable is supplied as a non-type template parameter, so it is baked
	/// into the type and stored with no runtime footprint.
	/// @tparam ConstFunc The callable to invoke, supplied as a non-type template parameter.
	/// @tparam Args The types of the arguments to bind to the front.
	/// @param args The arguments to bind to the front of each call.
	/// @return A forwarding call wrapper invoking @p ConstFunc with @p args prepended to call-site arguments.
	template <auto ConstFunc, typename... Args>
	[[nodiscard]] constexpr auto bind_front( Args&&... args ) noexcept(
		( std::is_nothrow_constructible_v<std::decay_t<Args>, Args> && ... )
	)
	{
		using func_type = decltype( ConstFunc );
		if constexpr ( std::is_pointer_v<func_type> || std::is_member_pointer_v<func_type> )
		{
			static_assert( ConstFunc != nullptr );
		}
		static_assert(
			( ( std::is_constructible_v<std::decay_t<Args>, Args> && std::is_move_constructible_v<std::decay_t<Args>> )
			  && ... )
		);
		return detail::bind_partial_nttp_t<true, ConstFunc, std::decay_t<Args>...>(
			std::in_place, std::forward<Args>( args )...
		);
	}
#endif

#if defined( __cpp_lib_bind_back ) && ( __cpp_lib_bind_back >= 202306L )
	using std::bind_back;
#else
	/// @brief Binds @p args to the back of the callable @p func.
	/// @details A polyfill for C++23/C++26 @c std::bind_back supporting all cv/ref-qualified call operators, SFINAE
	/// invocability, and conditional @c noexcept propagation.
	/// @tparam Func The callable type to wrap.
	/// @tparam Args The types of the arguments to bind to the back.
	/// @param func The callable to invoke.
	/// @param args The arguments to bind to the back of each call.
	/// @return A forwarding call wrapper invoking @p func with @p args appended to call-site arguments.
	template <typename Func, typename... Args>
	[[nodiscard]] constexpr auto bind_back( Func&& func, Args&&... args ) noexcept(
		std::is_nothrow_constructible_v<std::decay_t<Func>, Func>
		&& ( std::is_nothrow_constructible_v<std::decay_t<Args>, Args> && ... )
	)
	{
		using fd_t = std::decay_t<Func>;
		static_assert( std::is_constructible_v<fd_t, Func> && std::is_move_constructible_v<fd_t> );
		static_assert(
			( ( std::is_constructible_v<std::decay_t<Args>, Args> && std::is_move_constructible_v<std::decay_t<Args>> )
			  && ... )
		);
		return detail::bind_partial_t<false, fd_t, std::decay_t<Args>...>(
			std::in_place, std::forward<Func>( func ), std::forward<Args>( args )...
		);
	}

	/// @brief Binds @p args to the back of the compile-time callable @p ConstFunc.
	/// @details Like @c std::bind_back but the callable is supplied as a non-type template parameter, so it is baked
	/// into the type and stored with no runtime footprint.
	/// @tparam ConstFunc The callable to invoke, supplied as a non-type template parameter.
	/// @tparam Args The types of the arguments to bind to the back.
	/// @param args The arguments to bind to the back of each call.
	/// @return A forwarding call wrapper invoking @p ConstFunc with @p args appended to call-site arguments.
	template <auto ConstFunc, typename... Args>
	[[nodiscard]] constexpr auto bind_back( Args&&... args ) noexcept(
		( std::is_nothrow_constructible_v<std::decay_t<Args>, Args> && ... )
	)
	{
		using func_type = decltype( ConstFunc );
		if constexpr ( std::is_pointer_v<func_type> || std::is_member_pointer_v<func_type> )
		{
			static_assert( ConstFunc != nullptr );
		}
		static_assert(
			( ( std::is_constructible_v<std::decay_t<Args>, Args> && std::is_move_constructible_v<std::decay_t<Args>> )
			  && ... )
		);
		return detail::bind_partial_nttp_t<false, ConstFunc, std::decay_t<Args>...>(
			std::in_place, std::forward<Args>( args )...
		);
	}
#endif
}
