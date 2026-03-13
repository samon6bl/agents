#pragma once

#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "code_graph/graph_model.hpp"
#include "code_graph/project_options.hpp"

namespace code_graph {

enum class QueryOutputFormat {
  kJson,
  kCsv,
};

struct QueryResult {
  std::vector<std::string> columns;
  nlohmann::json rows = nlohmann::json::array();
};

class MemgraphWriter {
 public:
  static void ImportGraph(const GraphStore& graph, const MemgraphOptions& options,
                          bool clear_first);
  static QueryResult ExecuteQuery(const std::string& cypher,
                                  const MemgraphOptions& options);
  static std::string FormatQueryResult(const QueryResult& result,
                                       QueryOutputFormat format);
};

}  // namespace code_graph
