#include <string>
#include <algorithm>
#include <cctype>

// takes a copy by value
std::string to_lower(std::string s) {   
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    return s;
}

std::string format_simple_string(std::string s) {
  return "+" + s + "\r\n";
}

std::string format_bulk_string(std::string s) {
  return "$" + std::to_string(s.size()) + "\r\n" + s + "\r\n";
}

std::string format_null_bulk_string() {
  return "$-1\r\n";
}

std::string format_integer(int num) {
  return ":" + std::to_string(num) + "\r\n";
}