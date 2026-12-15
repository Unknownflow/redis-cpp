#include "utils.h"
#include <algorithm>
#include <cctype>
#include <vector>
#include <format>

constexpr char CRLF[] = "\r\n";

// takes a copy by value
std::string to_lower(std::string s) {   
  std::transform(s.begin(), s.end(), s.begin(),
    [](unsigned char c) { return std::tolower(c); });
  return s;
}

std::vector<std::string> split_string(std::string s, char delimiter) {\
  std::vector<std::string> res;
  int prev = 0;

  for (int i = 0; i < s.length(); i++) {
    if (s[i] == delimiter) {
      res.push_back(s.substr(prev, i - prev));
      prev = i + 1;
    }
  }

  res.push_back(s.substr(prev));
  return res;
}

std::string format_simple_string(std::string_view s) {
  return std::format("+{}{}", s, CRLF);
}

std::string format_bulk_string(std::string_view s) {
  return std::format("${}{}{}{}", s.size(), CRLF, s, CRLF);
}

std::string format_null_bulk_string() {
  return "$-1\r\n";
}

std::string format_integer(int num) {
  return std::format(":{}{}", num, CRLF);
}

std::string format_resp_array(const std::vector<RespValue>& array) {
  std::string result = std::format("*{}{}", array.size(), CRLF);

  for (const auto& element : array) {
    if (const auto* str = std::get_if<std::string>(&element.value)) {
      result += format_bulk_string(*str);
    } else {
      const auto& nested =
          std::get<std::vector<RespValue>>(element.value);

      result += format_resp_array(nested);
    }
  }

  return result;
}

std::string format_array(const std::vector<std::string>& array) {
  std::vector<RespValue> values;
  values.reserve(array.size());

  for (const auto& str : array) {
    values.push_back(RespValue{str});
  }

  return format_resp_array(values);
}

std::string format_null_array() {
  return "*-1\r\n";
}

std::string format_simple_error(std::string error) {
  return std::format("-{}{}", error, CRLF);
}
