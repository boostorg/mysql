//
// Copyright (c) 2026 Vladislav Soulgard (vsoulgard at gmail dot com)
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE_1_0.txt or copy at http://www.boost.org/LICENSE_1_0.txt)
//

#ifndef BOOST_MYSQL_IMPL_INTERNAL_SANSIO_WRITE_ADAPTOR_HPP
#define BOOST_MYSQL_IMPL_INTERNAL_SANSIO_WRITE_ADAPTOR_HPP

#include <boost/mysql/error_code.hpp>

#include <boost/mysql/impl/internal/sansio/rw_buffer.hpp>

#include <boost/config.hpp>
#include <boost/core/span.hpp>

#include <cstddef>
#include <cstdint>
#include <cstring>  // std::memcpy

namespace boost {
namespace mysql {
namespace detail {

// Adaptor that exposes the free area of an rw_buffer as a contiguous,
// append-only sequence, satisfying the WriteAdaptor concept required by
// serialization_context.
//
// Used by connection_state_data to accumulate serialized messages into the rw_buffer.
class write_adaptor
{
    rw_buffer& buffer_;
    // Bytes appended in the current serialization session
    std::size_t offset_{0};

public:
    explicit write_adaptor(rw_buffer& buffer) noexcept : buffer_(buffer) {}

    // Pointer to the start of the free area in the underlying buffer.
    std::uint8_t* data() noexcept { return buffer_.free_first(); }
    // Number of bytes appended during the current session.
    std::size_t size() const noexcept { return offset_; }

    // Appends data to the free area of the buffer.
    // Returns an error if the buffer cannot grow to accommodate the data
    // (enforcing the max_buffer_size limit).
    error_code append(span<const std::uint8_t> s)
    {
        if (s.empty())
            return error_code();

        std::size_t count = s.size();
        std::size_t new_offset = offset_ + count;
        auto ec = buffer_.grow_to_fit(new_offset);
        if (ec)
            return ec;
// Suppress false positives ("-Wstringop-overflow" and "-Warray-bounds")
// on GCC 10+ with __builtin_unreachable:
#if defined(BOOST_GCC) && BOOST_GCC >= 100000
        if (buffer_.free_size() < new_offset)
            __builtin_unreachable();
#endif
        std::memcpy(data() + offset_, s.data(), count);
        offset_ = new_offset;

        return error_code();
    }
};

}  // namespace detail
}  // namespace mysql
}  // namespace boost

#endif
