#include <cstdint>
#include <string>
#include "utils.h"

std::string resolve_entry_id(std::string entry_id, std::string prev_entry_id) {
  std::vector<std::string> entry_elems = split_string(entry_id, '-');
  std::vector<std::string> prev_entry_elems = split_string(prev_entry_id, '-');

  if (entry_elems.size() != 2) {
    return "";
  }

  std::uint64_t entry_ms_time = std::stoull(entry_elems[0]);
  std::uint64_t prev_ms_time = std::stoull(prev_entry_elems[0]);
  std::uint64_t prev_seq_num = std::stoull(prev_entry_elems[1]);

  if (entry_ms_time < prev_ms_time) {
    return "";
  }
  
  if (entry_elems[1] == "*") {
    if (entry_ms_time == prev_ms_time) {
      return prev_entry_elems[0] + "-" + std::to_string(prev_seq_num + 1);
    } else {
      return entry_elems[0] + "-" + "0";
    }
  }
  
  std::uint64_t entry_seq_num = std::stoull(entry_elems[1]);

  if ((entry_ms_time > prev_ms_time) || 
    (entry_ms_time == prev_ms_time && entry_seq_num > prev_seq_num)) {
      return entry_id;
    }
  
  return "";
}