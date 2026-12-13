#pragma once

#include <string>
#include <string_view>
#include <vector>

std::string to_lower(std::string s);

std::vector<std::string> split_string(std::string s, char delimiter);

std::string format_simple_string(std::string_view s);

std::string format_bulk_string(std::string_view s);

std::string format_null_bulk_string();

std::string format_integer(int num);

std::string format_array(std::vector<std::string> array);

std::string format_null_array();

std::string format_simple_error(std::string error);
