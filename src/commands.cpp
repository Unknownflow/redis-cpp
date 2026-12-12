#include <iostream>
#include <string>
#include <thread>
#include <string_view>
#include <unordered_map>
#include <chrono>
#include <vector>
#include <algorithm>
#include <optional>
#include <deque>
#include "utils.h"
#include "commands.h"

namespace {

using Expiry = std::optional<std::chrono::system_clock::time_point>;

std::unordered_map<std::string, std::pair<std::string, Expiry>> table;
std::unordered_map<std::string, std::deque<std::string>> list_map;

std::string handle_set(const std::vector<std::string>& args) {
  std::string key = args[1];
  std::string val = args[2];
  
  if (std::size(args) > 4) {
    // expiry flag given
    std::string opt_key = args[3]; // accept only EX or PX for now
    int opt_val = std::stoi(args[4]);
    
    auto now = std::chrono::system_clock::now();
    Expiry expiry_time;

    if (opt_key == "EX") {
      // EX flag represents seconds expiry
      expiry_time = now + std::chrono::seconds(opt_val);
    } else if (opt_key == "PX") {
      // PX flag represents milliseconds expiry
      expiry_time = now + std::chrono::milliseconds(opt_val);
    }
    table[key] = {val, expiry_time};
  } else {
    // expiry flag not given
    table[key] = {val, std::nullopt};
  }

  return format_simple_string("OK");
}

std::string handle_get(const std::vector<std::string>& args) {
  std::string key = args[1];
  std::pair<std::string, Expiry> pair = table.at(key);

  auto now = std::chrono::system_clock::now();
  std::string val = pair.first;
  Expiry expiry_time = pair.second;

  if (expiry_time && now >= *expiry_time) {
    // expired
    return format_null_bulk_string();
  } else {
    // not expired
    return format_bulk_string(val);
  }
}

std::string handle_lpush(const std::vector<std::string>& args) {
  std::string list_name = args[1];

  for (int i = 2; i < std::size(args); i++) {
    std::string elem = args[i];
    list_map[list_name].push_front(elem);
  }

  int total_elems = list_map[list_name].size();
  return format_integer(total_elems);
}

std::string handle_rpush(const std::vector<std::string>& args) {
  std::string list_name = args[1];

  for (int i = 2; i < std::size(args); i++) {
    std::string elem = args[i];
    list_map[list_name].push_back(elem);
  }

  int total_elems = list_map[list_name].size();
  return format_integer(total_elems);
}

std::string handle_lrange(const std::vector<std::string>& args) {
  std::string list_name = args[1];
  int start = std::stoi(args[2]);
  int stop = std::stoi(args[3]);
  std::vector<std::string> elems;

  if (!list_map.contains(list_name)){
    // if list does not exist, do nothing
  } else {
    std::deque<std::string> list = list_map[list_name];
    int size = static_cast<int>(list.size());

    // normalise negative inputs
    if (start < -size) {
      start = 0;
    } else if (start < 0) {
      start += size;
    }
    if (stop < 0) {
      stop += size;
    }

    if (start >= size || start > stop) {
      // if range is invalid, do nothing
    } else {
      // stop should not exceed length of array
      stop = std::min(stop, size-1);

      for (int i = start; i <= stop; i++) {
        elems.push_back(list[i]);
      }
    }
  }

  return format_array(elems);
}

std::string handle_llen(const std::vector<std::string>& args) {
  std::string list_name = args[1];

  if (list_map.contains(list_name)) {
    return format_integer(list_map[list_name].size());
  }

  return format_integer(0);
}

std::string handle_lpop(const std::vector<std::string>& args) {
  std::string list_name = args[1];

  if (!list_map.contains(list_name)) {
    return format_null_bulk_string();
  }

  std::deque<std::string> all_elems = list_map[list_name];
  if (std::size(args) > 3) {
    std::vector<std::string> removed_elems;

    for (int i = 2; i < std::size(args); i++) {
      // no more elements to remove from deque
      if (all_elems.size() == 0) {
        break;
      }

      int idx = stoi(args[i]);
      removed_elems.push_back(all_elems[idx]);

      // remove elem at index (idx) in deque
      if (idx >= 0 && idx < all_elems.size()) {
        all_elems.erase(all_elems.begin() + idx);
      }
    }

    return format_array(removed_elems);
  } else {
    std::string first = all_elems.front();
    all_elems.pop_front();
    return format_bulk_string(first);
  }

}

}

std::string execute_command(const std::vector<std::string>& args) {
    std::string command = to_lower(args[0]);

    if (command == "ping")   return format_simple_string("PONG");
    if (command == "echo")   return format_bulk_string(args[1]);
    if (command == "set")    return handle_set(args);
    if (command == "get")    return handle_get(args);
    if (command == "lpush")  return handle_lpush(args);
    if (command == "rpush")  return handle_rpush(args);
    if (command == "lrange") return handle_lrange(args);
    if (command == "llen")   return handle_llen(args);
    if (command == "lpop")   return handle_lpop(args);

    return "";
}