#include "mclo/string/wide_convert.hpp"

#include "mclo/platform/os_detection.hpp"

#ifdef MCLO_OS_WINDOWS
#include "mclo/platform/windows_wrapper.hpp"
#else
#include <cstdint>
#endif

#include <limits>
#include <stdexcept>
#include <system_error>

#ifndef MCLO_OS_WINDOWS
namespace
{
	static_assert( sizeof( wchar_t ) == 2 || sizeof( wchar_t ) == 4, "Unsupported wchar_t size" );

	[[noreturn]] void throw_illegal_sequence( const char* const message )
	{
		throw std::system_error( std::make_error_code( std::errc::illegal_byte_sequence ), message );
	}

	void append_codepoint_wide( std::wstring& out, const std::uint32_t codepoint )
	{
		if constexpr ( sizeof( wchar_t ) == 2 )
		{
			if ( codepoint <= 0xFFFFu )
			{
				out.push_back( static_cast<wchar_t>( codepoint ) );
			}
			else
			{
				const std::uint32_t offset = codepoint - 0x10000u;
				out.push_back( static_cast<wchar_t>( 0xD800u + ( offset >> 10 ) ) );
				out.push_back( static_cast<wchar_t>( 0xDC00u + ( offset & 0x3FFu ) ) );
			}
		}
		else
		{
			out.push_back( static_cast<wchar_t>( codepoint ) );
		}
	}

	void append_codepoint_utf8( std::string& out, const std::uint32_t codepoint )
	{
		if ( codepoint <= 0x7Fu )
		{
			out.push_back( static_cast<char>( codepoint ) );
		}
		else if ( codepoint <= 0x7FFu )
		{
			out.push_back( static_cast<char>( 0xC0u | ( codepoint >> 6 ) ) );
			out.push_back( static_cast<char>( 0x80u | ( codepoint & 0x3Fu ) ) );
		}
		else if ( codepoint <= 0xFFFFu )
		{
			out.push_back( static_cast<char>( 0xE0u | ( codepoint >> 12 ) ) );
			out.push_back( static_cast<char>( 0x80u | ( ( codepoint >> 6 ) & 0x3Fu ) ) );
			out.push_back( static_cast<char>( 0x80u | ( codepoint & 0x3Fu ) ) );
		}
		else
		{
			out.push_back( static_cast<char>( 0xF0u | ( codepoint >> 18 ) ) );
			out.push_back( static_cast<char>( 0x80u | ( ( codepoint >> 12 ) & 0x3Fu ) ) );
			out.push_back( static_cast<char>( 0x80u | ( ( codepoint >> 6 ) & 0x3Fu ) ) );
			out.push_back( static_cast<char>( 0x80u | ( codepoint & 0x3Fu ) ) );
		}
	}
}
#endif

std::wstring mclo::to_wstring( const std::string_view str )
{
	if ( str.empty() )
	{
		return {};
	}

#ifdef MCLO_OS_WINDOWS
	if ( str.size() > static_cast<std::size_t>( std::numeric_limits<int>::max() ) )
	{
		throw std::length_error( "String size exceeds maximum length for conversion to wide string" );
	}

	const int input_size = static_cast<int>( str.size() );
	const int size_needed = MultiByteToWideChar( CP_UTF8, MB_ERR_INVALID_CHARS, str.data(), input_size, nullptr, 0 );
	if ( size_needed <= 0 )
	{
		throw std::system_error( last_error_code(), "Failed to convert string to wide string" );
	}

	std::wstring result( static_cast<std::size_t>( size_needed ), L'\0' );
	const int written =
		MultiByteToWideChar( CP_UTF8, MB_ERR_INVALID_CHARS, str.data(), input_size, result.data(), size_needed );
	if ( written <= 0 )
	{
		throw std::system_error( last_error_code(), "Failed to convert string to wide string" );
	}
	return result;
#else
	std::wstring result;
	result.reserve( str.size() );

	std::size_t index = 0;
	while ( index < str.size() )
	{
		const std::uint8_t lead = static_cast<std::uint8_t>( str[ index ] );
		std::uint32_t codepoint = 0;
		std::size_t sequence_length = 0;
		std::uint32_t min_codepoint = 0;

		if ( lead <= 0x7Fu )
		{
			append_codepoint_wide( result, lead );
			++index;
			continue;
		}
		else if ( ( lead & 0xE0u ) == 0xC0u )
		{
			codepoint = lead & 0x1Fu;
			sequence_length = 2;
			min_codepoint = 0x80u;
		}
		else if ( ( lead & 0xF0u ) == 0xE0u )
		{
			codepoint = lead & 0x0Fu;
			sequence_length = 3;
			min_codepoint = 0x800u;
		}
		else if ( ( lead & 0xF8u ) == 0xF0u )
		{
			codepoint = lead & 0x07u;
			sequence_length = 4;
			min_codepoint = 0x10000u;
		}
		else
		{
			throw_illegal_sequence( "Invalid UTF-8 lead byte in conversion to wide string" );
		}

		if ( index + sequence_length > str.size() )
		{
			throw_illegal_sequence( "Truncated UTF-8 sequence in conversion to wide string" );
		}

		for ( std::size_t offset = 1; offset < sequence_length; ++offset )
		{
			const std::uint8_t continuation = static_cast<std::uint8_t>( str[ index + offset ] );
			if ( ( continuation & 0xC0u ) != 0x80u )
			{
				throw_illegal_sequence( "Invalid UTF-8 continuation byte in conversion to wide string" );
			}
			codepoint = ( codepoint << 6 ) | ( continuation & 0x3Fu );
		}

		if ( codepoint < min_codepoint || codepoint > 0x10FFFFu || ( codepoint >= 0xD800u && codepoint <= 0xDFFFu ) )
		{
			throw_illegal_sequence( "Invalid UTF-8 code point in conversion to wide string" );
		}

		append_codepoint_wide( result, codepoint );
		index += sequence_length;
	}

	return result;
#endif
}

std::string mclo::from_wstring( const std::wstring_view str )
{
	if ( str.empty() )
	{
		return {};
	}

#ifdef MCLO_OS_WINDOWS
	if ( str.size() > static_cast<std::size_t>( std::numeric_limits<int>::max() ) )
	{
		throw std::length_error( "String size exceeds maximum length for conversion to narrow string" );
	}

	const int input_size = static_cast<int>( str.size() );
	const int size_needed =
		WideCharToMultiByte( CP_UTF8, WC_ERR_INVALID_CHARS, str.data(), input_size, nullptr, 0, nullptr, nullptr );
	if ( size_needed <= 0 )
	{
		throw std::system_error( last_error_code(), "Failed to convert wide string to string" );
	}

	std::string result( static_cast<std::size_t>( size_needed ), '\0' );
	const int written = WideCharToMultiByte(
		CP_UTF8, WC_ERR_INVALID_CHARS, str.data(), input_size, result.data(), size_needed, nullptr, nullptr
	);
	if ( written <= 0 )
	{
		throw std::system_error( last_error_code(), "Failed to convert wide string to string" );
	}
	return result;
#else
	std::string result;
	result.reserve( str.size() );

	for ( std::size_t index = 0; index < str.size(); ++index )
	{
		std::uint32_t codepoint = static_cast<std::uint32_t>( str[ index ] );

		if constexpr ( sizeof( wchar_t ) == 2 )
		{
			codepoint &= 0xFFFFu;
			if ( codepoint >= 0xD800u && codepoint <= 0xDBFFu )
			{
				if ( index + 1 >= str.size() )
				{
					throw_illegal_sequence( "Unpaired high surrogate in conversion from wide string" );
				}
				const std::uint32_t low = static_cast<std::uint32_t>( str[ ++index ] ) & 0xFFFFu;
				if ( low < 0xDC00u || low > 0xDFFFu )
				{
					throw_illegal_sequence( "Invalid low surrogate in conversion from wide string" );
				}
				codepoint = 0x10000u + ( ( codepoint - 0xD800u ) << 10 ) + ( low - 0xDC00u );
			}
			else if ( codepoint >= 0xDC00u && codepoint <= 0xDFFFu )
			{
				throw_illegal_sequence( "Unpaired low surrogate in conversion from wide string" );
			}
		}
		else
		{
			if ( codepoint > 0x10FFFFu || ( codepoint >= 0xD800u && codepoint <= 0xDFFFu ) )
			{
				throw_illegal_sequence( "Invalid wide character code point in conversion from wide string" );
			}
		}

		append_codepoint_utf8( result, codepoint );
	}

	return result;
#endif
}
