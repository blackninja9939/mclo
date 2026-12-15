#pragma once

#include "mclo/functional/constant_wrapper.hpp"

#include <version>

#if defined( __cpp_lib_function_ref ) && ( __cpp_lib_function_ref >= 202604L )

#include <functional>

namespace mclo
{
	/// @brief A non-owning wrapper referring to any callable target with a matching call signature.
	using std::function_ref;
}

#else

#include "mclo/debug/assert.hpp"

#include <functional>
#include <memory>
#include <type_traits>
#include <utility>

namespace mclo
{
	template <typename... Signature>
	class function_ref;
}

namespace mclo::detail
{
	// Trivially copyable erased storage able to hold either a pointer to object or a pointer to function.
	union function_ref_storage
	{
		void* obj = nullptr;
		void ( *fn )();
	};

	template <typename T>
	inline constexpr bool is_constant_wrapper = false;

	template <auto Value, typename T>
	inline constexpr bool is_constant_wrapper<constant_wrapper<Value, T>> = true;

	// Maps an unbound compile-time callable to the deduced function_ref signature.
	template <typename Callable>
	struct function_ref_unbound_signature;

	template <typename R, typename... Args>
	struct function_ref_unbound_signature<R ( * )( Args... )>
	{
		using type = R( Args... );
	};

	template <typename R, typename... Args>
	struct function_ref_unbound_signature<R ( * )( Args... ) noexcept>
	{
		using type = R( Args... ) noexcept;
	};

#define MCLO_DETAIL_FUNCTION_REF_UNBOUND_MEMBER( CV, REF, PARAM_REF, NOEXCEPT_KW )                                     \
	template <typename R, typename C, typename... Args>                                                                \
	struct function_ref_unbound_signature<R ( C::* )( Args... ) CV REF NOEXCEPT_KW>                                    \
	{                                                                                                                  \
		using type = R( CV C PARAM_REF, Args... ) NOEXCEPT_KW;                                                         \
	};

	MCLO_DETAIL_FUNCTION_REF_UNBOUND_MEMBER(, , &, )
	MCLO_DETAIL_FUNCTION_REF_UNBOUND_MEMBER(, &, &, )
	MCLO_DETAIL_FUNCTION_REF_UNBOUND_MEMBER(, &&, &&, )
	MCLO_DETAIL_FUNCTION_REF_UNBOUND_MEMBER( const, , &, )
	MCLO_DETAIL_FUNCTION_REF_UNBOUND_MEMBER( const, &, &, )
	MCLO_DETAIL_FUNCTION_REF_UNBOUND_MEMBER( const, &&, &&, )
	MCLO_DETAIL_FUNCTION_REF_UNBOUND_MEMBER(, , &, noexcept )
	MCLO_DETAIL_FUNCTION_REF_UNBOUND_MEMBER(, &, &, noexcept )
	MCLO_DETAIL_FUNCTION_REF_UNBOUND_MEMBER(, &&, &&, noexcept )
	MCLO_DETAIL_FUNCTION_REF_UNBOUND_MEMBER( const, , &, noexcept )
	MCLO_DETAIL_FUNCTION_REF_UNBOUND_MEMBER( const, &, &, noexcept )
	MCLO_DETAIL_FUNCTION_REF_UNBOUND_MEMBER( const, &&, &&, noexcept )

#undef MCLO_DETAIL_FUNCTION_REF_UNBOUND_MEMBER

	template <typename Callable>
	using function_ref_unbound_signature_t = typename function_ref_unbound_signature<Callable>::type;

	// Maps a compile-time callable (with a bound object of type Obj) to the call signature of the
	// resulting function_ref. Pointers to functions and member functions have the implicit object parameter stripped
	// and any noexcept-specifier preserved; a pointer to member data yields R() where R is the type obtained by
	// accessing the member through the bound object.
	template <typename Callable, typename Obj>
	struct function_ref_bound_signature;

	template <typename R, typename First, typename... Rest, typename Obj>
	struct function_ref_bound_signature<R ( * )( First, Rest... ), Obj>
	{
		using type = R( Rest... );
	};

	template <typename R, typename First, typename... Rest, typename Obj>
	struct function_ref_bound_signature<R ( * )( First, Rest... ) noexcept, Obj>
	{
		using type = R( Rest... ) noexcept;
	};

	template <typename M, typename C, typename Obj>
		requires std::is_object_v<M>
	struct function_ref_bound_signature<M C::*, Obj>
	{
		// The trailing () forms the nullary function type R(), where R is the result of accessing the member through
		// the bound object.
		using type = std::invoke_result_t<M C::*, Obj&>();
	};

#define MCLO_DETAIL_FUNCTION_REF_BOUND_MEMBER( CV, REF, NOEXCEPT_KW )                                                  \
	template <typename R, typename C, typename... G, typename Obj>                                                     \
	struct function_ref_bound_signature<R ( C::* )( G... ) CV REF NOEXCEPT_KW, Obj>                                    \
	{                                                                                                                  \
		using type = R( G... ) NOEXCEPT_KW;                                                                            \
	};

	MCLO_DETAIL_FUNCTION_REF_BOUND_MEMBER(, , )
	MCLO_DETAIL_FUNCTION_REF_BOUND_MEMBER(, &, )
	MCLO_DETAIL_FUNCTION_REF_BOUND_MEMBER( const, , )
	MCLO_DETAIL_FUNCTION_REF_BOUND_MEMBER( const, &, )
	MCLO_DETAIL_FUNCTION_REF_BOUND_MEMBER(, , noexcept )
	MCLO_DETAIL_FUNCTION_REF_BOUND_MEMBER(, &, noexcept )
	MCLO_DETAIL_FUNCTION_REF_BOUND_MEMBER( const, , noexcept )
	MCLO_DETAIL_FUNCTION_REF_BOUND_MEMBER( const, &, noexcept )

#undef MCLO_DETAIL_FUNCTION_REF_BOUND_MEMBER

	template <typename Callable, typename Obj>
	using function_ref_bound_signature_t = typename function_ref_bound_signature<Callable, Obj>::type;

	// Shared implementation of every function_ref specialization. function_ref's call operator is always const, so the
	// const-qualifier and noexcept-specifier of the signature only influence how the target is invoked and whether the
	// stored thunk is noexcept. Derived (CRTP) keeps each specialization distinct and ensures self-exclusion and
	// deleted assignment checks match the concrete function_ref type.
	template <typename Derived, typename R, bool IsConst, bool IsNoexcept, typename... Args>
	class function_ref_impl
	{
		template <typename, typename, bool, bool, typename...>
		friend class function_ref_impl;

		using storage = function_ref_storage;
		using thunk_ptr =
			std::conditional_t<IsNoexcept, R ( * )( storage, Args&&... ) noexcept, R ( * )( storage, Args&&... )>;

		template <typename... CallArgs>
		static constexpr bool is_invocable_using = IsNoexcept ? std::is_nothrow_invocable_r_v<R, CallArgs..., Args...>
															  : std::is_invocable_r_v<R, CallArgs..., Args...>;

		template <typename T>
		using target_ptr = std::conditional_t<IsConst, const T*, T*>;

		template <typename T>
		using target_ref = std::conditional_t<IsConst, const T&, T&>;

	protected:
		template <typename T>
		static constexpr bool is_convertible_from_specialization =
			std::is_same_v<T, Derived> || std::is_same_v<T, function_ref<R( Args... ) const noexcept>>
			|| ( !IsConst && std::is_same_v<T, function_ref<R( Args... ) noexcept>> )
			|| ( !IsNoexcept && std::is_same_v<T, function_ref<R( Args... ) const>> );

	public:
		template <typename F>
			requires( std::is_function_v<F> && is_invocable_using<F> )
		function_ref_impl( F* f ) noexcept
		{
			MCLO_DEBUG_ASSERT( f != nullptr, "function_ref constructed from a null function pointer" );
			m_bound.fn = reinterpret_cast<void ( * )()>( f );
			m_thunk = []( storage bound, Args&&... args ) noexcept( IsNoexcept ) -> R {
				const auto target = reinterpret_cast<F*>( bound.fn );
				if constexpr ( std::is_void_v<R> )
				{
					std::invoke( target, std::forward<Args>( args )... );
				}
				else
				{
					return std::invoke( target, std::forward<Args>( args )... );
				}
			};
		}

		template <typename F>
			requires(
				!std::is_same_v<std::remove_cvref_t<F>, Derived> && !detail::is_constant_wrapper<std::remove_cvref_t<F>>
				&& !std::is_member_pointer_v<std::remove_reference_t<F>>
				&& !std::is_function_v<std::remove_reference_t<F>>
				&& !(
					std::is_pointer_v<std::remove_reference_t<F>>
					&& std::is_function_v<std::remove_pointer_t<std::remove_reference_t<F>>>
				)
				&& is_invocable_using<target_ref<std::remove_reference_t<F>>>
			)
		constexpr function_ref_impl( F&& f ) noexcept
		{
			using T = std::remove_reference_t<F>;
			if constexpr ( is_convertible_from_specialization<std::remove_cv_t<T>> )
			{
				m_bound = f.m_bound;
				m_thunk = f.m_thunk;
			}
			else
			{
				m_bound.obj = const_cast<void*>( static_cast<const void*>( std::addressof( f ) ) );
				m_thunk = []( storage bound, Args&&... args ) noexcept( IsNoexcept ) -> R {
					const auto target = static_cast<target_ptr<T>>( bound.obj );
					if constexpr ( std::is_void_v<R> )
					{
						std::invoke( *target, std::forward<Args>( args )... );
					}
					else
					{
						return std::invoke( *target, std::forward<Args>( args )... );
					}
				};
			}
		}

		template <auto f, typename F>
			requires( is_invocable_using<const F&> )
		constexpr function_ref_impl( constant_wrapper<f, F> ) noexcept
		{
			using wrapper = constant_wrapper<f, F>;
			if constexpr ( std::is_pointer_v<F> || std::is_member_pointer_v<F> )
			{
				static_assert( f != nullptr, "function_ref constructed from a null pointer" );
			}
			m_bound.obj = nullptr;
			m_thunk = []( storage, Args&&... args ) noexcept( IsNoexcept ) -> R {
				if constexpr ( std::is_void_v<R> )
				{
					std::invoke( wrapper::value, std::forward<Args>( args )... );
				}
				else
				{
					return std::invoke( wrapper::value, std::forward<Args>( args )... );
				}
			};
		}

		template <auto f, typename F, typename U>
			requires(
				!std::is_rvalue_reference_v<U &&> && !std::is_pointer_v<std::remove_reference_t<U>>
				&& !std::is_same_v<std::remove_cvref_t<U>, Derived>
				&& is_invocable_using<const F&, target_ref<std::remove_reference_t<U>>>
			)
		constexpr function_ref_impl( constant_wrapper<f, F>, U&& obj ) noexcept
		{
			using wrapper = constant_wrapper<f, F>;
			using T = std::remove_reference_t<U>;
			if constexpr ( std::is_pointer_v<F> || std::is_member_pointer_v<F> )
			{
				static_assert( f != nullptr, "function_ref constructed from a null pointer" );
			}
			m_bound.obj = const_cast<void*>( static_cast<const void*>( std::addressof( obj ) ) );
			m_thunk = []( storage bound, Args&&... args ) noexcept( IsNoexcept ) -> R {
				const auto target = static_cast<target_ptr<T>>( bound.obj );
				if constexpr ( std::is_void_v<R> )
				{
					std::invoke( wrapper::value, *target, std::forward<Args>( args )... );
				}
				else
				{
					return std::invoke( wrapper::value, *target, std::forward<Args>( args )... );
				}
			};
		}

		template <auto f, typename F, typename T>
			requires( is_invocable_using<const F&, target_ptr<T>> )
		constexpr function_ref_impl( constant_wrapper<f, F>, T* obj ) noexcept
		{
			using wrapper = constant_wrapper<f, F>;
			if constexpr ( std::is_pointer_v<F> || std::is_member_pointer_v<F> )
			{
				static_assert( f != nullptr, "function_ref constructed from a null pointer" );
			}
			if constexpr ( std::is_member_pointer_v<F> )
			{
				MCLO_DEBUG_ASSERT(
					obj != nullptr, "function_ref constructed from a null object pointer with member pointer"
				);
			}
			m_bound.obj = const_cast<void*>( static_cast<const void*>( obj ) );
			m_thunk = []( storage bound, Args&&... args ) noexcept( IsNoexcept ) -> R {
				if constexpr ( std::is_void_v<R> )
				{
					std::invoke(
						wrapper::value, static_cast<target_ptr<T>>( bound.obj ), std::forward<Args>( args )...
					);
				}
				else
				{
					return std::invoke(
						wrapper::value, static_cast<target_ptr<T>>( bound.obj ), std::forward<Args>( args )...
					);
				}
			};
		}

		constexpr function_ref_impl( const function_ref_impl& ) noexcept = default;
		constexpr function_ref_impl& operator=( const function_ref_impl& ) noexcept = default;

		R operator()( Args... args ) const noexcept( IsNoexcept )
		{
			return m_thunk( m_bound, std::forward<Args>( args )... );
		}

	private:
		storage m_bound{};
		thunk_ptr m_thunk = nullptr;
	};
}

#define MCLO_DETAIL_FUNCTION_REF( CV, NOEXCEPT_KW, IS_CONST, IS_NOEXCEPT )                                             \
	template <typename R, typename... Args>                                                                            \
	class function_ref<R( Args... ) CV NOEXCEPT_KW>                                                                    \
		: public detail::                                                                                              \
			  function_ref_impl<function_ref<R( Args... ) CV NOEXCEPT_KW>, R, IS_CONST, IS_NOEXCEPT, Args...>          \
	{                                                                                                                  \
		using base =                                                                                                   \
			detail::function_ref_impl<function_ref<R( Args... ) CV NOEXCEPT_KW>, R, IS_CONST, IS_NOEXCEPT, Args...>;   \
                                                                                                                       \
	public:                                                                                                            \
		using base::base;                                                                                              \
                                                                                                                       \
		constexpr function_ref( const function_ref& ) noexcept = default;                                              \
		constexpr function_ref& operator=( const function_ref& ) noexcept = default;                                   \
                                                                                                                       \
		template <typename T>                                                                                          \
			requires( !base::template is_convertible_from_specialization<T> && !std::is_pointer_v<T>                   \
					  && !detail::is_constant_wrapper<T> )                                                             \
		function_ref& operator=( T ) = delete;                                                                         \
	};

namespace mclo
{
	/// @brief A non-owning wrapper referring to any callable target with a matching call signature.
	/// @details A polyfill for C++26 @c std::function_ref, used when the standard library does not provide it. It
	/// stores a reference to a callable together with a thunk that invokes it, without owning or copying the target.
	/// The const-qualifier and noexcept-specifier of the call signature are honoured; ref-qualified and C-variadic
	/// signatures are not supported. See @c std::function_ref for the full interface.
	/// @tparam R The return type of the call signature.
	/// @tparam Args The parameter types of the call signature.
	MCLO_DETAIL_FUNCTION_REF(, , false, false )
	MCLO_DETAIL_FUNCTION_REF(, noexcept, false, true )
	MCLO_DETAIL_FUNCTION_REF( const, , true, false )
	MCLO_DETAIL_FUNCTION_REF( const, noexcept, true, true )
}

#undef MCLO_DETAIL_FUNCTION_REF

namespace mclo
{

	template <typename F>
		requires std::is_function_v<F>
	function_ref( F* ) -> function_ref<F>;

	template <auto f, typename F>
		requires requires { typename detail::function_ref_unbound_signature_t<F>; }
	function_ref( constant_wrapper<f, F> ) -> function_ref<detail::function_ref_unbound_signature_t<F>>;

	template <auto f, typename F, typename T>
		requires requires { typename detail::function_ref_bound_signature_t<F, T>; }
	function_ref( constant_wrapper<f, F>, T&& ) -> function_ref<detail::function_ref_bound_signature_t<F, T>>;
}

#endif
