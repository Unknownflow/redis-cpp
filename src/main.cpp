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
#include <vector>
#include <algorithm>
#include <cerrno>
#include "utils.h"
#include "commands.h"
#include "resp_parser.h"

namespace {

bool send_all(int client_fd, std::string_view response) {
  while (!response.empty()) {
    const auto sent = send(client_fd, response.data(), response.size(), MSG_NOSIGNAL);
    if (sent < 0 && errno == EINTR) {
      continue;
    }
    if (sent <= 0) {
      return false;
    }
    response.remove_prefix(static_cast<std::size_t>(sent));
  }
  return true;
}

}  // namespace

void handle_socket(int client_fd) {
  char buffer[1024];
  std::string pending_input;
  bool connected = true;

  while (connected) {
    const auto bytes_received = recv(client_fd, buffer, sizeof(buffer), 0);
    if (bytes_received < 0 && errno == EINTR) {
      continue;
    }
    if (bytes_received <= 0) {
      break;
    }
    pending_input.append(buffer, static_cast<std::size_t>(bytes_received));

    std::size_t consumed = 0;
    while (consumed < pending_input.size()) {
      auto command = parse_command(std::string_view(pending_input).substr(consumed));
      if (command.status == CommandParseStatus::Incomplete) {
        break;  // Keep these bytes until the next recv completes the command.
      }
      if (command.status == CommandParseStatus::Invalid) {
        send_all(client_fd, format_simple_error("ERR Protocol error: invalid command frame"));
        connected = false;
        break;
      }

      consumed += command.bytes_consumed;
      if (!send_all(client_fd, execute_command(command.args))) {
        connected = false;
        break;
      }
    }
    pending_input.erase(0, consumed);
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
