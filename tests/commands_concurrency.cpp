#include "commands.h"
#include "utils.h"

#include <barrier>
#include <chrono>
#include <cstdlib>
#include <future>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

using namespace std::chrono_literals;

void require(bool condition, const char* message) {
  if (!condition) {
    std::cerr << "FAIL: " << message << std::endl;
    std::exit(1);
  }
}

void concurrent_storage() {
  constexpr int clients = 8;
  constexpr int writes = 300;
  std::barrier start(clients);
  std::vector<std::thread> threads;
  for (int client = 0; client < clients; ++client) {
    threads.emplace_back([&, client] {
      start.arrive_and_wait();
      for (int i = 0; i < writes; ++i) {
        const auto key = "key-" + std::to_string(client) + "-" + std::to_string(i);
        require(execute_command({"SET", key, key}) == "+OK\r\n", "SET response");
        require(execute_command({"GET", key}) == format_bulk_string(key), "concurrent SET/GET");
        execute_command({"RPUSH", "shared-list", key});
        execute_command({"LRANGE", "shared-list", "0", "1"});
        execute_command({"XADD", "shared-stream", "1-*", "field", "value"});
        execute_command({"TYPE", "shared-stream"});
      }
    });
  }
  for (auto& thread : threads) thread.join();
  require(execute_command({"LLEN", "shared-list"}) == format_integer(clients * writes),
          "concurrent pushes must not lose items");
  std::vector<RespValue> expected_entries;
  for (int i = 0; i < clients * writes; ++i) {
    expected_entries.push_back(RespValue{std::vector<RespValue>{
        RespValue{"1-" + std::to_string(i)},
        RespValue{std::vector<RespValue>{RespValue{std::string("field")},
                                          RespValue{std::string("value")}}}}});
  }
  require(execute_command({"XRANGE", "shared-stream", "-", "+"}) ==
              format_resp_array(expected_entries), "concurrent XADD IDs must be unique and ordered");
}

void blocking_pop() {
  execute_command({"RPUSH", "immediate", "first", "second"});
  require(execute_command({"BLPOP", "immediate", "0"}) ==
              format_array({"immediate", "first"}), "BLPOP returns the removed item");

  for (const auto& push : {"LPUSH", "RPUSH"}) {
    const std::string key = std::string("blocking-") + push;
    auto consumer = std::async(std::launch::async, [key] {
      return execute_command({"BLPOP", key, "0"});
    });
    // Give BLPOP a chance to register; either ordering must complete correctly.
    std::this_thread::sleep_for(20ms);
    auto producer = std::async(std::launch::async, [key, push] {
      return execute_command({push, key, "item"});
    });
    require(producer.wait_for(2s) == std::future_status::ready,
            "blocked BLPOP must release the storage lock");
    require(producer.get() == ":1\r\n", "push length before serving blocked clients");
    require(consumer.wait_for(2s) == std::future_status::ready, "BLPOP must wake");
    require(consumer.get() == format_array({key, "item"}), "BLPOP receives pushed item");
    require(execute_command({"LLEN", key}) == ":0\r\n", "delivered item must be consumed");
    require(execute_command({"LPOP", key}) == format_null_bulk_string(), "empty LPOP is safe");
  }

  require(execute_command({"BLPOP", "expired-waiter", "0.001"}) == format_null_array(),
          "BLPOP timeout");
  execute_command({"RPUSH", "expired-waiter", "retained"});
  require(execute_command({"LPOP", "expired-waiter"}) == format_bulk_string("retained"),
          "timed out waiter must be removed");

  for (int i = 0; i < 100; ++i) {
    const auto key = "timeout-race-" + std::to_string(i);
    auto consumer = std::async(std::launch::async, [key] {
      return execute_command({"BLPOP", key, "0.001"});
    });
    std::this_thread::sleep_for(1ms);
    execute_command({"RPUSH", key, "item"});
    require(consumer.wait_for(2s) == std::future_status::ready, "timeout race must finish");
    const auto result = consumer.get();
    if (result == format_null_array()) {
      require(execute_command({"LPOP", key}) == format_bulk_string("item"),
              "push after timeout must retain the item");
    } else {
      require(result == format_array({key, "item"}), "timeout race delivery");
      require(execute_command({"LLEN", key}) == ":0\r\n", "delivery happens exactly once");
    }
  }
}

int main() {
  // Bound the test even if a regression deadlocks the command dispatcher.
  std::promise<void> finished;
  auto done = finished.get_future();
  std::thread watchdog([&] {
    require(done.wait_for(15s) == std::future_status::ready, "test deadlocked");
  });
  concurrent_storage();
  blocking_pop();
  finished.set_value();
  watchdog.join();
  std::cout << "PASS: concurrent storage, blocking delivery, timeout races\n";
}
