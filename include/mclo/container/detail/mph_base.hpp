#pragma once

#include "mclo/debug/assert.hpp"
#include "mclo/platform/attributes.hpp"
#include "mclo/platform/cpp_feature_compat.hpp"
#include "mclo/utility/constexpr_hash.hpp"
#include "mclo/utility/detail/nontrivial_dummy_type.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <compare>
#include <concepts>
#include <cstdint>
#include <functional>
#include <iterator>
#include <limits>
#include <memory>
#include <numeric>
#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>

namespace mclo
{
	/// @brief Customisation point providing a constexpr, salted hash for keys of a minimal perfect hash container.
	/// @details The hash takes a key and a salt and must be a simple, fully @c constexpr operation that still yields a
	/// good spread of entropy, since it is evaluated repeatedly at compile time while building the perfect hash.
	/// Specialise @c mph_hash for custom key types. Specialisations are provided for integral and enum types, types
	/// convertible to @c std::string_view, and @c std::optional.
	/// @tparam T The key type to hash.
	template <typename T>
	struct mph_hash;

	template <typename T>
		requires( std::is_integral_v<T> || std::is_enum_v<T> )
	struct mph_hash<T>
	{
		MCLO_STATIC_CALL_OPERATOR constexpr std::size_t operator()(
			const T& value, const std::size_t salt
		) MCLO_CONST_CALL_OPERATOR noexcept
		{
			std::size_t key = salt ^ static_cast<std::size_t>( value );
			key = ( ~key ) + ( key << 21 );
			key = key ^ ( key >> 24 );
			key = ( key + ( key << 3 ) ) + ( key << 8 );
			key = key ^ ( key >> 14 );
			key = ( key + ( key << 2 ) ) + ( key << 4 );
			key = key ^ ( key >> 28 );
			key = key + ( key << 31 );
			return key;
		}
	};

	template <typename T>
		requires( std::convertible_to<T, std::string_view> )
	struct mph_hash<T>
	{
		MCLO_STATIC_CALL_OPERATOR constexpr std::size_t operator()(
			const T& value, const std::size_t salt
		) MCLO_CONST_CALL_OPERATOR noexcept
		{
			const std::string_view view( value );
			return mclo::constexpr_hash( view.data(), view.size(), salt );
		}
	};

	template <typename T>
	struct mph_hash<std::optional<T>>
	{
		MCLO_STATIC_CALL_OPERATOR constexpr std::size_t operator()(
			const std::optional<T>& value, const std::size_t salt
		) MCLO_CONST_CALL_OPERATOR noexcept
		{
			if ( value )
			{
				return mph_hash<T>()( *value, salt );
			}
			// Affine salt mix prevents std::nullopt from colliding with any engaged value (e.g. 0) across all salts.
			return mph_hash<std::size_t>()( 0, salt * static_cast<std::size_t>( 0x9e3779b9u ) + 1 );
		}
	};
}

namespace mclo::detail
{
	/// @brief Shared implementation for the minimal perfect hash containers @ref mclo::mph_map and @ref mclo::mph_set.
	/// @details Builds, at construction (which is usable in a constant expression), a minimal perfect hash over a fixed
	/// set of @p Size keys so that every key maps to a unique slot with no collisions and no wasted space. Each key is
	/// first hashed with a primary salt into a bucket; buckets are then resolved largest-first, each finding a
	/// secondary salt that scatters its entries into free slots, while single-entry buckets are placed directly.
	/// Lookups therefore touch at most two hashes and one comparison. The container is fixed-size and immutable after
	/// construction.
	/// @tparam Key The key type used for lookups.
	/// @tparam StoredValue The element type stored in each slot (the key itself for a set, a key/value pair for a map).
	/// @tparam Hash The salted hash functor, see @ref mclo::mph_hash.
	/// @tparam KeyEquals The key equality comparator.
	/// @tparam GetKey A functor extracting the @p Key from a @p StoredValue.
	/// @tparam Size The exact number of elements (must be > 0 and <= INT32_MAX).
	template <
		typename Key,
		typename StoredValue,
		typename Hash,
		typename KeyEquals,
		typename GetKey,
		std::size_t Size,
		bool MutableValues>
	class MCLO_EMPTY_BASES mph_base : private Hash, private KeyEquals, private GetKey
	{
	private:
		static_assert( Size > 0, "Minimal perfect hash container must have Size > 0" );
		static_assert(
			Size <= static_cast<std::size_t>( std::numeric_limits<std::int32_t>::max() ), "Too many entries"
		);

		template <typename T>
		using sized_array = std::array<T, Size>;

		static constexpr std::size_t primary_salt = 42;

		struct primary_bucket_entry
		{
			std::size_t m_data_index = 0;
			primary_bucket_entry* m_next = nullptr;
		};

		struct primary_bucket
		{
			std::size_t m_size = 0;
			primary_bucket_entry* m_head = nullptr;
		};

		// Union avoids default-constructing StoredValue before the perfect hash layout is computed.
		union slot_storage
		{
			nontrivial_dummy_type m_dummy;
			StoredValue m_value;

			constexpr slot_storage() noexcept
				: m_dummy{}
			{
			}

			constexpr slot_storage( const slot_storage& ) noexcept
				requires std::is_trivially_copy_constructible_v<StoredValue>
			= default;

			constexpr slot_storage(
				const slot_storage& other
			) noexcept( std::is_nothrow_copy_constructible_v<StoredValue> )
				requires( std::copy_constructible<StoredValue> && !std::is_trivially_copy_constructible_v<StoredValue> )
				: m_value( other.m_value )
			{
			}

			constexpr slot_storage( slot_storage&& ) noexcept
				requires std::is_trivially_move_constructible_v<StoredValue>
			= default;

			constexpr slot_storage( slot_storage&& other ) noexcept( std::is_nothrow_move_constructible_v<StoredValue> )
				requires( std::move_constructible<StoredValue> && !std::is_trivially_move_constructible_v<StoredValue> )
				: m_value( std::move( other.m_value ) )
			{
			}

			constexpr ~slot_storage() noexcept
				requires std::is_trivially_destructible_v<StoredValue>
			= default;

			constexpr ~slot_storage() noexcept
				requires( !std::is_trivially_destructible_v<StoredValue> )
			{
			}
		};

		using storage_array = sized_array<slot_storage>;

		template <bool IsConst>
		class mph_iterator
		{
			template <bool>
			friend class mph_iterator;

			using slot_ptr = std::conditional_t<IsConst, const slot_storage*, slot_storage*>;

		public:
			using iterator_category = std::random_access_iterator_tag;
			using iterator_concept = std::random_access_iterator_tag;
			using value_type = StoredValue;
			using difference_type = std::ptrdiff_t;
			using reference = std::conditional_t<IsConst, const StoredValue&, StoredValue&>;
			using pointer = std::conditional_t<IsConst, const StoredValue*, StoredValue*>;

			constexpr mph_iterator() noexcept = default;

			explicit constexpr mph_iterator( const slot_ptr ptr ) noexcept
				: m_ptr( ptr )
			{
			}

			template <bool OtherConst>
				requires( IsConst || !OtherConst )
			constexpr mph_iterator( const mph_iterator<OtherConst>& other ) noexcept
				: m_ptr( other.m_ptr )
			{
			}

			[[nodiscard]] constexpr reference operator*() const noexcept
			{
				return m_ptr->m_value;
			}

			[[nodiscard]] constexpr pointer operator->() const noexcept
			{
				return std::addressof( m_ptr->m_value );
			}

			[[nodiscard]] constexpr reference operator[]( const difference_type diff ) const noexcept
			{
				return m_ptr[ diff ].m_value;
			}

			constexpr mph_iterator& operator++() noexcept
			{
				++m_ptr;
				return *this;
			}

			constexpr mph_iterator operator++( int ) noexcept
			{
				mph_iterator temp( *this );
				++m_ptr;
				return temp;
			}

			constexpr mph_iterator& operator--() noexcept
			{
				--m_ptr;
				return *this;
			}

			constexpr mph_iterator operator--( int ) noexcept
			{
				mph_iterator temp( *this );
				--m_ptr;
				return temp;
			}

			constexpr mph_iterator& operator+=( const difference_type diff ) noexcept
			{
				m_ptr += diff;
				return *this;
			}

			constexpr mph_iterator& operator-=( const difference_type diff ) noexcept
			{
				m_ptr -= diff;
				return *this;
			}

			[[nodiscard]] friend constexpr mph_iterator operator+(
				const mph_iterator it, const difference_type diff
			) noexcept
			{
				return mph_iterator( it.m_ptr + diff );
			}

			[[nodiscard]] friend constexpr mph_iterator operator+(
				const difference_type diff, const mph_iterator it
			) noexcept
			{
				return mph_iterator( it.m_ptr + diff );
			}

			[[nodiscard]] friend constexpr mph_iterator operator-(
				const mph_iterator it, const difference_type diff
			) noexcept
			{
				return mph_iterator( it.m_ptr - diff );
			}

			template <bool OtherConst>
			[[nodiscard]] constexpr difference_type operator-( const mph_iterator<OtherConst>& other ) const noexcept
			{
				return m_ptr - other.m_ptr;
			}

			template <bool OtherConst>
			[[nodiscard]] constexpr bool operator==( const mph_iterator<OtherConst>& other ) const noexcept
			{
				return m_ptr == other.m_ptr;
			}

			template <bool OtherConst>
			[[nodiscard]] constexpr auto operator<=>( const mph_iterator<OtherConst>& other ) const noexcept
			{
				return m_ptr <=> other.m_ptr;
			}

		private:
			slot_ptr m_ptr = nullptr;
		};

		struct construction_guard
		{
			storage_array& storage;
			std::size_t constructed = 0;

			constexpr ~construction_guard() noexcept
			{
				if constexpr ( !std::is_trivially_destructible_v<StoredValue> )
				{
					for ( std::size_t i = 0; i < constructed; ++i )
					{
						std::destroy_at( std::addressof( storage[ i ].m_value ) );
					}
				}
			}
		};

	protected:
		static constexpr bool is_nothrow_lookup = std::is_nothrow_invocable_v<const Hash&, const Key&, std::size_t>
			&& std::is_nothrow_invocable_v<const KeyEquals&, const Key&, const Key&>
			&& std::is_nothrow_invocable_v<const GetKey&, const StoredValue&>;

	public:
		using key_type = Key;
		using value_type = StoredValue;
		using size_type = std::size_t;
		using difference_type = std::ptrdiff_t;
		using hasher = Hash;
		using key_equal = KeyEquals;
		using reference = std::conditional_t<MutableValues, StoredValue&, const StoredValue&>;
		using const_reference = const StoredValue&;
		using pointer = std::conditional_t<MutableValues, StoredValue*, const StoredValue*>;
		using const_pointer = const StoredValue*;
		using iterator = mph_iterator<!MutableValues>;
		using const_iterator = mph_iterator<true>;
		using reverse_iterator = std::reverse_iterator<iterator>;
		using const_reverse_iterator = std::reverse_iterator<const_iterator>;

		/// @brief Constructs the container by building a minimal perfect hash over @p data.
		/// @details Distributes the @p Size keys into buckets, resolves secondary salts so each key lands in a unique
		/// slot, and then constructs the stored values directly into those slots without default-constructing them.
		/// @param data The exact set of @p Size elements to store; keys must be unique.
		constexpr mph_base( const sized_array<value_type>& data )
			requires std::copy_constructible<StoredValue>
		{
			const sized_array<std::size_t> slot_data_index = compute_slot_indices( data );

			construction_guard guard{ m_storage, 0 };
			for ( std::size_t slot = 0; slot < Size; ++slot )
			{
				const std::size_t stored_index = slot_data_index[ slot ];
				MCLO_ASSUME( stored_index != 0, "Data at slot should be non zero" );
				const std::size_t data_index = stored_index - 1;
				std::construct_at( std::addressof( m_storage[ slot ].m_value ), data[ data_index ] );
				guard.constructed = slot + 1;
			}
			guard.constructed = 0;
		}

		/// @brief Constructs the container by building a minimal perfect hash and moving elements from @p data.
		/// @param data The exact set of @p Size elements to move into the container; keys must be unique.
		constexpr mph_base( sized_array<value_type>&& data )
			requires std::move_constructible<StoredValue>
		{
			const sized_array<std::size_t> slot_data_index = compute_slot_indices( data );

			construction_guard guard{ m_storage, 0 };
			for ( std::size_t slot = 0; slot < Size; ++slot )
			{
				const std::size_t stored_index = slot_data_index[ slot ];
				MCLO_ASSUME( stored_index != 0, "Data at slot should be non zero" );
				const std::size_t data_index = stored_index - 1;
				std::construct_at( std::addressof( m_storage[ slot ].m_value ), std::move( data[ data_index ] ) );
				guard.constructed = slot + 1;
			}
			guard.constructed = 0;
		}

		constexpr mph_base( const mph_base& ) noexcept
			requires std::is_trivially_copy_constructible_v<StoredValue>
		= default;

		constexpr mph_base( const mph_base& other ) noexcept( std::is_nothrow_copy_constructible_v<StoredValue> )
			requires( std::copy_constructible<StoredValue> && !std::is_trivially_copy_constructible_v<StoredValue> )
			: Hash( other )
			, KeyEquals( other )
			, GetKey( other )
			, m_salts( other.m_salts )
		{
			construction_guard guard{ m_storage, 0 };
			for ( std::size_t slot = 0; slot < Size; ++slot )
			{
				std::construct_at( std::addressof( m_storage[ slot ].m_value ), other.m_storage[ slot ].m_value );
				guard.constructed = slot + 1;
			}
			guard.constructed = 0;
		}

		constexpr mph_base( mph_base&& ) noexcept
			requires std::is_trivially_move_constructible_v<StoredValue>
		= default;

		constexpr mph_base( mph_base&& other ) noexcept( std::is_nothrow_move_constructible_v<StoredValue> )
			requires( std::move_constructible<StoredValue> && !std::is_trivially_move_constructible_v<StoredValue> )
			: Hash( std::move( other ) )
			, KeyEquals( std::move( other ) )
			, GetKey( std::move( other ) )
			, m_salts( other.m_salts )
		{
			construction_guard guard{ m_storage, 0 };
			for ( std::size_t slot = 0; slot < Size; ++slot )
			{
				std::construct_at(
					std::addressof( m_storage[ slot ].m_value ), std::move( other.m_storage[ slot ].m_value )
				);
				guard.constructed = slot + 1;
			}
			guard.constructed = 0;
		}

		mph_base& operator=( const mph_base& ) = delete;
		mph_base& operator=( mph_base&& ) = delete;

		constexpr ~mph_base() noexcept
			requires std::is_trivially_destructible_v<StoredValue>
		= default;

		constexpr ~mph_base() noexcept
			requires( !std::is_trivially_destructible_v<StoredValue> )
		{
			for ( slot_storage& slot : m_storage )
			{
				std::destroy_at( std::addressof( slot.m_value ) );
			}
		}

		/// @brief Finds the element with the given @p key.
		/// @param key The key to look up.
		/// @return A const iterator to the matching element, or @ref end() if @p key is not present.
		[[nodiscard]] constexpr const_iterator find( const key_type& key ) const noexcept( is_nothrow_lookup )
		{
			const std::size_t data_index = find_data_index( key );
			const auto it = begin() + static_cast<difference_type>( data_index );
			return equals( get_key( *it ), key ) ? it : end();
		}

		/// @brief Checks whether an element with the given @p key is present.
		/// @param key The key to look up.
		/// @return @c true if @p key is stored in the container.
		[[nodiscard]] constexpr bool contains( const key_type& key ) const noexcept( is_nothrow_lookup )
		{
			const std::size_t data_index = find_data_index( key );
			return equals( get_key( m_storage[ data_index ].m_value ), key );
		}

		/// @brief Returns @c false (a minimal perfect hash container always has @p Size > 0 elements).
		[[nodiscard]] static constexpr bool empty() noexcept
		{
			return false;
		}

		/// @brief Returns the number of elements, which is always @p Size.
		[[nodiscard]] static constexpr size_type size() noexcept
		{
			return Size;
		}

		/// @brief Returns the maximum number of elements, which is always @p Size.
		[[nodiscard]] static constexpr size_type max_size() noexcept
		{
			return Size;
		}

		/// @brief Returns an iterator to the first element.
		[[nodiscard]] constexpr iterator begin() noexcept
		{
			return iterator( m_storage.data() );
		}
		/// @copydoc begin()
		[[nodiscard]] constexpr const_iterator begin() const noexcept
		{
			return const_iterator( m_storage.data() );
		}
		/// @brief Returns a const iterator to the first element.
		[[nodiscard]] constexpr const_iterator cbegin() const noexcept
		{
			return const_iterator( m_storage.data() );
		}

		/// @brief Returns an iterator past the last element.
		[[nodiscard]] constexpr iterator end() noexcept
		{
			return iterator( m_storage.data() + Size );
		}
		/// @copydoc end()
		[[nodiscard]] constexpr const_iterator end() const noexcept
		{
			return const_iterator( m_storage.data() + Size );
		}
		/// @brief Returns a const iterator past the last element.
		[[nodiscard]] constexpr const_iterator cend() const noexcept
		{
			return const_iterator( m_storage.data() + Size );
		}

		/// @brief Returns a reverse iterator to the last element.
		[[nodiscard]] constexpr reverse_iterator rbegin() noexcept
		{
			return std::make_reverse_iterator( end() );
		}
		/// @copydoc rbegin()
		[[nodiscard]] constexpr const_reverse_iterator rbegin() const noexcept
		{
			return std::make_reverse_iterator( end() );
		}
		/// @brief Returns a const reverse iterator to the last element.
		[[nodiscard]] constexpr const_reverse_iterator crbegin() const noexcept
		{
			return std::make_reverse_iterator( cend() );
		}

		/// @brief Returns a reverse iterator before the first element.
		[[nodiscard]] constexpr reverse_iterator rend() noexcept
		{
			return std::make_reverse_iterator( begin() );
		}
		/// @copydoc rend()
		[[nodiscard]] constexpr const_reverse_iterator rend() const noexcept
		{
			return std::make_reverse_iterator( begin() );
		}
		/// @brief Returns a const reverse iterator before the first element.
		[[nodiscard]] constexpr const_reverse_iterator crend() const noexcept
		{
			return std::make_reverse_iterator( cbegin() );
		}

	protected:
		/// @brief Computes the storage slot index a @p key maps to via the perfect hash.
		/// @details Resolves the bucket's stored salt: a negative value encodes a direct slot index, a non-negative
		/// value is the secondary salt used to hash @p key to its slot. The result is unverified, callers must still
		/// compare the key at that slot, since a key not in the set will still map to some slot.
		/// @param key The key to locate.
		/// @return The slot index @p key hashes to.
		[[nodiscard]] constexpr size_type find_data_index(
			const key_type& key
		) const noexcept( std::is_nothrow_invocable_v<const Hash&, const Key&, std::size_t> )
		{
			const std::size_t salt_index = hash( key, primary_salt ) % Size;
			const std::int32_t salt_value = m_salts[ salt_index ];
			return salt_value < 0 ? static_cast<size_type>( ~salt_value )
								  : ( hash( key, static_cast<std::size_t>( salt_value ) ) % Size );
		}

		/// @brief Hashes @p key with @p salt using the @p Hash functor.
		[[nodiscard]] constexpr std::size_t hash(
			const Key& key, const std::size_t salt
		) const noexcept( std::is_nothrow_invocable_v<const Hash&, const Key&, std::size_t> )
		{
			return static_cast<const Hash&>( *this )( key, salt );
		}

		/// @brief Compares @p lhs and @p rhs for equality using the @p KeyEquals functor.
		[[nodiscard]] constexpr bool equals(
			const Key& lhs, const Key& rhs
		) const noexcept( std::is_nothrow_invocable_v<const KeyEquals&, const Key&, const Key&> )
		{
			return static_cast<bool>( static_cast<const KeyEquals&>( *this )( lhs, rhs ) );
		}

		/// @brief Extracts the key from a stored @p value using the @p GetKey functor.
		[[nodiscard]] constexpr const Key& get_key(
			const StoredValue& value
		) const noexcept( std::is_nothrow_invocable_v<const GetKey&, const StoredValue&> )
		{
			return static_cast<const GetKey&>( *this )( value );
		}

	private:
		constexpr sized_array<std::size_t> compute_slot_indices( const sized_array<value_type>& data )
		{
			sized_array<primary_bucket_entry> bucket_entries{};
			sized_array<primary_bucket> buckets{};

			for ( std::size_t data_index = 0; data_index < Size; ++data_index )
			{
				primary_bucket_entry& entry = bucket_entries[ data_index ];
				entry.m_data_index = data_index;

				const std::size_t bucket_index = hash( get_key( data[ data_index ] ), primary_salt ) % Size;
				primary_bucket& bucket = buckets[ bucket_index ];
				++bucket.m_size;

				entry.m_next = bucket.m_head;
				bucket.m_head = &entry;
			}

			// Process the largest buckets first as they are hardest to find a valid salt for.
			sized_array<std::size_t> sorted_bucket_indices{};
			std::iota( sorted_bucket_indices.begin(), sorted_bucket_indices.end(), 0 );

			std::sort(
				sorted_bucket_indices.begin(),
				sorted_bucket_indices.end(),
				[ &buckets ]( const std::size_t lhs_index, const std::size_t rhs_index ) {
					return buckets[ lhs_index ].m_size > buckets[ rhs_index ].m_size;
				}
			);

			// Stores data index + 1; 0 means unused.
			sized_array<std::size_t> slot_data_index{};
			sized_array<std::size_t> placed_slots{};

			std::size_t sorted_index = 0;
			for ( ; sorted_index < Size; ++sorted_index )
			{
				const std::size_t bucket_index = sorted_bucket_indices[ sorted_index ];
				const primary_bucket& bucket = buckets[ bucket_index ];

				if ( bucket.m_size <= 1 )
				{
					break;
				}

				// Duplicate keys always land in the same primary bucket; fail fast instead of spinning to overflow.
				for ( const primary_bucket_entry* a = bucket.m_head; a != nullptr; a = a->m_next )
				{
					for ( const primary_bucket_entry* b = a->m_next; b != nullptr; b = b->m_next )
					{
						MCLO_ASSERT(
							!equals( get_key( data[ a->m_data_index ] ), get_key( data[ b->m_data_index ] ) ),
							"Duplicate key provided to minimal perfect hash container"
						);
					}
				}

				std::int32_t salt = 0;
				std::size_t placed_count = 0;
				primary_bucket_entry* next = bucket.m_head;

				while ( next )
				{
					const std::size_t data_index = next->m_data_index;
					const std::size_t slot =
						hash( get_key( data[ data_index ] ), static_cast<std::size_t>( salt ) ) % Size;
					if ( slot_data_index[ slot ] != 0 )
					{
						// Undo only the slots written during this failed attempt (O(bucket.m_size) instead of O(Size)).
						for ( std::size_t i = 0; i < placed_count; ++i )
						{
							slot_data_index[ placed_slots[ i ] ] = 0;
						}
						placed_count = 0;
						next = bucket.m_head;
						MCLO_ASSERT(
							salt < std::numeric_limits<std::int32_t>::max(),
							"Exhausted salt space while building minimal perfect hash"
						);
						++salt;
					}
					else
					{
						slot_data_index[ slot ] = data_index + 1;
						placed_slots[ placed_count++ ] = slot;
						next = next->m_next;
					}
				}

				m_salts[ bucket_index ] = salt;
			}

			// Single-element buckets take the remaining free slots directly, stored as ~slot (i.e. -slot - 1).
			std::size_t empty_search_start = 0;
			for ( ; sorted_index < Size; ++sorted_index )
			{
				const std::size_t bucket_index = sorted_bucket_indices[ sorted_index ];
				const primary_bucket& bucket = buckets[ bucket_index ];

				if ( bucket.m_size == 0 )
				{
					break;
				}

				for ( std::size_t index = empty_search_start; index < Size; ++index )
				{
					if ( slot_data_index[ index ] == 0 )
					{
						m_salts[ bucket_index ] = ~static_cast<std::int32_t>( index );
						empty_search_start = index + 1;
						slot_data_index[ index ] = bucket.m_head->m_data_index + 1;
						break;
					}
				}
			}

			return slot_data_index;
		}

		storage_array m_storage{};
		sized_array<std::int32_t> m_salts{};
	};
}
