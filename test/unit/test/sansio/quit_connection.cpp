//
// Copyright (c) 2019-2025 Ruben Perez Hidalgo (rubenperez038 at gmail dot com)
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE_1_0.txt or copy at http://www.boost.org/LICENSE_1_0.txt)
//

#include <boost/mysql/diagnostics.hpp>
#include <boost/mysql/client_errc.hpp>
#include <boost/mysql/error_code.hpp>

#include <boost/mysql/detail/algo_params.hpp>
#include <boost/mysql/detail/next_action.hpp>

#include <boost/mysql/impl/internal/sansio/connection_state_data.hpp>
#include <boost/mysql/impl/internal/sansio/quit_connection.hpp>
#include <boost/mysql/impl/internal/sansio/top_level_algo.hpp>

#include <boost/asio/error.hpp>
#include <boost/test/unit_test.hpp>

#include <cstddef>
#include <vector>

#include "test_common/assert_buffer_equals.hpp"
#include "test_unit/algo_test.hpp"
#include "test_unit/create_frame.hpp"
#include "test_unit/printing.hpp"

namespace asio = boost::asio;
using namespace boost::mysql::test;
using namespace boost::mysql;
using detail::connection_status;

namespace {

BOOST_AUTO_TEST_SUITE(test_quit_connection)

struct fixture : algo_fixture_base
{
    detail::quit_connection_algo algo{{}};

    fixture(std::size_t max_bufsize = default_max_buffsize) : algo_fixture_base(max_bufsize) {}
};

// A serialized quit request
std::vector<std::uint8_t> expected_request() { return create_frame(0, {0x01}); }

BOOST_AUTO_TEST_CASE(plaintext_success)
{
    // Setup
    fixture fix;

    // Run the algo
    algo_test().expect_write(expected_request()).will_set_status(connection_status::not_connected).check(fix);
}

BOOST_AUTO_TEST_CASE(plaintext_error_network)
{
    // Setup
    fixture fix;

    // Run the algo. State change happens even if the quit request fails
    algo_test()
        .expect_write(expected_request(), asio::error::network_reset)
        .will_set_status(connection_status::not_connected)
        .check(fix, asio::error::network_reset);
}

BOOST_AUTO_TEST_CASE(ssl_success)
{
    // Setup
    fixture fix;
    fix.st.tls_active = true;

    // Run the algo
    algo_test()
        .expect_write(expected_request())
        .expect_ssl_shutdown()
        .will_set_status(connection_status::not_connected)
        .will_set_tls_active(false)
        .check(fix);
}

// The quit request must be encrypted when TLS is active. top_level_algo reads tls_active
// when the write is issued, so the algorithm must not clear it before writing
BOOST_AUTO_TEST_CASE(ssl_request_encrypted)
{
    // Setup
    detail::connection_state_data st(0);
    st.tls_active = true;
    diagnostics diag;
    detail::top_level_algo<detail::quit_connection_algo> algo(
        st,
        diag,
        detail::quit_connection_algo_params{}
    );

    // The quit request is written using TLS
    auto act = algo.resume(error_code(), 0);
    BOOST_TEST_REQUIRE(act.type() == detail::next_action_type::write);
    BOOST_MYSQL_ASSERT_BUFFER_EQUALS(act.write_args().buffer, expected_request());
    BOOST_TEST(act.write_args().use_ssl);

    // TLS shutdown follows
    act = algo.resume(error_code(), expected_request().size());
    BOOST_TEST_REQUIRE(act.type() == detail::next_action_type::ssl_shutdown);

    // Done
    act = algo.resume(error_code(), 0);
    BOOST_TEST(act.success());
    BOOST_TEST(!st.tls_active);
}

BOOST_AUTO_TEST_CASE(ssl_error_quit)
{
    // Setup
    fixture fix;
    fix.st.tls_active = true;

    // Run the algo
    algo_test()
        .expect_write(expected_request(), asio::error::network_reset)
        .will_set_status(connection_status::not_connected)
        .will_set_tls_active(false)
        .check(fix, asio::error::network_reset);
}

BOOST_AUTO_TEST_CASE(ssl_error_shutdown)
{
    // Setup
    fixture fix;
    fix.st.tls_active = true;

    // Run the algo
    algo_test()
        .expect_write(expected_request())
        .expect_ssl_shutdown(asio::error::network_reset)
        .will_set_status(connection_status::not_connected)
        .will_set_tls_active(false)
        .check(fix);  // SSL shutdown errors ignored
}

// Serialization errors
BOOST_AUTO_TEST_CASE(error_max_buffer_size)
{
    // Setup. The quit message (4 byte header + 1 byte body) doesn't fit
    fixture fix(4u);

    // Run the algo. State change happens even if the quit request can't be serialized
    algo_test()
        .will_set_status(connection_status::not_connected)
        .check(fix, client_errc::max_buffer_size_exceeded);
}

// quit runs regardless of the session status we have
BOOST_AUTO_TEST_CASE(check_status)
{
    constexpr connection_status all_status[] = {
        connection_status::not_connected,
        connection_status::ready,
        connection_status::engaged_in_multi_function,
    };

    for (const auto status : all_status)
    {
        BOOST_TEST_CONTEXT(status)
        {
            // Setup
            detail::connection_state_data st{4096u};
            st.status = status;

            // Run the check
            auto ec = detail::quit_connection_algo::check_status(st, detail::quit_connection_algo_params{});
            BOOST_TEST(ec == error_code());
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()

}  // namespace
