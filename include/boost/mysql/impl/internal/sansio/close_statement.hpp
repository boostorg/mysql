//
// Copyright (c) 2019-2025 Ruben Perez Hidalgo (rubenperez038 at gmail dot com)
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE_1_0.txt or copy at http://www.boost.org/LICENSE_1_0.txt)
//

#ifndef BOOST_MYSQL_IMPL_INTERNAL_SANSIO_CLOSE_STATEMENT_HPP
#define BOOST_MYSQL_IMPL_INTERNAL_SANSIO_CLOSE_STATEMENT_HPP

#include <boost/mysql/detail/algo_params.hpp>
#include <boost/mysql/detail/next_action.hpp>
#include <boost/mysql/detail/pipeline.hpp>

#include <boost/mysql/impl/internal/protocol/serialization.hpp>
#include <boost/mysql/impl/internal/sansio/connection_state_data.hpp>
#include <boost/mysql/impl/internal/sansio/ping.hpp>

#include <boost/config.hpp>

#include <cstdint>

namespace boost {
namespace mysql {
namespace detail {

class close_statement_algo
{
    int resume_point_{0};
    std::uint32_t stmt_id_;
    read_ping_response_algo read_response_{0u};

    next_action serialize_request(connection_state_data& st)
    {
        // Pipeline a ping with the close statement, to avoid delays on old connections
        // that don't set tcp_nodelay.
        auto writer = st.create_write_adaptor();
        auto res1 = serialize_top_level(close_stmt_command{stmt_id_}, writer);
        if (BOOST_UNLIKELY(res1.err.failed()))
            return res1.err;
        auto res2 = serialize_top_level(ping_command{}, writer);
        if (BOOST_UNLIKELY(res2.err.failed()))
            return res2.err;
        read_response_.sequence_number() = res2.seqnum;
        return next_action::write({writer, false});
    }

public:
    close_statement_algo(close_statement_algo_params params) noexcept : stmt_id_(params.stmt_id) {}

    static error_code check_status(const connection_state_data& st, const close_statement_algo_params&)
    {
        return st.check_status_ready();
    }

    next_action resume(connection_state_data& st, diagnostics& diag, error_code ec)
    {
        next_action act;

        switch (resume_point_)
        {
        case 0:
            // Write the request
            BOOST_MYSQL_YIELD(resume_point_, 1, serialize_request(st))
            if (ec)
                return ec;

            // Read the ping's response
            while (!(act = read_response_.resume(st, diag, ec)).is_done())
                BOOST_MYSQL_YIELD(resume_point_, 2, act)

            // Done
        }

        return act;
    }
};

}  // namespace detail
}  // namespace mysql
}  // namespace boost

#endif
