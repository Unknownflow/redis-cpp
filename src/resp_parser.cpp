#include "resp_parser.h"

#include <charconv>
#include <system_error>
#include <utility>

namespace {

CommandParseStatus parse_length(std::string_view input, std::size_t& cursor,
                                char marker, std::size_t& length) {
  if (cursor == input.size()) {
    return CommandParseStatus::Incomplete;
  }
  if (input[cursor] != marker) {
    return CommandParseStatus::Invalid;
  }

  const auto end = input.find("\r\n", cursor + 1);
  if (end == std::string_view::npos) {
    return CommandParseStatus::Incomplete;
  }

  const char* first = input.data() + cursor + 1;
  const char* last = input.data() + end;
  const auto [ptr, error] = std::from_chars(first, last, length);
  if (error != std::errc{} || ptr != last) {
    return CommandParseStatus::Invalid;
  }

  cursor = end + 2;
  return CommandParseStatus::Complete;
}

}  // namespace

CommandParseResult parse_command(std::string_view input) {
  std::size_t cursor = 0;
  std::size_t argument_count = 0;
  auto status = parse_length(input, cursor, '*', argument_count);
  if (status != CommandParseStatus::Complete) {
    return {status, {}, 0};
  }
  if (argument_count == 0) {
    return {CommandParseStatus::Invalid, {}, 0};
  }

  std::vector<std::string> args;
  // Do not preallocate from an untrusted array length. A partial request may
  // declare many arguments without having supplied any of their bytes yet.
  for (std::size_t i = 0; i < argument_count; ++i) {
    std::size_t length = 0;
    status = parse_length(input, cursor, '$', length);
    if (status != CommandParseStatus::Complete) {
      return {status, {}, 0};
    }

    const auto remaining = input.size() - cursor;
    if (length > remaining || remaining - length < 2) {
      return {};
    }
    if (input.substr(cursor + length, 2) != "\r\n") {
      return {CommandParseStatus::Invalid, {}, 0};
    }

    args.emplace_back(input.substr(cursor, length));
    cursor += length + 2;
  }

  return {CommandParseStatus::Complete, std::move(args), cursor};
}
