#pragma once

#include "mclo/debug/assert.hpp"
#include "mclo/numeric/align.hpp"
#include "mclo/numeric/standard_integer_type.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <type_traits>
#include <utility>

namespace mclo
{
	namespace detail
	{
		template <typename T>
		consteval bool is_zero_initializable() noexcept
		{
			if constexpr ( std::is_trivially_default_constructible_v<T> )
			{
				return true;
			}
			else if constexpr ( std::is_default_constructible_v<T> && std::is_trivially_copyable_v<T> )
			{
				using byte_array = std::array<std::byte, sizeof( T )>;
				constexpr byte_array bytes = std::bit_cast<byte_array>( T() );
				return std::all_of( bytes.begin(), bytes.end(), []( const std::byte b ) {
					return b == std::byte( 0 );
				} );
			}
			else
			{
				return false;
			}
		}

		template <typename T>
		constexpr bool is_zero_initializable_v = is_zero_initializable<T>();

		template <typename Tag>
		struct tagged_ptr_storage_type
		{
			using type = mclo::uint_least_t<sizeof( Tag ) * CHAR_BIT>;
		};

		template <>
		struct tagged_ptr_storage_type<bool>
		{
			using type = std::uint8_t;
		};

		template <typename Tag>
			requires( std::is_integral_v<Tag> && !std::is_same_v<Tag, bool> )
		struct tagged_ptr_storage_type<Tag>
		{
			using type = std::make_unsigned_t<Tag>;
		};

		template <typename Tag>
			requires std::is_enum_v<Tag>
		struct tagged_ptr_storage_type<Tag> : tagged_ptr_storage_type<std::underlying_type_t<Tag>>
		{
		};

#ifdef MCLO_TAGGED_PTR_FREE_UPPER_BITS
		inline constexpr std::size_t platform_free_upper_bits = MCLO_TAGGED_PTR_FREE_UPPER_BITS;
		static_assert( platform_free_upper_bits < sizeof( std::uintptr_t ) * CHAR_BIT, "Invalid upper bit count" );
#else
		inline constexpr std::size_t platform_free_upper_bits = ( sizeof( void* ) * CHAR_BIT ) > 48
			? ( ( sizeof( void* ) * CHAR_BIT ) - 48 )
			: 0;
#endif
	}

	/// @brief A pointer that packs a small tag value into its otherwise-unused bits.
	/// @details Stores a @p Tag alongside a @c T* in a single word using zero bits guaranteed by @p Alignment and
	/// the address range. By default, bits above the low 48 are assumed to be zero. Define
	/// @c MCLO_TAGGED_PTR_FREE_UPPER_BITS consistently across all translation units to override the number of
	/// available upper bits. Set it to zero to use only alignment bits. @ref can_store_tag reports whether a tag fits.
	/// @tparam T The pointee type.
	/// @tparam Tag Must be trivially copyable, trivially destructible and zero-initializable. Non-integral,
	/// non-enum tags must have unique object representations.
	/// @tparam Alignment The alignment the stored pointer is guaranteed to satisfy, defaulting to @c alignof(T). Must
	/// be a power of two. A larger alignment frees more low bits for the tag.
	/// @warning The stored pointer must satisfy @p Alignment and have the configured upper bits clear. Base subobjects
	/// can have weaker alignment than @c alignof(T); specify a smaller @p Alignment in that case.
	template <typename T, typename Tag, std::size_t Alignment = alignof( T )>
	class tagged_ptr
	{
		static_assert( mclo::is_pow2( Alignment ), "Alignment must be a power of two" );

	public:
		/// @brief The pointee type.
		using element_type = T;
		/// @brief Pointer to the pointee type.
		using pointer = T*;
		/// @brief Const pointer to the pointee type.
		using const_pointer = const T*;
		/// @brief The tag type stored in the spare bits.
		using tag_type = Tag;
		/// @brief The unsigned integer type holding the packed pointer and tag.
		using packed_type = std::uintptr_t;

	private:
		static constexpr std::size_t free_upper_bits = detail::platform_free_upper_bits;
		static constexpr std::size_t free_lower_bits = std::countr_zero( Alignment );
		static constexpr std::size_t total_free_bits = free_upper_bits + free_lower_bits;

		static_assert(
			total_free_bits < ( sizeof( packed_type ) * CHAR_BIT ), "Total free bits must be less than pointer width"
		);

		static constexpr packed_type tag_mask = mclo::pow2( static_cast<packed_type>( total_free_bits ) ) - 1;
		static constexpr packed_type ptr_mask = ~tag_mask;

		static constexpr bool is_integer = std::is_integral_v<Tag> || std::is_enum_v<Tag>;

		using tag_storage_type = typename detail::tagged_ptr_storage_type<std::remove_cv_t<Tag>>::type;
		using tag_param = std::conditional_t<is_integer, std::remove_cv_t<Tag>, const Tag&>;
		static_assert( sizeof( Tag ) <= sizeof( packed_type ), "Tag type is too large to fit in a uintptr_t" );

		[[nodiscard]] static constexpr packed_type pack_tag_unchecked( tag_param tag ) noexcept
		{
			if constexpr ( is_integer )
			{
				return static_cast<packed_type>( static_cast<tag_storage_type>( tag ) );
			}
			else if constexpr ( sizeof( Tag ) == sizeof( tag_storage_type ) )
			{
				return static_cast<packed_type>( std::bit_cast<tag_storage_type>( tag ) );
			}
			else
			{
				const auto bytes = std::bit_cast<std::array<std::uint8_t, sizeof( Tag )>>( tag );
				packed_type result = 0;
				for ( std::size_t index = 0; index < sizeof( Tag ); ++index )
				{
					result |= static_cast<packed_type>( bytes[ index ] ) << ( index * CHAR_BIT );
				}
				return result;
			}
		}

	public:
		static_assert( std::is_trivially_destructible_v<tag_type>, "Tag type must be trivially destructible" );
		static_assert( std::is_trivially_copyable_v<tag_type>, "Tag type must be trivially copyable" );
		static_assert(
			is_integer || std::has_unique_object_representations_v<tag_type>,
			"Tag type must have unique object representations"
		);
		static_assert(
			detail::is_zero_initializable_v<tag_type>, "Tag type must be able to be initialized with all bits zero"
		);

		/// @brief Reports whether the given tag value fits in the available spare bits.
		/// @param tag The tag value to test.
		/// @return True if @p tag can be stored without losing information, false otherwise.
		[[nodiscard]] static constexpr bool can_store_tag( tag_param tag ) noexcept
		{
			if constexpr ( ( sizeof( tag_type ) * CHAR_BIT ) <= total_free_bits )
			{
				return true;
			}
			else
			{
				return static_cast<std::size_t>( std::bit_width( pack_tag_unchecked( tag ) ) ) <= total_free_bits;
			}
		}

		/// @brief Constructs a null tagged pointer with a zero tag.
		constexpr tagged_ptr() noexcept = default;

		/// @brief Constructs a null tagged pointer with a zero tag.
		constexpr tagged_ptr( std::nullptr_t ) noexcept
		{
		}

		/// @brief Constructs from a pre-packed pointer-and-tag word, as returned by @ref packed.
		/// @param packed The packed representation.
		constexpr explicit tagged_ptr( packed_type packed ) noexcept
			: m_bits( packed )
		{
		}

		/// @brief Constructs from a pointer with a zero tag.
		/// @param ptr The pointer to store. Must be aligned to at least @p Alignment.
		explicit tagged_ptr( pointer ptr ) noexcept
			: m_bits( pack_ptr( ptr ) )
		{
		}

		/// @brief Constructs from a pointer and a tag.
		/// @param ptr The pointer to store. Must be aligned to at least @p Alignment.
		/// @param tag The tag to store. Must satisfy @ref can_store_tag.
		tagged_ptr( pointer ptr, tag_param tag ) noexcept
			: m_bits( pack_ptr( ptr ) | pack_tag( tag ) )
		{
		}

		/// @brief Replaces the stored pointer, preserving the current tag.
		/// @param ptr The new pointer. Must be aligned to at least @p Alignment.
		tagged_ptr& operator=( pointer ptr ) noexcept
		{
			set_ptr( ptr );
			return *this;
		}

		/// @brief Returns the raw packed pointer-and-tag word.
		[[nodiscard]] constexpr packed_type packed() const noexcept
		{
			return m_bits;
		}

		/// @brief Replaces the stored pointer, preserving the current tag.
		/// @param ptr The new pointer. Must be aligned to at least @p Alignment.
		void set_ptr( pointer ptr ) noexcept
		{
			m_bits = pack_ptr( ptr ) | ( m_bits & tag_mask );
		}
		/// @brief Sets the stored pointer to null, preserving the current tag.
		constexpr void clear_ptr() noexcept
		{
			m_bits &= tag_mask;
		}

		/// @brief Replaces the stored tag, preserving the current pointer.
		/// @param tag The new tag. Must satisfy @ref can_store_tag.
		constexpr void set_tag( tag_param tag ) noexcept
		{
			m_bits = pack_tag( tag ) | ( m_bits & ptr_mask );
		}
		/// @brief Resets the tag to zero, preserving the current pointer.
		constexpr void clear_tag() noexcept
		{
			m_bits &= ptr_mask;
		}

		/// @brief Resets to a null pointer and zero tag.
		constexpr void reset() noexcept
		{
			m_bits = 0;
		}
		/// @brief Resets to the given pointer with a zero tag.
		/// @param ptr The new pointer. Must be aligned to at least @p Alignment.
		void reset( pointer ptr ) noexcept
		{
			m_bits = pack_ptr( ptr );
		}
		/// @brief Resets to the given pointer and tag.
		/// @param ptr The new pointer. Must be aligned to at least @p Alignment.
		/// @param tag The new tag. Must satisfy @ref can_store_tag.
		void reset( pointer ptr, tag_param tag ) noexcept
		{
			m_bits = pack_ptr( ptr ) | pack_tag( tag );
		}

		/// @brief Returns the stored pointer.
		[[nodiscard]] pointer get() const noexcept
		{
			return unpack_ptr( m_bits );
		}
		/// @brief Returns the stored tag.
		[[nodiscard]] constexpr tag_type tag() const noexcept
		{
			return unpack_tag( m_bits );
		}

		/// @brief Dereferences the stored pointer.
		/// @pre The stored pointer must be non-null.
		[[nodiscard]] auto& operator*() const noexcept
			requires( !std::is_void_v<element_type> )
		{
			MCLO_DEBUG_ASSERT( static_cast<bool>( *this ), "Dereferencing null tagged_ptr" );
			return *get();
		}
		/// @brief Accesses members of the pointee through the stored pointer.
		[[nodiscard]] pointer operator->() const noexcept
			requires( !std::is_void_v<element_type> )
		{
			return get();
		}

		/// @brief Returns true if the stored pointer is non-null.
		[[nodiscard]] constexpr explicit operator bool() const noexcept
		{
			return ( m_bits & ptr_mask ) != 0;
		}

		/// @brief Compares two tagged pointers for equality of both pointer and tag.
		[[nodiscard]] friend constexpr bool operator==( const tagged_ptr& lhs, const tagged_ptr& rhs ) noexcept
		{
			return lhs.m_bits == rhs.m_bits;
		}
		/// @brief Compares the stored pointer against null, ignoring the tag.
		[[nodiscard]] friend constexpr bool operator==( const tagged_ptr& lhs, std::nullptr_t ) noexcept
		{
			return ( lhs.m_bits & ptr_mask ) == 0;
		}
		/// @brief Compares the stored pointer against a raw pointer, ignoring the tag.
		[[nodiscard]] friend bool operator==( const tagged_ptr& lhs, const const_pointer rhs ) noexcept
		{
			return lhs.get() == rhs;
		}

		/// @brief Swaps the contents with another tagged pointer.
		constexpr void swap( tagged_ptr& other ) noexcept
		{
			std::swap( m_bits, other.m_bits );
		}

		/// @brief Swaps two tagged pointers.
		friend constexpr void swap( tagged_ptr& lhs, tagged_ptr& rhs ) noexcept
		{
			lhs.swap( rhs );
		}

	private:
		[[nodiscard]] static packed_type pack_ptr( pointer ptr ) noexcept
		{
			const auto ptr_bits = reinterpret_cast<packed_type>( ptr );
			MCLO_DEBUG_ASSERT(
				mclo::is_aligned( ptr_bits, static_cast<packed_type>( Alignment ) ),
				"Pointer is not aligned to at least Alignment"
			);
			if constexpr ( free_upper_bits > 0 )
			{
				MCLO_DEBUG_ASSERT(
					( ptr_bits >> ( ( sizeof( packed_type ) * CHAR_BIT ) - free_upper_bits ) ) == 0,
					"Pointer has non-zero upper bits that cannot be packed"
				);
			}
			return ptr_bits << free_upper_bits;
		}
		[[nodiscard]] static pointer unpack_ptr( packed_type ptr ) noexcept
		{
			return reinterpret_cast<pointer>( ( ptr & ptr_mask ) >> free_upper_bits );
		}

		[[nodiscard]] static constexpr packed_type pack_tag( tag_param tag ) noexcept
		{
			MCLO_DEBUG_ASSERT( can_store_tag( tag ), "Tag using too many bits" );
			return pack_tag_unchecked( tag );
		}
		[[nodiscard]] static constexpr tag_type unpack_tag( packed_type tag ) noexcept
		{
			const packed_type raw = tag & tag_mask;
			if constexpr ( std::is_enum_v<tag_type> )
			{
				return static_cast<tag_type>( static_cast<std::underlying_type_t<tag_type>>( raw ) );
			}
			else if constexpr ( is_integer )
			{
				return static_cast<tag_type>( static_cast<tag_storage_type>( raw ) );
			}
			else if constexpr ( sizeof( tag_type ) == sizeof( tag_storage_type ) )
			{
				return std::bit_cast<tag_type>( static_cast<tag_storage_type>( raw ) );
			}
			else
			{
				std::array<std::uint8_t, sizeof( tag_type )> bytes{};
				for ( std::size_t index = 0; index < sizeof( tag_type ); ++index )
				{
					bytes[ index ] = static_cast<std::uint8_t>( raw >> ( index * CHAR_BIT ) );
				}
				return std::bit_cast<tag_type>( bytes );
			}
		}

		// Layout is a T* shifted left by free_upper_bits, the lower free_lower_bits will
		// always be zero and implicitly written over as part of the data as well
		packed_type m_bits = 0;
	};

	template <typename T, typename U>
	tagged_ptr( T*, U ) -> tagged_ptr<T, U>;
}

template <typename T, typename Tag, std::size_t Alignment>
struct std::hash<mclo::tagged_ptr<T, Tag, Alignment>>
{
	[[nodiscard]] std::size_t operator()( const mclo::tagged_ptr<T, Tag, Alignment>& ptr ) const noexcept
	{
		return std::hash<std::uintptr_t>{}( ptr.packed() );
	}
};
