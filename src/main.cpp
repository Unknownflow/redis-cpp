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
#include <algorithm>
#include <cctype>
#include <unordered_map>

std::unordered_map<std::string, std::string> table;

// takes a copy by value
std::string to_lower(std::string s) {   
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    return s;
}

std::string format_simple_string(std::string s) {
  return "+" + s + "\r\n";
}

std::string format_bulk_string(std::string s) {
  return "$" + std::to_string(s.size()) + "\r\n" + s + "\r\n";
}

void parse_command(std::string command, int client_fd) {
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
  std::string args[total_elements]; 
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

  // verify command type
  std::string command_type = to_lower(args[0]);
  std::string response = "";
  if (command_type == "ping") {
    response = format_simple_string("PONG");
  } else if (command_type == "echo") {
    response = format_bulk_string(args[1]);
  } else if (command_type == "set") {
    std::string key = args[1];
    std::string val = args[2];
    table[key] = val;
    response = format_simple_string("OK");
  } else if (command_type == "get") {
    std::string key = args[1];
    std::string val = table.at(key);
    response = format_bulk_string(val);
  }
  send(client_fd, response.data(), response.size(), 0);

}

void handle_socket(int client_fd) {
  char buffer[1024];
  while (true) {
    int bytes_received = recv(client_fd, buffer, sizeof(buffer), 0);
    if (bytes_received <= 0) {
      break;
    }
    std::string command(buffer, bytes_received);
    parse_command(command, client_fd);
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
