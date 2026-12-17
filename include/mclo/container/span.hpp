#pragma once

#include "mclo/debug/assert.hpp"

#include <array>
#include <concepts>
#include <cstddef>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <memory>
#include <ranges>
#include <stdexcept>
#include <type_traits>

namespace mclo
{
	/// @brief Sentinel extent value indicating a @ref span whose size is determined at run time.
	inline constexpr std::size_t dynamic_extent = std::numeric_limits<std::size_t>::max();

	template <typename T, std::size_t Extent = dynamic_extent>
	class span;

	namespace detail
	{
		template <typename T, std::size_t Extent>
		struct span_base
		{
			constexpr span_base() noexcept = default;
			constexpr span_base( T* const data, const std::size_t ) noexcept
				: m_data( data )
			{
			}

			T* m_data = nullptr;
			static constexpr std::size_t m_size = Extent;
		};

		template <typename T>
		struct span_base<T, dynamic_extent>
		{
			constexpr span_base() noexcept = default;
			constexpr span_base( T* const data, const std::size_t size ) noexcept
				: m_data( data )
				, m_size( size )
			{
			}

			T* m_data = nullptr;
			std::size_t m_size = 0;
		};

		template <typename Range>
		constexpr bool banned_span_conversion = std::is_array_v<Range>;

		template <typename T, std::size_t N>
		constexpr bool banned_span_conversion<std::array<T, N>> = true;

		template <typename T, std::size_t N>
		constexpr bool banned_span_conversion<mclo::span<T, N>> = true;

		template <typename From, typename To>
		constexpr bool valid_pointer_conversion = std::is_convertible_v<From ( * )[], To ( * )[]>;

		template <typename T>
		constexpr std::size_t span_deduced_extent = dynamic_extent;

		template <typename T>
			requires( std::is_integral_v<std::remove_cvref_t<decltype( T::value )>>
					  && !std::is_same_v<std::remove_cvref_t<decltype( T::value )>, bool>
					  && std::convertible_to<T, decltype( T::value )>
					  && std::equality_comparable_with<T, decltype( T::value )>
					  && std::bool_constant<T() == T::value>::value
					  && std::bool_constant<static_cast<decltype( T::value )>( T() ) == T::value>::value )
		constexpr std::size_t span_deduced_extent<T> = { T::value };

		template <typename It, typename T>
		concept span_compatible_iterator = std::contiguous_iterator<It>
			&& valid_pointer_conversion<std::remove_reference_t<std::iter_reference_t<It>>, T>;

		// clang-format off
		template <typename Range, typename T>
		concept span_compatible_range = std::ranges::contiguous_range<Range>
			&& std::ranges::sized_range<Range>
			&& ( std::is_const_v<T> || std::ranges::borrowed_range<Range> )
			&& ( !banned_span_conversion<std::remove_cvref_t<Range>> )
			&& valid_pointer_conversion<std::remove_reference_t<std::ranges::range_reference_t<Range>>, T>;
		// clang-format on
	}

	/// @brief Non-owning view over a contiguous sequence of objects.
	/// @details Mirrors @c std::span with debug bounds assertions, C++23 @c cbegin/@c cend, and C++26 @c at() and
	/// @c std::initializer_list construction.
	/// @tparam T The element type (may be cv-qualified; must be a non-abstract object type).
	/// @tparam Extent Static number of elements, or @ref dynamic_extent for runtime-sized spans.
	template <typename T, std::size_t Extent>
	class span : private detail::span_base<T, Extent>
	{
		static_assert( std::is_object_v<T>, "span element type must be an object type" );
		static_assert( !std::is_abstract_v<T>, "span element type must not be abstract" );

	private:
		using base = detail::span_base<T, Extent>;
		using base::m_data;
		using base::m_size;

	public:
		using element_type = T;
		using value_type = std::remove_cv_t<T>;
		using size_type = std::size_t;
		using difference_type = std::ptrdiff_t;
		using pointer = T*;
		using const_pointer = const T*;
		using reference = T&;
		using const_reference = const T&;
		using iterator = pointer;
		using const_iterator = const_pointer;
		using reverse_iterator = std::reverse_iterator<iterator>;
		using const_reverse_iterator = std::reverse_iterator<const_iterator>;

		/// @brief The static extent, or @ref dynamic_extent if dynamically sized.
		static constexpr std::size_t extent = Extent;

		/// @brief Constructs an empty span (enabled only for zero or dynamic extent).
		constexpr span() noexcept
			requires( extent == 0 || extent == dynamic_extent )
		= default;

		/// @brief Constructs a span over @p count elements starting at @p first.
		/// @param first Contiguous iterator to the first element.
		/// @param count Number of elements in the sequence.
		template <detail::span_compatible_iterator<T> It>
		explicit( extent != dynamic_extent ) constexpr span( const It first, const size_type count ) noexcept
			: base( std::to_address( first ), count )
		{
			if constexpr ( extent != dynamic_extent )
			{
				MCLO_DEBUG_ASSERT( count == extent, "Count was not actually equal to static extent" );
			}
		}

		/// @brief Constructs a span over the half-open range [@p first, @p last).
		/// @param first Contiguous iterator to the first element.
		/// @param last Sized sentinel denoting the end of the sequence.
		template <detail::span_compatible_iterator<T> It, std::sized_sentinel_for<It> Sentinel>
			requires( !std::is_convertible_v<Sentinel, size_type> )
		explicit( extent != dynamic_extent ) constexpr span( const It first, const Sentinel last ) noexcept(
			noexcept( last - first )
		)
			: base( std::to_address( first ), static_cast<size_type>( last - first ) )
		{
			MCLO_DEBUG_ASSERT( last - first >= 0, "Iterator pair distance must be non-negative" );
			if constexpr ( extent != dynamic_extent )
			{
				MCLO_DEBUG_ASSERT(
					static_cast<size_type>( last - first ) == extent,
					"Iterator pair distance was not actually equal to static extent"
				);
			}
		}

		/// @brief Constructs a span over a built-in array.
		template <std::size_t N>
			requires( extent == dynamic_extent || N == extent )
		constexpr span( std::type_identity_t<element_type> ( &arr )[ N ] ) noexcept
			: base( arr, N )
		{
		}

		/// @brief Constructs a span over a mutable @c std::array.
		template <typename U, std::size_t N>
			requires( ( extent == dynamic_extent || N == extent ) && detail::valid_pointer_conversion<U, element_type> )
		constexpr span( std::array<U, N>& arr ) noexcept
			: base( arr.data(), N )
		{
		}

		/// @brief Constructs a span over a @c const @c std::array.
		template <typename U, std::size_t N>
			requires(
				( extent == dynamic_extent || N == extent ) && detail::valid_pointer_conversion<const U, element_type>
			)
		constexpr span( const std::array<U, N>& arr ) noexcept
			: base( arr.data(), N )
		{
		}

		/// @brief Constructs a span over a contiguous sized range.
		template <detail::span_compatible_range<element_type> Range>
		explicit( extent != dynamic_extent ) constexpr span( Range&& range ) noexcept(
			noexcept( std::ranges::data( range ) ) && noexcept( std::ranges::size( range ) )
		)
			: base( std::ranges::data( range ), std::ranges::size( range ) )
		{
			if constexpr ( extent != dynamic_extent )
			{
				MCLO_DEBUG_ASSERT(
					std::ranges::size( range ) == extent, "Range distance was not actually equal to static extent"
				);
			}
		}

		/// @brief Constructs a const-element span from an initializer list.
		explicit( extent != dynamic_extent ) constexpr span( std::initializer_list<value_type> init_list ) noexcept
			requires( std::is_const_v<element_type> )
			: base( init_list.begin(), init_list.size() )
		{
			if constexpr ( extent != dynamic_extent )
			{
				MCLO_DEBUG_ASSERT(
					init_list.size() == extent, "Range distance was not actually equal to static extent"
				);
			}
		}

		/// @brief Converting constructor from another @ref span with compatible element type and extent.
		template <typename U, std::size_t N>
			requires(
				( extent == dynamic_extent || N == dynamic_extent || extent == N )
				&& detail::valid_pointer_conversion<U, element_type>
			)
		explicit( extent != dynamic_extent && N == dynamic_extent ) constexpr span( const span<U, N>& other ) noexcept
			: base( other.data(), other.size() )
		{
			if constexpr ( extent != dynamic_extent )
			{
				MCLO_DEBUG_ASSERT( other.size() == extent, "Other span size was not actually equal to static extent" );
			}
		}

		constexpr span( const span& other ) noexcept = default;
		constexpr span& operator=( const span& other ) noexcept = default;

		/// @brief Returns a reference to the first element.
		/// @pre The span must not be empty.
		[[nodiscard]] constexpr reference front() const noexcept
		{
			MCLO_DEBUG_ASSERT( m_size != 0, "Span is empty" );
			return *m_data;
		}

		/// @brief Returns a reference to the last element.
		/// @pre The span must not be empty.
		[[nodiscard]] constexpr reference back() const noexcept
		{
			MCLO_DEBUG_ASSERT( m_size != 0, "Span is empty" );
			return m_data[ m_size - 1 ];
		}

		/// @brief Returns a reference to the element at @p index.
		/// @pre @p index < @ref size().
		[[nodiscard]] constexpr reference operator[]( const size_type index ) const noexcept
		{
			MCLO_DEBUG_ASSERT( index < m_size, "Index out of bounds" );
			return m_data[ index ];
		}

		/// @brief Returns a reference to the element at @p index with bounds checking.
		/// @throws std::out_of_range If @p index >= @ref size().
		[[nodiscard]] constexpr reference at( const size_type index ) const
		{
			if ( index >= m_size )
			{
				throw std::out_of_range( "Index out of bounds" );
			}
			return m_data[ index ];
		}

		/// @brief Returns a pointer to the beginning of the sequence.
		[[nodiscard]] constexpr pointer data() const noexcept
		{
			return m_data;
		}

		/// @brief Returns the number of elements in the span.
		[[nodiscard]] constexpr size_type size() const noexcept
		{
			return m_size;
		}

		/// @brief Returns the size of the sequence in bytes.
		[[nodiscard]] constexpr size_type size_bytes() const noexcept
		{
			return m_size * sizeof( element_type );
		}

		/// @brief Returns @c true if the span is empty.
		[[nodiscard]] constexpr bool empty() const noexcept
		{
			return m_size == 0;
		}

		/// @brief Obtains a static-extent subspan of the first @p Count elements.
		template <std::size_t Count>
		[[nodiscard]] constexpr auto first() const noexcept
		{
			if constexpr ( extent != dynamic_extent )
			{
				static_assert( Count <= Extent, "Count is out of range" );
			}
			else
			{
				MCLO_DEBUG_ASSERT( Count <= m_size, "Count is out of range" );
			}
			return span<element_type, Count>( m_data, Count );
		}

		/// @brief Obtains a dynamic-extent subspan of the first @p count elements.
		[[nodiscard]] constexpr auto first( const size_type count ) const noexcept
		{
			MCLO_DEBUG_ASSERT( count <= m_size, "Count is out of range" );
			return span<element_type, dynamic_extent>( m_data, count );
		}

		/// @brief Obtains a static-extent subspan of the last @p Count elements.
		template <std::size_t Count>
		[[nodiscard]] constexpr auto last() const noexcept
		{
			if constexpr ( extent != dynamic_extent )
			{
				static_assert( Count <= Extent, "Count is out of range" );
			}
			else
			{
				MCLO_DEBUG_ASSERT( Count <= m_size, "Count is out of range" );
			}
			return span<element_type, Count>( m_data + ( m_size - Count ), Count );
		}

		/// @brief Obtains a dynamic-extent subspan of the last @p count elements.
		[[nodiscard]] constexpr auto last( const size_type count ) const noexcept
		{
			MCLO_DEBUG_ASSERT( count <= m_size, "Count is out of range" );
			return span<element_type, dynamic_extent>( m_data + ( m_size - count ), count );
		}

		/// @brief Obtains a subspan of @p Count elements starting at @p Offset.
		template <std::size_t Offset, std::size_t Count = dynamic_extent>
		[[nodiscard]] constexpr auto subspan() const noexcept
		{
			static_assert( Offset <= extent, "Offset is out of range" );
			static_assert( Count == dynamic_extent || Count <= extent - Offset, "Count is out of range" );
			if constexpr ( extent == dynamic_extent )
			{
				MCLO_DEBUG_ASSERT( Offset <= m_size, "Offset is out of range" );
				if constexpr ( Count != dynamic_extent )
				{
					MCLO_DEBUG_ASSERT( Count <= m_size - Offset, "Count is out of range" );
				}
			}
			using return_type = span<
				element_type,
				Count != dynamic_extent ? Count : ( extent != dynamic_extent ? extent - Offset : dynamic_extent )>;
			return return_type( m_data + Offset, Count == dynamic_extent ? m_size - Offset : Count );
		}

		/// @brief Obtains a dynamic-extent subspan of @p count elements starting at @p offset.
		[[nodiscard]] constexpr auto subspan(
			const size_type offset, const size_type count = dynamic_extent
		) const noexcept
		{
			MCLO_DEBUG_ASSERT( offset <= m_size, "Offset is out of range" );
			MCLO_DEBUG_ASSERT( count == dynamic_extent || count <= m_size - offset, "Count is out of range" );
			using return_type = span<element_type, dynamic_extent>;
			return return_type( m_data + offset, count == dynamic_extent ? m_size - offset : count );
		}

		/// @brief Returns an iterator to the first element.
		[[nodiscard]] constexpr iterator begin() const noexcept
		{
			return m_data;
		}
		/// @brief Returns an iterator past the last element.
		[[nodiscard]] constexpr iterator end() const noexcept
		{
			return m_data + m_size;
		}

		/// @brief Returns a const iterator to the first element.
		[[nodiscard]] constexpr const_iterator cbegin() const noexcept
		{
			return m_data;
		}
		/// @brief Returns a const iterator past the last element.
		[[nodiscard]] constexpr const_iterator cend() const noexcept
		{
			return m_data + m_size;
		}

		/// @brief Returns a reverse iterator to the last element.
		[[nodiscard]] constexpr reverse_iterator rbegin() const noexcept
		{
			return std::make_reverse_iterator( end() );
		}
		/// @brief Returns a reverse iterator before the first element.
		[[nodiscard]] constexpr reverse_iterator rend() const noexcept
		{
			return std::make_reverse_iterator( begin() );
		}

		/// @brief Returns a const reverse iterator to the last element.
		[[nodiscard]] constexpr const_reverse_iterator crbegin() const noexcept
		{
			return std::make_reverse_iterator( cend() );
		}
		/// @brief Returns a const reverse iterator before the first element.
		[[nodiscard]] constexpr const_reverse_iterator crend() const noexcept
		{
			return std::make_reverse_iterator( cbegin() );
		}
	};

	/// @brief Deduces a static extent for integral constant-like counts, otherwise a dynamic extent.
	template <std::contiguous_iterator It, typename EndOrSize>
	span( It, EndOrSize )
		-> span<std::remove_reference_t<std::iter_reference_t<It>>, detail::span_deduced_extent<EndOrSize>>;

	template <typename T, std::size_t N>
	span( T ( & )[ N ] ) -> span<T, N>;

	template <typename T, std::size_t N>
	span( std::array<T, N>& ) -> span<T, N>;

	template <typename T, std::size_t N>
	span( const std::array<T, N>& ) -> span<const T, N>;

	template <std::ranges::contiguous_range Range>
	span( Range&& ) -> span<std::remove_reference_t<std::ranges::range_reference_t<Range>>>;

	/// @brief Obtains a read-only view of the object representation bytes of non-volatile elements in @p s.
	template <typename T, std::size_t N>
		requires( !std::is_volatile_v<T> )
	[[nodiscard]] auto as_bytes( const span<T, N> s ) noexcept
	{
		using return_type = span<const std::byte, N == dynamic_extent ? dynamic_extent : N * sizeof( T )>;
		return return_type{ reinterpret_cast<const std::byte*>( s.data() ), s.size_bytes() };
	}

	/// @brief Obtains a writable view of the object representation bytes of non-const, non-volatile elements in @p s.
	template <typename T, std::size_t N>
		requires( !std::is_const_v<T> && !std::is_volatile_v<T> )
	[[nodiscard]] auto as_writable_bytes( const span<T, N> s ) noexcept
	{
		using return_type = span<std::byte, N == dynamic_extent ? dynamic_extent : N * sizeof( T )>;
		return return_type{ reinterpret_cast<std::byte*>( s.data() ), s.size_bytes() };
	}
}

namespace std::ranges
{
	template <typename T, std::size_t Extent>
	constexpr bool enable_borrowed_range<mclo::span<T, Extent>> = true;

	template <typename T, std::size_t Extent>
	constexpr bool enable_view<mclo::span<T, Extent>> = true;
}
