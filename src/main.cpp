#include <iostream>
#include <cstdlib>
#include <string>
#include <cstring>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <thread>
#include <string_view>
#include <unordered_map>
#include <ctime>
#include <chrono>
#include <optional>
#include <vector>
#include <algorithm>
#include "utils.h"

using Expiry = std::optional<std::chrono::system_clock::time_point>;

std::unordered_map<std::string, std::pair<std::string, Expiry>> table;
std::unordered_map<std::string, std::vector<std::string>> list_map;

std::string execute_command(const std::vector<std::string>& args) {
  // verify command type
  std::string command_type = to_lower(args[0]);
  std::string response = "";
  int num_args = std::size(args);
  if (command_type == "ping") {
    response = format_simple_string("PONG");

  } else if (command_type == "echo") {
    response = format_bulk_string(args[1]);

  } else if (command_type == "set") {
    std::string key = args[1];
    std::string val = args[2];
    
    if (num_args > 4) {
      // expiry flag given
      std::string opt_key = args[3];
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

    response = format_simple_string("OK");

  } else if (command_type == "get") {
    std::string key = args[1];
    std::pair<std::string, Expiry> pair = table.at(key);

    auto now = std::chrono::system_clock::now();
    std::string val = pair.first;
    Expiry expiry_time = pair.second;

    if (expiry_time && now >= *expiry_time) {
      // expired
      response = format_null_bulk_string();
    } else {
      // not expired
      response = format_bulk_string(val);
    }

  } else if (command_type == "lpush") {
    std::string list_name = args[1];

    for (int i = 2; i < num_args; i++) {
      std::string elem = args[i];
      std::vector<std::string> vec = list_map[list_name];
      vec.emplace(vec.begin(), elem);
    }

    int total_elems = list_map[list_name].size();
    response = format_integer(total_elems);

  } else if (command_type == "rpush") {
    std::string list_name = args[1];

    for (int i = 2; i < num_args; i++) {
      std::string elem = args[i];
      list_map[list_name].push_back(elem);
    }

    int total_elems = list_map[list_name].size();
    response = format_integer(total_elems);

  } else if (command_type == "lrange") {
    std::string list_name = args[1];
    int start = std::stoi(args[2]);
    int stop = std::stoi(args[3]);
    std::vector<std::string> elems;

    if (!list_map.contains(list_name)){
      // do nothing
    } else {
      std::vector<std::string> list = list_map[list_name];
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
        // do nothing
      } else {
        stop = std::min(stop, size-1);

        for (int i = start; i <= stop; i++) {
          elems.push_back(list[i]);
        }
      }
    }

    response = format_array(elems);

  }

  return response;
}

std::vector<std::string> parse_input(std::string command) {
  int total_elements;
  int ptr = 1;

  // get total elements in resp array
  while (ptr < command.length()) {
    char c = command[ptr];
    if (c < '0' || c > '9') {
      total_elements = std::stoi(command.substr(1, ptr-1));
      break;
    }
    ptr++;
  }

  // retrieve all arguments in the array
  std::vector<std::string> args(total_elements); 
  for (int i = 0; i < total_elements; i++) {
    bool is_arg_found = false;
    while (ptr < command.length() && !is_arg_found) {
      ptr += 3;
      int arg_length;
      for (int j = ptr; j < command.length(); j++) {
        char c = command[j];

        if (c < '0' || c > '9') {
          arg_length = std::stoi(command.substr(ptr, j-ptr));
          ptr = j + 2;
          break;
        }
      }
      args[i] = command.substr(ptr, arg_length);
      ptr += arg_length;
      is_arg_found = true;
    }
  }
  
  return args;
}

void handle_socket(int client_fd) {
  char buffer[1024];

  while (true) {
    int bytes_received = recv(client_fd, buffer, sizeof(buffer), 0);
    if (bytes_received <= 0) {
      break;
    }
    std::string command(buffer, bytes_received);

    std::vector<std::string> args = parse_input(command);
    std::string response = execute_command(args);
    send(client_fd, response.data(), response.size(), 0);
  }

  close(client_fd);
}

int main(int argc, char **argv) {
  // Flush after every std::cout / std::cerr
  std::cout << std::unitbuf;
  std::cerr << std::unitbuf;
  
  int server_fd = socket(AF_INET, SOCK_STREAM, 0);
  if (server_fd < 0) {
   std::cerr << "Failed to create server socket\n";
   return 1;
  }
  
  // Since the tester restarts your program quite often, setting SO_REUSEADDR
  // ensures that we don't run into 'Address already in use' errors
  int reuse = 1;
  if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0) {
    std::cerr << "setsockopt failed\n";
    return 1;
  }
  
  struct sockaddr_in server_addr;
  server_addr.sin_family = AF_INET;
  server_addr.sin_addr.s_addr = INADDR_ANY;
  server_addr.sin_port = htons(6379);
  
  if (bind(server_fd, (struct sockaddr *) &server_addr, sizeof(server_addr)) != 0) {
    std::cerr << "Failed to bind to port 6379\n";
    return 1;
  }
  
  int connection_backlog = 5;
  if (listen(server_fd, connection_backlog) != 0) {
    std::cerr << "listen failed\n";
    return 1;
  }

  struct sockaddr_in client_addr;
  int client_addr_len = sizeof(client_addr);
  std::cout << "Waiting for a client to connect...\n";

  // You can use print statements as follows for debugging, they'll be visible when running tests.
  std::cout << "Logs from your program will appear here!\n";

  while (true) {
    // accepting connection request
    int client_fd = accept(server_fd, (struct sockaddr *) &client_addr, (socklen_t *) &client_addr_len);
    std::cout << "Client connected\n";

    if (client_fd >= 0) {
      std::thread(handle_socket, client_fd).detach();
    }
  }
  
  close(server_fd);

  return 0;
}
