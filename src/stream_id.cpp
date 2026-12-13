#include <cstdint>
#include <string>
#include <chrono>
#include <iostream>
#include "utils.h"

std::string resolve_entry_id(std::string entry_id, std::string prev_entry_id) {
  // auto-generate time part if entry_id is a *
  if (entry_id == "*") {
    auto now_ms = floor<std::chrono::milliseconds>(std::chrono::system_clock::now())
      .time_since_epoch().count();
    entry_id = std::to_string(now_ms) + "-*";
  }

  std::vector<std::string> entry_elems = split_string(entry_id, '-');
  std::vector<std::string> prev_entry_elems = split_string(prev_entry_id, '-');
  
  if (entry_elems.size() != 2) {
    return "";
  }

  std::uint64_t entry_ms_time = std::stoull(entry_elems[0]);
  std::uint64_t prev_ms_time = std::stoull(prev_entry_elems[0]);
  std::uint64_t prev_seq_num = std::stoull(prev_entry_elems[1]);

  // entry time must be later than prev entry time
  if (entry_ms_time < prev_ms_time) {
    return "";
  }
  
  // auto-generate sequence number
  if (entry_elems[1] == "*") {
    if (entry_ms_time == prev_ms_time) {
      // given same timestamp, following sequence number must increment by 1
      return prev_entry_elems[0] + "-" + std::to_string(prev_seq_num + 1);
    } else {
      // given different timestamp, sequence number starts from 0
      return entry_elems[0] + "-" + "0";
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