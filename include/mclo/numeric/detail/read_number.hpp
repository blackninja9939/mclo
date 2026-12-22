#pragma once

#include <exception>
#include <istream>
#include <iterator>

namespace mclo::detail
{
	template <typename Stream>
	Stream& handle_stream_exception( Stream& stream, const std::exception_ptr& error )
	{
		try
		{
			stream.setstate( std::ios_base::badbit );
			return stream;
		}
		catch ( const std::ios_base::failure& )
		{
			// Rethrow the streambuf exception outside both handlers for Clang ASan on Windows.
		}
		std::rethrow_exception( error );
	}

	template <typename CharT, typename Traits, typename Parse>
	std::basic_istream<CharT, Traits>& read_number( std::basic_istream<CharT, Traits>& is, Parse parse )
	{
		const typename std::basic_istream<CharT, Traits>::sentry ok( is );
		if ( !ok )
		{
			return is;
		}

		auto state = std::ios_base::goodbit;
		std::exception_ptr error;
		try
		{
			std::istreambuf_iterator<CharT, Traits> it( is );
			const std::istreambuf_iterator<CharT, Traits> end;
			if ( !parse( it, end ) )
			{
				state |= std::ios_base::failbit;
			}
			if ( it == end )
			{
				state |= std::ios_base::eofbit;
			}
		}
		catch ( ... )
		{
			error = std::current_exception();
		}
		if ( error )
		{
			return handle_stream_exception( is, error );
		}
		is.setstate( state );
		return is;
	}
}
