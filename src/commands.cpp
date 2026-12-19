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
#include <semaphore>
#include <memory>
#include <mutex>

#include "utils.h"
#include "commands.h"
#include "stream_id.h"

struct Waiter {
  std::binary_semaphore ready{0};
  std::optional<std::string> value;
};

namespace {

using Expiry = std::optional<std::chrono::system_clock::time_point>;

// execute_command holds this mutex throughout every handler, except while
// BLPOP waits. It protects all storage, waiter queues, and Waiter::value.
std::mutex storage_mutex;
std::unordered_map<std::string, std::pair<std::string, Expiry>> table;
std::unordered_map<std::string, std::deque<std::string>> list_map;
std::unordered_map<std::string, std::deque<std::shared_ptr<Waiter>>> waiters;
std::unordered_map<std::string, std::deque<StreamEntry>> streams;


std::string handle_ping(const std::vector<std::string>& args) {
  if (args.size() != 1 && args.size() != 2) {
    return format_simple_error("ERR wrong number of arguments for 'ping' command");
  }

  if (args.size() == 2) {
    return format_bulk_string(args[1]);
  }

  return format_simple_string("PONG");
}

std::string handle_echo(const std::vector<std::string>& args) {
  if (args.size() != 2) {
    return format_simple_error("ERR wrong number of arguments for 'echo' command");
  }

  return format_bulk_string(args[1]);
}

std::string handle_set(const std::vector<std::string>& args) {
  if (args.size() < 3) {
    return format_simple_error("ERR wrong number of arguments for 'set' command");
  }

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
  if (args.size() != 2) {
    return format_simple_error("ERR wrong number of arguments for 'get' command");
  }

  std::string key = args[1];
  auto it = table.find(key);
  if (it == table.end()) {
    return format_null_bulk_string();
  }
  const auto& pair = it->second;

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

// Called with storage_mutex held, after the entire push has been applied.
void serve_list_waiters(const std::string& list_name) {
  auto& list = list_map[list_name];
  auto& pending = waiters[list_name];
  while (!list.empty() && !pending.empty()) {
    auto waiter = pending.front();
    pending.pop_front();
    waiter->value = std::move(list.front());
    list.pop_front();
    waiter->ready.release();
  }
}

std::string handle_lpush(const std::vector<std::string>& args) {
  if (args.size() < 3) {
    return format_simple_error("ERR wrong number of arguments for 'lpush' command");
  }

  std::string list_name = args[1];

  for (int i = 2; i < std::size(args); i++) {
    std::string elem = args[i];
    list_map[list_name].push_front(elem);
  }

  int total_elems = list_map[list_name].size();
  serve_list_waiters(list_name);
  return format_integer(total_elems);
}

std::string handle_rpush(const std::vector<std::string>& args) {
  if (args.size() < 3) {
    return format_simple_error("ERR wrong number of arguments for 'rpush' command");
  }

  std::string list_name = args[1];

  for (int i = 2; i < std::size(args); i++) {
    std::string elem = args[i];
    list_map[list_name].push_back(elem);
  }

  int total_elems = list_map[list_name].size();
  serve_list_waiters(list_name);
  return format_integer(total_elems);
}

std::string handle_lrange(const std::vector<std::string>& args) {
  if (args.size() != 4) {
    return format_simple_error("ERR wrong number of arguments for 'lrange' command");
  }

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
  if (args.size() != 2) {
    return format_simple_error("ERR wrong number of arguments for 'llen' command");
  }

  std::string list_name = args[1];

  if (list_map.contains(list_name)) {
    return format_integer(list_map[list_name].size());
  }

  return format_integer(0);
}

std::string handle_lpop(const std::vector<std::string>& args) {
  if (args.size() != 2 && args.size() != 3) {
    return format_simple_error("ERR wrong number of arguments for 'lpop' command");
  }

  std::string list_name = args[1];

  if (!list_map.contains(list_name) || list_map[list_name].empty()) {
    return format_null_bulk_string();
  }

  if (std::size(args) == 2) {
    std::string first = list_map[list_name].front();
    list_map[list_name].pop_front();
    return format_bulk_string(first);
  }

  if (std::size(args) == 3) {
    std::vector<std::string> removed_elems;
    int size = static_cast<int>(list_map[list_name].size());
    int total_elems_to_remove = std::min(size, stoi(args[2]));

    for (int i = 0; i < total_elems_to_remove; i++) {
      removed_elems.push_back(list_map[list_name].front());
      list_map[list_name].pop_front();
    }

    return format_array(removed_elems);
  }

  return format_null_bulk_string();
}

std::string handle_blpop(const std::vector<std::string>& args,
                         std::unique_lock<std::mutex>& storage_lock) {
  if (args.size() != 3) {
    return format_simple_error("ERR wrong number of arguments for 'blpop' command");
  }

  std::string list_name = args[1];

  // if element exists, return immediately
  if (list_map[list_name].size() != 0) {
    std::string value = std::move(list_map[list_name].front());
    list_map[list_name].pop_front();
    return format_array({list_name, value});
  }

  bool signalled;
  if (std::size(args) == 3) {
    float timeout = stof(args[2]);
    auto waiter = std::make_shared<Waiter>();
    waiters[list_name].push_back(waiter);

    // Register before unlocking so a push cannot miss this waiter. Never
    // retain references or iterators into shared containers across the wait.
    storage_lock.unlock();
    if (timeout == 0) {
      // infinite timeout
      waiter->ready.acquire();
      signalled = true;

    } else {      
      signalled = waiter->ready.try_acquire_for(
        std::chrono::duration<double>(timeout)
      );
    }
    storage_lock.lock();

    // A producer may have fulfilled the waiter after the timed wait expired
    // but before we reacquired the lock. Resolve delivery/cancellation here.
    if (!signalled && !waiter->value.has_value()) {
      // still unfulfilled: cancel waiting request
      std::erase(waiters[list_name], waiter);
      return format_null_array();
    }

    return format_array({list_name, *waiter->value});
  }

  return format_null_array();
}

std::string handle_type(const std::vector<std::string>& args) {
  if (args.size() != 2) {
    return format_simple_error("ERR wrong number of arguments for 'type' command");
  }

  std::string key = args[1];
  if (table.contains(key)) {
    return format_simple_string("string");
  }

  if (streams.contains(key)) {
    return format_simple_string("stream");
  }

  return format_simple_string("none");
}

std::string handle_xadd(const std::vector<std::string>& args) {
  if (args.size() < 5 || (args.size() - 3) % 2 != 0) {
    return "-ERR wrong number of arguments for 'xadd' command\r\n";
  }
  
  std::string stream_key = args[1];
  std::string entry_id = args[2];
  if (entry_id == "0-0") {
    return format_simple_error("ERR The ID specified in XADD must be greater than 0-0");
  }

  StreamEntryId prev_entry_id{0, 0};
  if (!streams[stream_key].empty()) {
    prev_entry_id = streams[stream_key].back().entry_id; 
  }

  std::string next_entry_id = resolve_entry_id(entry_id, prev_entry_id);
  if (next_entry_id == "") {
    return format_simple_error("ERR The ID specified in XADD is equal or smaller than the target stream top item");
  }

  StreamEntry stream{parse_entry_id(next_entry_id, 0), {}};
  for (int i = 3; i < args.size(); i+=2) {
    std::string key = args[i];
    std::string val = args[i+1];
    stream.data[key] = val;
  }

  streams[stream_key].push_back(stream);
  return format_bulk_string(next_entry_id);
}

std::string handle_xrange(const std::vector<std::string>& args) {
  if (args.size() != 4) {
    return format_simple_error("xrange require 4 arguments");
  }

  std::string stream_key = args[1];
  if (streams.find(stream_key) == streams.end()) {
    return format_null_array();
  }

  StreamEntryId start = parse_entry_id(args[2], 0);
  StreamEntryId end = parse_entry_id(args[3], utils::MAX_VALUE);
  
  std::vector<StreamEntry> res = filter_stream(streams[stream_key], start, end);

  if (res.empty()) {
    return format_null_array();
  }

  return format_resp_array(build_stream_entries(res));
}

std::string handle_xread(const std::vector<std::string>& args) {
  if (args.size() < 4 || args.size() % 2 != 0) {
    return format_simple_error("ERR wrong number of arguments for 'xread' command");
  }

  if (to_lower(args[1]) != "streams") {
    return format_simple_error("ERR syntax error");
  }

  const std::size_t stream_count = (args.size() - 2) / 2; 
  std::vector<RespValue> stream_responses;
  for (size_t i = 0; i < stream_count; i++) {
    std::vector<RespValue> stream_response;
    std::string stream_key = args[2 + i];
    if (streams.find(stream_key) == streams.end()) {
      continue;
    }

    StreamEntryId last_seen = parse_entry_id(args[2 + stream_count + i], 0);
    std::vector<StreamEntry> entries = filter_stream_after(streams[stream_key], last_seen);

    if (entries.empty()) {
      continue;
    }

    // [stream_key, [entry, entry, ...]]
    stream_response.push_back(RespValue{stream_key});
    stream_response.push_back(RespValue{
        build_stream_entries(entries)
    });

    // [[stream_key, [entry, entry, ...]]]
    stream_responses.push_back(RespValue{std::move(stream_response)});
  }

  if (stream_responses.empty()) {
    return format_null_array();
  }

  return format_resp_array(stream_responses);
}

}

std::string execute_command(const std::vector<std::string>& args) {
    std::unique_lock<std::mutex> storage_lock(storage_mutex);
    std::string command = to_lower(args[0]);

    if (command == "ping")   return handle_ping(args);
    if (command == "echo")   return handle_echo(args);
    if (command == "set")    return handle_set(args);
    if (command == "get")    return handle_get(args);
    if (command == "lpush")  return handle_lpush(args);
    if (command == "rpush")  return handle_rpush(args);
    if (command == "lrange") return handle_lrange(args);
    if (command == "llen")   return handle_llen(args);
    if (command == "lpop")   return handle_lpop(args);
    if (command == "blpop")  return handle_blpop(args, storage_lock);
    if (command == "type")   return handle_type(args);
    if (command == "xadd")   return handle_xadd(args);
    if (command == "xrange") return handle_xrange(args);
    if (command == "xread")  return handle_xread(args);

    return format_simple_error("ERR unknown command");
}
