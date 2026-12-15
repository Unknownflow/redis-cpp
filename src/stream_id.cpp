#include <cstdint>
#include <string>
#include <chrono>
#include <format>
#include <iostream>
#include <utility>

#include "stream_id.h"
#include "utils.h"
#include <deque>

StreamEntryId parse_entry_id(std::string entry_id, std::uint64_t default_seq_num) {
  if (entry_id == "-" && default_seq_num == 0) {
    return StreamEntryId{0, 0};
  }

  if (entry_id == "+" && default_seq_num == utils::MAX_VALUE) {
    return StreamEntryId{utils::MAX_VALUE, utils::MAX_VALUE};
  }

  std::vector<std::string> entry_elems = split_string(entry_id, '-');

  if (entry_elems.size() == 1) {
    return StreamEntryId{std::stoull(entry_elems[0]), default_seq_num};
  }

  if (entry_elems.size() != 2) {
    throw std::invalid_argument("Invalid stream entry ID");
  }

  return StreamEntryId{std::stoull(entry_elems[0]), std::stoull(entry_elems[1])};
}

std::string resolve_entry_id(std::string entry_id, StreamEntryId prev_entry_id) {
  // auto-generate time part if entry_id is a *
  if (entry_id == "*") {
    auto now_ms = floor<std::chrono::milliseconds>(std::chrono::system_clock::now())
      .time_since_epoch().count();
    entry_id = std::to_string(now_ms) + "-*";
  }

  std::vector<std::string> entry_elems = split_string(entry_id, '-');
  
  if (entry_elems.size() != 2) {
    return "";
  }

  std::uint64_t entry_ms_time = std::stoull(entry_elems[0]);
  std::uint64_t prev_ms_time = prev_entry_id.ms_time;
  std::uint64_t prev_seq_num = prev_entry_id.seq_num;

  // entry time must be later than prev entry time
  if (entry_ms_time < prev_ms_time) {
    return "";
  }
  
  // auto-generate sequence number
  if (entry_elems[1] == "*") {
    if (entry_ms_time == prev_ms_time) {
      // given same timestamp, following sequence number must increment by 1
      return std::format("{}-{}", prev_entry_id.ms_time, prev_seq_num + 1);
    } else {
      // given different timestamp, sequence number starts from 0
      return std::format("{}-0", entry_elems[0]);
    }
  }
  
  std::uint64_t entry_seq_num = std::stoull(entry_elems[1]);

  // given no auto-generation, use given entry id if it is valid
  if ((entry_ms_time > prev_ms_time) || 
    (entry_ms_time == prev_ms_time && entry_seq_num > prev_seq_num)) {
      return entry_id;
    }
  
  return "";
}

std::vector<RespValue> build_stream_entries(const std::vector<StreamEntry>& entries) {
  std::vector<RespValue> response;
  response.reserve(entries.size());

  for (const auto& entry : entries) {
    // [field1, value1, field2, value2, ...]
    std::vector<RespValue> fields;
    fields.reserve(entry.data.size() * 2);

    for (const auto& [field, value] : entry.data) {
      fields.push_back(RespValue{field});
      fields.push_back(RespValue{value});
    }

    // [id, [field1, value1, ...]]
    std::vector<RespValue> item;
    item.push_back(RespValue{
        std::format("{}-{}", entry.entry_id.ms_time,
                            entry.entry_id.seq_num)
    });
    item.push_back(RespValue{std::move(fields)});

    response.push_back(RespValue{std::move(item)});
  }

  return response;
}

bool id_within_range(StreamEntryId id, StreamEntryId start, StreamEntryId end) {
  if (id.ms_time < start.ms_time || id.ms_time > end.ms_time) {
    return false;
  }
  if (id.ms_time == start.ms_time && id.seq_num < start.seq_num) {
    return false;
  }
  if (id.ms_time == end.ms_time && id.seq_num > end.seq_num) {
    return false;
  }
  return true;
}

bool id_after(StreamEntryId id, StreamEntryId last_seen) {
  if (id.ms_time > last_seen.ms_time) {
    return true;
  }
  if (id.ms_time == last_seen.ms_time && id.seq_num > last_seen.seq_num) {
    return true;
  }
  return false;
}

std::vector<StreamEntry> filter_stream(const std::deque<StreamEntry>& stream, StreamEntryId start, StreamEntryId end) {
  std::vector<StreamEntry> res;
  for (int i = 0; i < stream.size(); i++){
    StreamEntryId id = stream[i].entry_id;
    if (id_within_range(id, start, end)) {
      res.push_back(stream[i]);
    }
  }
  return res;
}

std::vector<StreamEntry> filter_stream_after(const std::deque<StreamEntry>& stream, StreamEntryId last_seen) {
  std::vector<StreamEntry> res;
  for (int i = 0; i < stream.size(); i++){
    StreamEntryId id = stream[i].entry_id;
    if (id_after(id, last_seen)) {
      res.push_back(stream[i]);
    }
  }
  return res;
}
