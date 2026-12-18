#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

enum class CommandParseStatus { Complete, Incomplete, Invalid };

struct CommandParseResult {
  CommandParseStatus status = CommandParseStatus::Incomplete;
  std::vector<std::string> args;
  std::size_t bytes_consumed = 0;
};

// Parse one RESP array of bulk strings. Incomplete/invalid input consumes no
// bytes; a complete result owns its arguments independently of the input.
CommandParseResult parse_command(std::string_view input);
