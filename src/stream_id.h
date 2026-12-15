#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>
#include <deque>

#include "utils.h"

struct StreamEntryId {
  std::uint64_t ms_time;
  std::uint64_t seq_num;
};

struct StreamEntry {
  StreamEntryId entry_id;
  std::unordered_map<std::string, std::string> data;
};

StreamEntryId parse_entry_id(std::string entry_id, std::uint64_t default_seq_num);

std::string resolve_entry_id(std::string entry_id, StreamEntryId prev_entry_id);

std::vector<StreamEntry> filter_stream(const std::deque<StreamEntry>& stream, StreamEntryId start, StreamEntryId end);

std::vector<StreamEntry> filter_stream_after(const std::deque<StreamEntry>& stream, StreamEntryId last_seen);

std::vector<RespValue> build_stream_entries(const std::vector<StreamEntry>& entries);