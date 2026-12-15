#pragma once

#include <string>
#include <string_view>
#include <vector>
#include <variant>
#include <limits>
#include <cstdint>

namespace utils {
  constexpr char CRLF[] = "\r\n";
  constexpr auto MAX_VALUE = std::numeric_limits<std::uint64_t>::max();
}

struct RespValue {
  std::variant<std::string, std::vector<RespValue>> value;
};

std::string to_lower(std::string s);

std::vector<std::string> split_string(std::string s, char delimiter);

std::string format_simple_string(std::string_view s);

std::string format_bulk_string(std::string_view s);

std::string format_null_bulk_string();

std::string format_integer(int num);

std::string format_resp_array(const std::vector<RespValue>& array);

std::string format_array(const std::vector<std::string>& array);

std::string format_null_array();

std::string format_simple_error(std::string error);
