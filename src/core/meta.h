#pragma once

#include "global.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace core::meta {

    // Extract a named entry (e.g. "hint.json") from an embedded bundle inside a binary buffer.
    AXCCORE_API bool extract_buffer(const std::uint8_t* _data, std::size_t _size,
                                    const std::string& _key, std::string& _out);

    // Extract a named entry from an embedded bundle inside a .so/.dll file without loading it.
    AXCCORE_API bool extract(const std::string& _file_path, const std::string& _key, std::string& _out);

    // Check whether _file_path contains a valid embedded metadata bundle.
    AXCCORE_API bool has_meta(const std::string& _file_path);

} // namespace core::meta
