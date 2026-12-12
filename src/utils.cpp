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

std::string format_array(std::vector<std::string> array) {
  std::string result = std::format("*{}{}", sizeof(array), CRLF);
  for (int i = 0; i < sizeof(array); i++) {
    std::string str = array[i];
    result += std::format("${}{}{}{}", str.length(), CRLF, str, CRLF);
  }
  return result;
}
