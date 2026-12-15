#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <memory_resource>
#include <new>
#include <vector>

namespace test
{
	template <typename T>
	struct nonzero_allocator : std::allocator<T>
	{
		using propagate_on_container_swap = std::true_type;
		using propagate_on_container_move_assignment = std::true_type;
		using is_always_equal = std::false_type;

		int id;

		explicit nonzero_allocator( const int id = 0 ) noexcept
			: id( id )
		{
		}

		template <typename U>
		nonzero_allocator( const nonzero_allocator<U>& other ) noexcept
			: id( other.id )
		{
		}

		bool operator==( const nonzero_allocator& other ) const noexcept
		{
			return id == other.id;
		}

		void construct( unsigned* ptr )
		{
			std::construct_at( ptr, 42u );
		}
	};

	struct narrow_storage : std::vector<std::uint8_t>
	{
		using size_type = std::uint8_t;

		size_type max_size() const noexcept
		{
			return 255;
		}

		size_type size() const noexcept
		{
			return static_cast<size_type>( std::vector<std::uint8_t>::size() );
		}
	};

	template <typename T, bool FailAllocation = false>
	struct narrow_allocator
	{
		using value_type = T;
		using size_type = std::uint16_t;

		template <typename U>
		struct rebind
		{
			using other = narrow_allocator<U, FailAllocation>;
		};

		narrow_allocator() = default;
		template <typename U>
		narrow_allocator( const narrow_allocator<U, FailAllocation>& ) noexcept
		{
		}

		bool operator==( const narrow_allocator& ) const noexcept = default;

		[[nodiscard]] T* allocate( const size_type count )
		{
			if constexpr ( FailAllocation )
			{
				throw std::bad_alloc();
			}
			else
			{
				return std::allocator<T>{}.allocate( count );
			}
		}

		void deallocate( T* ptr, const size_type count ) noexcept
		{
			std::allocator<T>{}.deallocate( ptr, count );
		}
	};

	class failing_memory_resource final : public std::pmr::memory_resource
	{
	public:
		explicit failing_memory_resource(
			const std::size_t remaining = std::numeric_limits<std::size_t>::max()
		) noexcept
			: m_remaining( remaining )
		{
		}

		std::size_t m_remaining;

	private:
		[[nodiscard]] void* do_allocate( const std::size_t bytes, const std::size_t alignment ) override
		{
			if ( m_remaining == 0 )
			{
				throw std::bad_alloc();
			}
			void* const ptr = std::pmr::new_delete_resource()->allocate( bytes, alignment );
			--m_remaining;
			return ptr;
		}

		void do_deallocate( void* ptr, const std::size_t bytes, const std::size_t alignment ) override
		{
			std::pmr::new_delete_resource()->deallocate( ptr, bytes, alignment );
		}

		[[nodiscard]] bool do_is_equal( const std::pmr::memory_resource& other ) const noexcept override
		{
			return this == &other;
		}
	};
}
