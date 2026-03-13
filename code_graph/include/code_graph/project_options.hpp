#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace code_graph {

struct MemgraphOptions {
  std::string host = "127.0.0.1";
  int port = 7687;
  std::string username;
  std::string password;
  bool use_ssl = false;
};

struct ProjectOptions {
  std::filesystem::path source_root;
  std::filesystem::path compile_commands_path;
  std::string clang_binary = "clang++-18";
  std::vector<std::string> fallback_compile_args = {"-std=c++20"};
  bool clear_before_import = false;
  bool verbose = false;
  MemgraphOptions memgraph;
};

}  // namespace code_graph
