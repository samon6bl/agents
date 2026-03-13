#include "code_graph/memgraph_writer.hpp"

#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

#include <mgclient.h>

namespace code_graph {
namespace {

struct MgValueDeleter {
  void operator()(mg_value* value) const {
    if (value) {
      mg_value_destroy(value);
    }
  }
};

struct MgMapDeleter {
  void operator()(mg_map* map) const {
    if (map) {
      mg_map_destroy(map);
    }
  }
};

using UniqueMgValue = std::unique_ptr<mg_value, MgValueDeleter>;
using UniqueMgMap = std::unique_ptr<mg_map, MgMapDeleter>;

class MgRuntimeGuard {
 public:
  MgRuntimeGuard() {
    if (mg_init() != 0) {
      throw std::runtime_error("mg_init failed");
    }
  }

  ~MgRuntimeGuard() { mg_finalize(); }
};

class SessionHandle {
 public:
  explicit SessionHandle(const MemgraphOptions& options) {
    mg_session_params* params = mg_session_params_make();
    if (!params) {
      throw std::runtime_error("Failed to allocate mgclient session params");
    }

    mg_session_params_set_host(params, options.host.c_str());
    mg_session_params_set_port(params, static_cast<uint16_t>(options.port));
    if (!options.username.empty()) {
      mg_session_params_set_username(params, options.username.c_str());
      mg_session_params_set_password(params, options.password.c_str());
    }
    mg_session_params_set_sslmode(
        params, options.use_ssl ? MG_SSLMODE_REQUIRE : MG_SSLMODE_DISABLE);

    const auto status = mg_connect(params, &session_);
    mg_session_params_destroy(params);
    if (status != 0 || !session_) {
      throw std::runtime_error("Failed to connect to Memgraph: " + LastError());
    }
  }

  ~SessionHandle() {
    if (session_) {
      mg_session_destroy(session_);
    }
  }

  mg_session* get() const { return session_; }

  std::string LastError() const {
    if (!session_) {
      return "unknown Memgraph error";
    }

    const auto* error = mg_session_error(session_);
    return error ? std::string(error) : std::string("unknown Memgraph error");
  }

 private:
  mg_session* session_ = nullptr;
};

class ParameterMap {
 public:
  explicit ParameterMap(uint32_t capacity)
      : map_(mg_map_make_empty(capacity)) {
    if (!map_) {
      throw std::runtime_error("Failed to allocate mgclient parameter map");
    }
  }

  void InsertString(const char* key, const std::string& value) {
    Insert(key, UniqueMgValue(mg_value_make_string(value.c_str())));
  }

  void InsertBool(const char* key, bool value) {
    Insert(key, UniqueMgValue(mg_value_make_bool(value ? 1 : 0)));
  }

  const mg_map* get() const { return map_.get(); }

 private:
  void Insert(const char* key, UniqueMgValue value) {
    if (!value) {
      throw std::runtime_error(std::string("Failed to allocate parameter value for ") +
                               key);
    }

    mg_value* raw_value = value.release();
    if (mg_map_insert(map_.get(), key, raw_value) != 0) {
      mg_value_destroy(raw_value);
      throw std::runtime_error(std::string("Failed to insert parameter: ") + key);
    }
  }

  UniqueMgMap map_;
};

std::string EscapeCsv(std::string_view value) {
  std::string escaped;
  escaped.reserve(value.size() + 2);
  escaped.push_back('"');
  for (char ch : value) {
    if (ch == '"') {
      escaped.push_back('"');
    }
    escaped.push_back(ch);
  }
  escaped.push_back('"');
  return escaped;
}

std::string MgStringToString(const mg_string* value) {
  if (!value) {
    return {};
  }

  return std::string(mg_string_data(value), mg_string_size(value));
}

void ThrowIfQueryError(int status, SessionHandle& session,
                       const std::string& action) {
  if (status != 0) {
    throw std::runtime_error(action + ": " + session.LastError());
  }
}

nlohmann::json ValueToJson(const mg_value* value);

nlohmann::json MapToJson(const mg_map* map) {
  nlohmann::json json_object = nlohmann::json::object();
  if (!map) {
    return json_object;
  }

  for (uint32_t index = 0; index < mg_map_size(map); ++index) {
    json_object[MgStringToString(mg_map_key_at(map, index))] =
        ValueToJson(mg_map_value_at(map, index));
  }
  return json_object;
}

nlohmann::json ListToJson(const mg_list* list) {
  nlohmann::json json_array = nlohmann::json::array();
  if (!list) {
    return json_array;
  }

  for (uint32_t index = 0; index < mg_list_size(list); ++index) {
    json_array.push_back(ValueToJson(mg_list_at(list, index)));
  }
  return json_array;
}

nlohmann::json NodeToJson(const mg_node* node) {
  nlohmann::json labels = nlohmann::json::array();
  if (!node) {
    return {
        {"kind", "node"},
        {"id", nullptr},
        {"labels", labels},
        {"properties", nlohmann::json::object()},
    };
  }

  for (uint32_t index = 0; index < mg_node_label_count(node); ++index) {
    labels.push_back(MgStringToString(mg_node_label_at(node, index)));
  }

  return {
      {"kind", "node"},
      {"id", mg_node_id(node)},
      {"labels", labels},
      {"properties", MapToJson(mg_node_properties(node))},
  };
}

nlohmann::json RelationshipToJson(const mg_relationship* relationship) {
  if (!relationship) {
    return {
        {"kind", "relationship"},
        {"id", nullptr},
        {"from", nullptr},
        {"to", nullptr},
        {"type", nullptr},
        {"properties", nlohmann::json::object()},
    };
  }

  return {
      {"kind", "relationship"},
      {"id", mg_relationship_id(relationship)},
      {"from", mg_relationship_start_id(relationship)},
      {"to", mg_relationship_end_id(relationship)},
      {"type", MgStringToString(mg_relationship_type(relationship))},
      {"properties", MapToJson(mg_relationship_properties(relationship))},
  };
}

nlohmann::json UnboundRelationshipToJson(
    const mg_unbound_relationship* relationship) {
  if (!relationship) {
    return {
        {"kind", "unbound_relationship"},
        {"id", nullptr},
        {"type", nullptr},
        {"properties", nlohmann::json::object()},
    };
  }

  return {
      {"kind", "unbound_relationship"},
      {"id", mg_unbound_relationship_id(relationship)},
      {"type", MgStringToString(mg_unbound_relationship_type(relationship))},
      {"properties", MapToJson(mg_unbound_relationship_properties(relationship))},
  };
}

nlohmann::json PathToJson(const mg_path* path) {
  nlohmann::json nodes = nlohmann::json::array();
  nlohmann::json relationships = nlohmann::json::array();
  if (!path) {
    return {
        {"kind", "path"},
        {"nodes", nodes},
        {"relationships", relationships},
    };
  }

  const uint32_t length = mg_path_length(path);
  for (uint32_t index = 0; index <= length; ++index) {
    nodes.push_back(NodeToJson(mg_path_node_at(path, index)));
  }
  for (uint32_t index = 0; index < length; ++index) {
    auto relationship = UnboundRelationshipToJson(mg_path_relationship_at(path, index));
    relationship["reversed"] =
        mg_path_relationship_reversed_at(path, index) != 0;
    relationships.push_back(std::move(relationship));
  }

  return {
      {"kind", "path"},
      {"nodes", nodes},
      {"relationships", relationships},
  };
}

nlohmann::json UnsupportedValueToJson(enum mg_value_type type) {
  return {
      {"kind", "unsupported"},
      {"type", static_cast<int>(type)},
  };
}

nlohmann::json ValueToJson(const mg_value* value) {
  if (!value) {
    return nullptr;
  }

  switch (mg_value_get_type(value)) {
    case MG_VALUE_TYPE_NULL:
      return nullptr;
    case MG_VALUE_TYPE_BOOL:
      return mg_value_bool(value) != 0;
    case MG_VALUE_TYPE_INTEGER:
      return mg_value_integer(value);
    case MG_VALUE_TYPE_FLOAT:
      return mg_value_float(value);
    case MG_VALUE_TYPE_STRING:
      return MgStringToString(mg_value_string(value));
    case MG_VALUE_TYPE_LIST:
      return ListToJson(mg_value_list(value));
    case MG_VALUE_TYPE_MAP:
      return MapToJson(mg_value_map(value));
    case MG_VALUE_TYPE_NODE:
      return NodeToJson(mg_value_node(value));
    case MG_VALUE_TYPE_RELATIONSHIP:
      return RelationshipToJson(mg_value_relationship(value));
    case MG_VALUE_TYPE_UNBOUND_RELATIONSHIP:
      return UnboundRelationshipToJson(mg_value_unbound_relationship(value));
    case MG_VALUE_TYPE_PATH:
      return PathToJson(mg_value_path(value));
    default:
      return UnsupportedValueToJson(mg_value_get_type(value));
  }
}

ParameterMap BuildNodeParams(const Node& node) {
  ParameterMap params(6);
  params.InsertString("key", node.key);
  params.InsertString("name", node.name);
  params.InsertString("qualified_name", node.qualified_name);
  params.InsertString("signature", node.signature);
  params.InsertString("file_path", node.file_path);
  params.InsertBool("external", node.external);
  return params;
}

ParameterMap BuildEdgeParams(const Edge& edge) {
  ParameterMap params(2);
  params.InsertString("from_key", edge.from);
  params.InsertString("to_key", edge.to);
  return params;
}

const mg_list* RunStatement(SessionHandle& session, const std::string& statement,
                            const mg_map* params) {
  const mg_list* columns = nullptr;
  ThrowIfQueryError(
      mg_session_run(session.get(), statement.c_str(), params, nullptr, &columns, nullptr),
      session, "Failed to run statement");
  ThrowIfQueryError(mg_session_pull(session.get(), nullptr), session,
                    "Failed to pull results");
  return columns;
}

void DrainResults(SessionHandle& session) {
  mg_result* result = nullptr;
  int status = 0;
  while ((status = mg_session_fetch(session.get(), &result)) == 1) {
  }
  if (status != 0) {
    throw std::runtime_error("Failed while fetching results: " + session.LastError());
  }
}

void ExecuteWrite(SessionHandle& session, const std::string& statement,
                  const mg_map* params) {
  RunStatement(session, statement, params);
  DrainResults(session);
}

QueryResult ExecuteRead(SessionHandle& session, const std::string& statement) {
  const auto* columns = RunStatement(session, statement, nullptr);
  QueryResult query_result;

  if (columns) {
    for (uint32_t index = 0; index < mg_list_size(columns); ++index) {
      const auto* column_value = mg_list_at(columns, index);
      if (column_value && mg_value_get_type(column_value) == MG_VALUE_TYPE_STRING) {
        query_result.columns.push_back(
            MgStringToString(mg_value_string(column_value)));
      } else {
        query_result.columns.push_back("col_" + std::to_string(index));
      }
    }
  }

  mg_result* result = nullptr;
  int status = 0;
  while ((status = mg_session_fetch(session.get(), &result)) == 1) {
    const auto* row = mg_result_row(result);
    nlohmann::json row_object = nlohmann::json::object();
    if (!row) {
      query_result.rows.push_back(std::move(row_object));
      continue;
    }

    for (uint32_t index = 0; index < mg_list_size(row); ++index) {
      const auto key =
          index < query_result.columns.size() ? query_result.columns[index]
                                              : "col_" + std::to_string(index);
      row_object[key] = ValueToJson(mg_list_at(row, index));
    }
    query_result.rows.push_back(std::move(row_object));
  }

  if (status != 0) {
    throw std::runtime_error("Failed while fetching query results: " +
                             session.LastError());
  }

  return query_result;
}

std::string EntityQuery(const Node& node) {
  return "MERGE (n:" + node.label +
         " {key: $key}) "
         "SET n.name = $name, "
         "n.qualified_name = $qualified_name, "
         "n.signature = $signature, "
         "n.file_path = $file_path, "
         "n.external = $external";
}

std::string EdgeQuery(const Edge& edge) {
  return "MATCH (from {key: $from_key}), (to {key: $to_key}) "
         "MERGE (from)-[r:" +
         edge.type + "]->(to)";
}

}  // namespace

void MemgraphWriter::ImportGraph(const GraphStore& graph,
                                 const MemgraphOptions& options,
                                 bool clear_first) {
  MgRuntimeGuard runtime_guard;
  SessionHandle session(options);

  if (clear_first) {
    ExecuteWrite(session, "MATCH (n) DETACH DELETE n", nullptr);
  }

  ThrowIfQueryError(mg_session_begin_transaction(session.get(), nullptr), session,
                    "Failed to begin transaction");

  try {
    for (const auto& node : graph.nodes()) {
      auto params = BuildNodeParams(node);
      ExecuteWrite(session, EntityQuery(node), params.get());
    }

    for (const auto& edge : graph.edges()) {
      auto params = BuildEdgeParams(edge);
      ExecuteWrite(session, EdgeQuery(edge), params.get());
    }

    mg_result* commit_result = nullptr;
    ThrowIfQueryError(mg_session_commit_transaction(session.get(), &commit_result),
                      session, "Failed to commit transaction");
  } catch (...) {
    mg_result* rollback_result = nullptr;
    mg_session_rollback_transaction(session.get(), &rollback_result);
    throw;
  }
}

QueryResult MemgraphWriter::ExecuteQuery(const std::string& cypher,
                                         const MemgraphOptions& options) {
  MgRuntimeGuard runtime_guard;
  SessionHandle session(options);
  return ExecuteRead(session, cypher);
}

std::string MemgraphWriter::FormatQueryResult(const QueryResult& result,
                                              QueryOutputFormat format) {
  if (format == QueryOutputFormat::kJson) {
    nlohmann::json payload = {
        {"columns", result.columns},
        {"rows", result.rows},
        {"row_count", result.rows.size()},
    };
    return payload.dump(2);
  }

  std::ostringstream output;
  for (size_t index = 0; index < result.columns.size(); ++index) {
    if (index > 0) {
      output << ',';
    }
    output << EscapeCsv(result.columns[index]);
  }
  output << '\n';

  for (const auto& row : result.rows) {
    for (size_t index = 0; index < result.columns.size(); ++index) {
      if (index > 0) {
        output << ',';
      }
      const auto& value = row.at(result.columns[index]);
      output << EscapeCsv(value.is_string() ? value.get<std::string>() : value.dump());
    }
    output << '\n';
  }

  return output.str();
}

}  // namespace code_graph
