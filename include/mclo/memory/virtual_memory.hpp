#pragma once

#include "mclo/container/span.hpp"
#include "mclo/utility/expected.hpp"

#include <cstddef>
#include <cstdint>
#include <system_error>
#include <utility>

namespace mclo
{
	/// @brief Memory access protection flags for virtual memory pages.
	/// @details Represents the valid portable combinations of read, write, and execute permissions supported by
	/// operating system virtual memory APIs.
	/// @note Write-only permissions do not exist on Windows or standard hardware page tables, so only valid
	/// combinations are represented. Execute permissions—especially @ref read_write_execute—may be restricted or
	/// rejected by the operating system under W^X or hardened runtime policies.
	enum class virtual_memory_protection : std::uint8_t
	{
		/// @brief No read, write, or execute access (@c PAGE_NOACCESS / @c PROT_NONE). Useful for guard pages.
		none,

		/// @brief Read-only access (@c PAGE_READONLY / @c PROT_READ).
		read,

		/// @brief Read and write access (@c PAGE_READWRITE / @c PROT_READ | @c PROT_WRITE).
		read_write,

		/// @brief Execute-only access (@c PAGE_EXECUTE / @c PROT_EXEC).
		execute,

		/// @brief Read and execute access (@c PAGE_EXECUTE_READ / @c PROT_READ | @c PROT_EXEC).
		read_execute,

		/// @brief Read, write, and execute access (@c PAGE_EXECUTE_READWRITE / @c PROT_READ | @c PROT_WRITE | @c
		/// PROT_EXEC).
		read_write_execute,
	};

	class virtual_memory_region;

	/// @brief Reserves a contiguous range of virtual address space without committing physical memory.
	/// @details The reserved size is rounded up to a multiple of the operating system's page size (or allocation
	/// granularity). Accessing reserved but uncommitted pages triggers a hardware fault until committed via
	/// @ref virtual_memory_region::commit.
	/// @param size The minimum number of bytes of virtual address space to reserve. Must be greater than zero.
	/// @return An owning @ref virtual_memory_region covering the reserved range (with its actual rounded size), or the
	/// platform error code on failure.
	/// @see virtual_memory_allocate, virtual_memory_region
	[[nodiscard]] expected<virtual_memory_region, std::error_code> virtual_memory_reserve( std::size_t size ) noexcept;

	/// @brief Reserves and immediately commits a contiguous range of virtual memory in a single operation.
	/// @details Equivalent to reserving address space and committing the entire range with @p protection, using a
	/// single OS call where supported. The allocated size is rounded up to a multiple of the system page size.
	/// On systems that overcommit memory, success does not guarantee physical backing on first access.
	/// @param size The minimum number of bytes to allocate. Must be greater than zero.
	/// @param protection The access protection applied to the committed pages.
	/// @return An owning @ref virtual_memory_region covering the allocated range (with its actual rounded size), or the
	/// platform error code on failure.
	/// @see virtual_memory_reserve, virtual_memory_region
	[[nodiscard]] expected<virtual_memory_region, std::error_code> virtual_memory_allocate(
		std::size_t size, virtual_memory_protection protection = virtual_memory_protection::read_write
	) noexcept;

	/// @brief Move-only RAII owner of a contiguous virtual memory reservation.
	/// @details Manages the lifetime of a virtual address range obtained from @ref virtual_memory_reserve or
	/// @ref virtual_memory_allocate, releasing the entire reservation automatically on destruction. Provides
	/// bounds-checked sub-range @ref commit, @ref decommit, and @ref protect operations using byte offsets relative to
	/// the region's base address.
	class virtual_memory_region
	{
	public:
		/// @brief Constructs an empty region that owns no virtual address space.
		constexpr virtual_memory_region() noexcept = default;

		virtual_memory_region( const virtual_memory_region& ) = delete;
		virtual_memory_region& operator=( const virtual_memory_region& ) = delete;

		/// @brief Move-constructs a region, transferring ownership of the reservation from @p other.
		/// @param other The region to move from; left empty afterwards.
		virtual_memory_region( virtual_memory_region&& other ) noexcept
			: m_data( std::exchange( other.m_data, nullptr ) )
			, m_size( std::exchange( other.m_size, 0 ) )
		{
		}

		/// @brief Move-assigns a region, releasing any existing reservation and taking ownership of @p other's.
		/// @param other The region to move from; left empty afterwards.
		/// @return Reference to @c *this.
		virtual_memory_region& operator=( virtual_memory_region&& other ) noexcept
		{
			// The source object may itself reside in the reservation being replaced.
			virtual_memory_region incoming( std::move( other ) );
			swap( incoming );
			return *this;
		}

		/// @brief Destroys the region and releases its virtual memory reservation back to the operating system.
		~virtual_memory_region()
		{
			release();
		}

		/// @brief Commits a page-aligned sub-range within this region.
		/// @details Newly committed pages are zero-initialized by the operating system. Returns
		/// @c std::errc::invalid_argument if the region is empty, @p size is zero, @p offset or @p size is not aligned
		/// to @ref page_size, or the range exceeds @ref size.
		/// @param offset Byte offset from @ref data() at which to begin committing.
		/// @param size Number of bytes to commit. Must be greater than zero.
		/// @param protection The access protection applied to the committed pages.
		/// @return A span covering the committed sub-range on success, or the platform error code on failure.
		/// @note On POSIX, committing changes page permissions without guaranteeing physical backing or swap space.
		[[nodiscard]] expected<span<std::byte>, std::error_code> commit(
			std::size_t offset,
			std::size_t size,
			virtual_memory_protection protection = virtual_memory_protection::read_write
		) noexcept;

		/// @brief Commits the entire reserved region with the specified protection.
		/// @param protection The access protection applied to all pages in the region.
		/// @return A span covering the full committed region on success, or the platform error code on failure.
		[[nodiscard]] expected<span<std::byte>, std::error_code> commit_all(
			virtual_memory_protection protection = virtual_memory_protection::read_write
		) noexcept
		{
			return commit( 0, m_size, protection );
		}

		/// @brief Decommits a page-aligned sub-range within this region, keeping the reservation intact.
		/// @details Returns the physical pages to the operating system and removes access to the range. Subsequent
		/// commits of the same range yield zero-initialized pages. Returns @c std::errc::invalid_argument if the region
		/// is empty, @p size is zero, @p offset or @p size is not aligned to @ref page_size, or the range exceeds
		/// @ref size.
		/// @param offset Byte offset from @ref data() at which to begin decommitting.
		/// @param size Number of bytes to decommit. Must be greater than zero.
		/// @return Nothing on success, or the platform error code on failure.
		/// @warning The operating system may discard data even if subsequently removing access fails.
		[[nodiscard]] expected<void, std::error_code> decommit( std::size_t offset, std::size_t size ) noexcept;

		/// @brief Decommits the entire reserved region, returning all physical pages while keeping the reservation.
		/// @return Nothing on success, or the platform error code on failure.
		/// @warning The operating system may discard data even if subsequently removing access fails.
		[[nodiscard]] expected<void, std::error_code> decommit_all() noexcept
		{
			return decommit( 0, m_size );
		}

		/// @brief Changes the access protection on a page-aligned sub-range within this region.
		/// @details Returns @c std::errc::invalid_argument if the region is empty, @p size is zero, @p offset or
		/// @p size is not aligned to @ref page_size, or the range exceeds @ref size.
		/// @param offset Byte offset from @ref data() at which to begin updating protection.
		/// @param size Number of bytes whose protection to update. Must be greater than zero.
		/// @param protection The new access protection to apply.
		/// @return A span covering the updated sub-range on success, or the platform error code on failure.
		/// @pre All pages in the specified range must already be committed. Use @ref commit for reserved pages.
		/// @note Accessing bytes through the returned span when @p protection restricts access (such as
		/// @ref virtual_memory_protection::none) will trigger a hardware fault.
		[[nodiscard]] expected<span<std::byte>, std::error_code> protect(
			std::size_t offset, std::size_t size, virtual_memory_protection protection
		) noexcept;

		/// @brief Changes the access protection on the entire region.
		/// @param protection The new access protection to apply.
		/// @return A span covering the full region on success, or the platform error code on failure.
		/// @pre All pages in the region must already be committed. Use @ref commit_all for reserved pages.
		/// @note Accessing bytes through the returned span when @p protection restricts access (such as
		/// @ref virtual_memory_protection::none) will trigger a hardware fault.
		[[nodiscard]] expected<span<std::byte>, std::error_code> protect_all(
			virtual_memory_protection protection
		) noexcept
		{
			return protect( 0, m_size, protection );
		}

		/// @brief Releases the virtual memory reservation back to the operating system and leaves the region empty.
		/// @details Safe to call on an already-empty region.
		void release() noexcept;

		/// @brief Swaps the ownership of two regions.
		/// @param other The region to swap with.
		void swap( virtual_memory_region& other ) noexcept
		{
			std::swap( m_data, other.m_data );
			std::swap( m_size, other.m_size );
		}

		/// @brief Swaps the ownership of two regions.
		/// @param lhs The first region.
		/// @param rhs The second region.
		friend void swap( virtual_memory_region& lhs, virtual_memory_region& rhs ) noexcept
		{
			lhs.swap( rhs );
		}

		/// @brief Returns a pointer to the base of the reserved virtual address range, or @c nullptr if empty.
		[[nodiscard]] constexpr std::byte* data() noexcept
		{
			return m_data;
		}

		/// @brief Returns a const pointer to the base of the reserved virtual address range, or @c nullptr if empty.
		[[nodiscard]] constexpr const std::byte* data() const noexcept
		{
			return m_data;
		}

		/// @brief Returns the total reserved size in bytes (always a multiple of the system page size when non-empty).
		[[nodiscard]] constexpr std::size_t size() const noexcept
		{
			return m_size;
		}

		/// @brief Returns @c true if this region owns no virtual memory reservation.
		[[nodiscard]] constexpr bool empty() const noexcept
		{
			return m_size == 0;
		}

		/// @brief Returns @c true if this region owns a virtual memory reservation.
		[[nodiscard]] constexpr explicit operator bool() const noexcept
		{
			return m_data != nullptr;
		}

		/// @brief Returns a pointer to the beginning of the reserved address range.
		/// @warning Dereferencing uncommitted bytes triggers a hardware fault.
		[[nodiscard]] constexpr std::byte* begin() noexcept
		{
			return m_data;
		}

		/// @brief Returns a const pointer to the beginning of the reserved address range.
		/// @warning Dereferencing uncommitted bytes triggers a hardware fault.
		[[nodiscard]] constexpr const std::byte* begin() const noexcept
		{
			return m_data;
		}

		/// @brief Returns a const pointer to the beginning of the reserved address range.
		/// @warning Dereferencing uncommitted bytes triggers a hardware fault.
		[[nodiscard]] constexpr const std::byte* cbegin() const noexcept
		{
			return m_data;
		}

		/// @brief Returns a pointer past the end of the reserved address range.
		[[nodiscard]] constexpr std::byte* end() noexcept
		{
			return m_data + m_size;
		}

		/// @brief Returns a const pointer past the end of the reserved address range.
		[[nodiscard]] constexpr const std::byte* end() const noexcept
		{
			return m_data + m_size;
		}

		/// @brief Returns a const pointer past the end of the reserved address range.
		[[nodiscard]] constexpr const std::byte* cend() const noexcept
		{
			return m_data + m_size;
		}

	private:
		friend expected<virtual_memory_region, std::error_code> virtual_memory_reserve( std::size_t size ) noexcept;
		friend expected<virtual_memory_region, std::error_code> virtual_memory_allocate(
			std::size_t size, virtual_memory_protection protection
		) noexcept;

		constexpr virtual_memory_region( std::byte* const data, const std::size_t size ) noexcept
			: m_data( data )
			, m_size( size )
		{
		}

		std::byte* m_data = nullptr;
		std::size_t m_size = 0;
	};
}
