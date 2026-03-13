#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "code_graph/memgraph_writer.hpp"
#include "code_graph/project_graph_extractor.hpp"
#include "code_graph/project_options.hpp"

namespace {

enum class CommandMode {
  kIndex,
  kQuery,
};

struct QueryCommandOptions {
  code_graph::MemgraphOptions memgraph;
  std::string cypher;
  code_graph::QueryOutputFormat format = code_graph::QueryOutputFormat::kJson;
};

void PrintUsage() {
  std::cout
      << "Usage:\n"
      << "  code_graph index --source-root <path> [options]\n"
      << "  code_graph query --cypher <query> [options]\n"
      << "\n"
      << "Index options:\n"
      << "  --source-root <path>          Root C++ source directory\n"
      << "  --compile-commands <path>     Path to compile_commands.json\n"
      << "  --clang-binary <path>         Clang binary used for AST JSON dumping\n"
      << "  --compile-arg <arg>           Extra fallback compile arg, repeatable\n"
      << "  --clear                       Delete existing graph before import\n"
      << "  --verbose                     Print compiler invocations\n"
      << "\n"
      << "Query options:\n"
      << "  --cypher <query>              Cypher query to execute\n"
      << "  --query-file <path>           Read Cypher query from file\n"
      << "  --format <json|csv>           Output format, default json\n"
      << "\n"
      << "Memgraph options:\n"
      << "  --memgraph-host <host>        Memgraph host\n"
      << "  --memgraph-port <port>        Memgraph Bolt port\n"
      << "  --memgraph-user <user>        Memgraph username\n"
      << "  --memgraph-password <pass>    Memgraph password\n";
}

std::string RequireValue(const std::vector<std::string>& args, std::size_t& index) {
  if (index + 1 >= args.size()) {
    throw std::runtime_error("Missing value for argument: " + args[index]);
  }
  ++index;
  return args[index];
}

std::string ReadFile(const std::string& path) {
  std::ifstream input(path);
  if (!input.is_open()) {
    throw std::runtime_error("Unable to open file: " + path);
  }
  std::ostringstream buffer;
  buffer << input.rdbuf();
  return buffer.str();
}

std::string ReadStdinIfAvailable() {
  std::ostringstream buffer;
  buffer << std::cin.rdbuf();
  return buffer.str();
}

void ParseMemgraphOption(const std::string& arg, const std::vector<std::string>& args,
                         std::size_t& index, code_graph::MemgraphOptions& memgraph) {
  if (arg == "--memgraph-host") {
    memgraph.host = RequireValue(args, index);
    return;
  }
  if (arg == "--memgraph-port") {
    memgraph.port = std::stoi(RequireValue(args, index));
    return;
  }
  if (arg == "--memgraph-user") {
    memgraph.username = RequireValue(args, index);
    return;
  }
  if (arg == "--memgraph-password") {
    memgraph.password = RequireValue(args, index);
    return;
  }
  throw std::runtime_error("Unknown argument: " + arg);
}

code_graph::ProjectOptions ParseIndexArgs(const std::vector<std::string>& args) {
  code_graph::ProjectOptions options;
  options.fallback_compile_args = {"-std=c++20"};

  for (std::size_t index = 0; index < args.size(); ++index) {
    const auto& arg = args[index];
    if (arg == "--source-root") {
      options.source_root = RequireValue(args, index);
      continue;
    }
    if (arg == "--compile-commands") {
      options.compile_commands_path = RequireValue(args, index);
      continue;
    }
    if (arg == "--clang-binary") {
      options.clang_binary = RequireValue(args, index);
      continue;
    }
    if (arg == "--compile-arg") {
      options.fallback_compile_args.push_back(RequireValue(args, index));
      continue;
    }
    if (arg == "--clear") {
      options.clear_before_import = true;
      continue;
    }
    if (arg == "--verbose") {
      options.verbose = true;
      continue;
    }
    ParseMemgraphOption(arg, args, index, options.memgraph);
  }

  if (options.source_root.empty()) {
    throw std::runtime_error("--source-root is required for index mode");
  }
  return options;
}

QueryCommandOptions ParseQueryArgs(const std::vector<std::string>& args) {
  QueryCommandOptions options;

  for (std::size_t index = 0; index < args.size(); ++index) {
    const auto& arg = args[index];
    if (arg == "--cypher") {
      options.cypher = RequireValue(args, index);
      continue;
    }
    if (arg == "--query-file") {
      options.cypher = ReadFile(RequireValue(args, index));
      continue;
    }
    if (arg == "--format") {
      const auto format = RequireValue(args, index);
      if (format == "json") {
        options.format = code_graph::QueryOutputFormat::kJson;
        continue;
      }
      if (format == "csv") {
        options.format = code_graph::QueryOutputFormat::kCsv;
        continue;
      }
      throw std::runtime_error("Unsupported query output format: " + format);
    }
    ParseMemgraphOption(arg, args, index, options.memgraph);
  }

  if (options.cypher.empty()) {
    options.cypher = ReadStdinIfAvailable();
  }
  if (options.cypher.empty()) {
    throw std::runtime_error("Provide --cypher, --query-file, or pipe a query on stdin");
  }

  return options;
}

CommandMode ParseMode(std::vector<std::string>& args) {
  if (!args.empty() && args.front() == "query") {
    args.erase(args.begin());
    return CommandMode::kQuery;
  }
  if (!args.empty() && args.front() == "index") {
    args.erase(args.begin());
    return CommandMode::kIndex;
  }
  return CommandMode::kIndex;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    if (argc == 1) {
      PrintUsage();
      return EXIT_FAILURE;
    }

    std::vector<std::string> args(argv + 1, argv + argc);
    const auto mode = ParseMode(args);

    if (mode == CommandMode::kQuery) {
      const auto options = ParseQueryArgs(args);
      const auto result =
          code_graph::MemgraphWriter::ExecuteQuery(options.cypher, options.memgraph);
      std::cout << code_graph::MemgraphWriter::FormatQueryResult(result, options.format)
                << '\n';
      return EXIT_SUCCESS;
    }

    const auto options = ParseIndexArgs(args);
    code_graph::ProjectGraphExtractor extractor(options);
    const auto graph = extractor.BuildGraph();
    code_graph::MemgraphWriter::ImportGraph(graph, options.memgraph,
                                            options.clear_before_import);

    std::cout << "Imported " << graph.nodes().size() << " nodes and "
              << graph.edges().size() << " edges into Memgraph via mgclient\n";
    return EXIT_SUCCESS;
  } catch (const std::exception& error) {
    std::cerr << "[code_graph] " << error.what() << '\n';
    return EXIT_FAILURE;
  }
}
