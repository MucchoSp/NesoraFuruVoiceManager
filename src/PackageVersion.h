#pragma once

#include <charconv>
#include <string>
#include <vector>

namespace packages {
inline std::vector<unsigned> Version(const std::string& value, const std::string& prefix = "", size_t count = 3)
{
    if (value.compare(0, prefix.size(), prefix) != 0) return {};
    const char* part = value.data() + prefix.size();
    const char* end = value.data() + value.size();
    std::vector<unsigned> numbers;
    while (numbers.size() < count) {
        unsigned number = 0;
        const auto parsed = std::from_chars(part, end, number);
        if (parsed.ec != std::errc{} || (parsed.ptr - part > 1 && *part == '0')) return {};
        numbers.push_back(number);
        if (numbers.size() == count) return parsed.ptr == end ? numbers : std::vector<unsigned>{};
        if (parsed.ptr == end || *parsed.ptr != '.') return {};
        part = parsed.ptr + 1;
    }
    return {};
}
}
