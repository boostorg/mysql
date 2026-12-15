//
// Copyright (c) 2019-2025 Ruben Perez Hidalgo (rubenperez038 at gmail dot com)
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE_1_0.txt or copy at http://www.boost.org/LICENSE_1_0.txt)
//

#ifndef BOOST_MYSQL_IMPL_INTERNAL_SANSIO_PING_HPP
#define BOOST_MYSQL_IMPL_INTERNAL_SANSIO_PING_HPP

#include <boost/mysql/diagnostics.hpp>

#include <boost/mysql/detail/algo_params.hpp>

#include <boost/mysql/impl/internal/coroutine.hpp>
#include <boost/mysql/impl/internal/protocol/serialization.hpp>
#include <boost/mysql/impl/internal/sansio/connection_state_data.hpp>

#include <boost/config.hpp>

namespace boost {
namespace mysql {
namespace detail {

class read_ping_response_algo
{
    int resume_point_{0};
    std::uint8_t seqnum_{0};

public:
    read_ping_response_algo(std::uint8_t seqnum) noexcept : seqnum_(seqnum) {}

    std::uint8_t& sequence_number() { return seqnum_; }

    next_action resume(connection_state_data& st, diagnostics& diag, error_code ec)
    {
        switch (resume_point_)
        {
        case 0:

            // Issue a read
            BOOST_MYSQL_YIELD(resume_point_, 1, st.read(seqnum_))
            if (ec)
                return ec;

            // Process the OK packet and done
            ec = st.deserialize_ok(diag);
        }

        return ec;
    }
};

class ping_algo
{
    int resume_point_{};
    read_ping_response_algo read_response_{0u};

public:
    ping_algo(ping_algo_params) noexcept {}

    static error_code check_status(const connection_state_data& st, const ping_algo_params&)
    {
        return st.check_status_ready();
    }

    next_action resume(connection_state_data& st, diagnostics& diag, error_code ec)
    {
        next_action act;

        switch (resume_point_)
        {
        case 0:
            // Write the ping
            BOOST_MYSQL_YIELD(resume_point_, 1, st.write(ping_command{}, read_response_.sequence_number()))
            if (ec)
                return ec;

            // Read the response
            while (!(act = read_response_.resume(st, diag, ec)).is_done())
                BOOST_MYSQL_YIELD(resume_point_, 2, act)
        }

        return act;
    }
};

}  // namespace detail
}  // namespace mysql
}  // namespace boost

#endif
