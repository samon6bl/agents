#include "code_graph/project_graph_extractor.hpp"

#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <array>
#include <unordered_map>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "code_graph/clang_json_compiler.hpp"
#include "code_graph/compilation_database.hpp"

namespace code_graph {
namespace {

using json = nlohmann::json;
namespace fs = std::filesystem;

struct TraversalContext {
  std::vector<std::string> namespaces;
  std::vector<std::string> types;
  std::optional<std::string> current_function_key;
  fs::path current_file;
};

struct PendingCall {
  std::string caller_key;
  std::string referenced_decl_id;
  std::string fallback_name;
  std::string fallback_signature;
  std::string fallback_owner;
};

std::string JoinScope(const std::vector<std::string>& parts) {
  std::string joined;
  for (std::size_t index = 0; index < parts.size(); ++index) {
    if (parts[index].empty()) {
      continue;
    }
    if (!joined.empty()) {
      joined += "::";
    }
    joined += parts[index];
  }
  return joined;
}

std::string BuildQualifiedName(const std::vector<std::string>& namespaces,
                               const std::vector<std::string>& types,
                               const std::string& name) {
  std::vector<std::string> all_parts;
  all_parts.insert(all_parts.end(), namespaces.begin(), namespaces.end());
  all_parts.insert(all_parts.end(), types.begin(), types.end());
  if (!name.empty()) {
    all_parts.push_back(name);
  }
  return JoinScope(all_parts);
}

std::string CurrentTypeQualifiedName(const TraversalContext& context) {
  return BuildQualifiedName(context.namespaces, {}, JoinScope(context.types));
}

std::string MakeKey(const std::string& prefix, const std::string& value) {
  return prefix + "::" + value;
}

std::optional<std::string> GetString(const json& node, std::initializer_list<const char*> path) {
  const json* cursor = &node;
  for (const char* key : path) {
    if (!cursor->is_object() || !cursor->contains(key)) {
      return std::nullopt;
    }
    cursor = &cursor->at(key);
  }
  if (!cursor->is_string()) {
    return std::nullopt;
  }
  return cursor->get<std::string>();
}

std::optional<fs::path> ExtractFilePath(const json& node) {
  const std::array<std::initializer_list<const char*>, 5> candidates = {
      std::initializer_list<const char*>{"loc", "file"},
      std::initializer_list<const char*>{"loc", "spellingLoc", "file"},
      std::initializer_list<const char*>{"range", "begin", "spellingLoc", "file"},
      std::initializer_list<const char*>{"range", "begin", "expansionLoc", "file"},
      std::initializer_list<const char*>{"range", "begin", "file"},
  };

  for (const auto& candidate : candidates) {
    if (auto value = GetString(node, candidate)) {
      return fs::path(*value);
    }
  }
  return std::nullopt;
}

std::string ExtractSignature(const json& node) {
  if (auto signature = GetString(node, {"type", "qualType"})) {
    return *signature;
  }
  return {};
}

bool IsImplicit(const json& node) {
  return node.value("isImplicit", false);
}

bool IsInsideRoot(const fs::path& path, const fs::path& root) {
  const auto normalized_path = fs::absolute(path).lexically_normal().string();
  const auto normalized_root = fs::absolute(root).lexically_normal().string();
  return normalized_path == normalized_root ||
         normalized_path.rfind(normalized_root + "/", 0) == 0;
}

std::string LabelForKind(EntityKind kind) {
  switch (kind) {
    case EntityKind::kFile:
      return "File";
    case EntityKind::kNamespace:
      return "Namespace";
    case EntityKind::kType:
      return "Type";
    case EntityKind::kFunction:
      return "Function";
    case EntityKind::kField:
      return "Field";
  }
  return "CodeEntity";
}

std::string BaseTypeName(const json& base_entry) {
  if (auto value = GetString(base_entry, {"type", "desugaredQualType"})) {
    return *value;
  }
  if (auto value = GetString(base_entry, {"type", "qualType"})) {
    return *value;
  }
  return {};
}

std::optional<json> FindNodeByKind(const json& node, const std::string& kind) {
  if (node.value("kind", "") == kind) {
    return node;
  }
  if (!node.contains("inner") || !node.at("inner").is_array()) {
    return std::nullopt;
  }
  for (const auto& child : node.at("inner")) {
    if (auto found = FindNodeByKind(child, kind)) {
      return found;
    }
  }
  return std::nullopt;
}

class GraphAssembler {
 public:
  explicit GraphAssembler(fs::path root) : source_root_(std::move(root)) {}

  void Traverse(const json& node, TraversalContext context) {
    if (auto explicit_file = ExtractFilePath(node)) {
      context.current_file = fs::absolute(*explicit_file).lexically_normal();
    }

    const auto kind = node.value("kind", "");
    if (kind.empty()) {
      TraverseChildren(node, context);
      return;
    }

    if (!context.current_file.empty() && !IsInsideRoot(context.current_file, source_root_)) {
      TraverseChildren(node, context);
      return;
    }

    if (kind == "NamespaceDecl") {
      HandleNamespace(node, context);
      return;
    }

    if (kind == "CXXRecordDecl") {
      HandleRecord(node, context);
      return;
    }

    if (kind == "FunctionDecl" || kind == "CXXMethodDecl" || kind == "ConstructorDecl" ||
        kind == "DestructorDecl" || kind == "ConversionFunctionDecl") {
      HandleFunction(node, context);
      return;
    }

    if (kind == "FieldDecl") {
      HandleField(node, context);
      return;
    }

    if (kind == "CallExpr" || kind == "CXXMemberCallExpr") {
      HandleCall(node, context);
    }

    TraverseChildren(node, context);
  }

  void ResolvePendingCalls() {
    for (const auto& call : pending_calls_) {
      std::string callee_key;
      auto it = declaration_id_to_key_.find(call.referenced_decl_id);
      if (it != declaration_id_to_key_.end()) {
        callee_key = it->second;
      } else {
        const auto qualified_name =
            call.fallback_owner.empty() ? call.fallback_name
                                        : call.fallback_owner + "::" + call.fallback_name;
        callee_key =
            MakeKey("external_function", qualified_name + "|" + call.fallback_signature);
        graph_.upsert_node(Node{
            .key = callee_key,
            .kind = EntityKind::kFunction,
            .label = LabelForKind(EntityKind::kFunction),
            .name = call.fallback_name,
            .qualified_name = qualified_name,
            .signature = call.fallback_signature,
            .external = true,
        });
      }

      if (!callee_key.empty()) {
        graph_.add_edge(call.caller_key, callee_key, "CALLS");
      }
    }
  }

  GraphStore&& Finish() { return std::move(graph_); }

 private:
  void TraverseChildren(const json& node, const TraversalContext& context) {
    if (!node.contains("inner") || !node.at("inner").is_array()) {
      return;
    }
    for (const auto& child : node.at("inner")) {
      Traverse(child, context);
    }
  }

  std::string EnsureFileNode(const fs::path& file_path) {
    const auto normalized = fs::absolute(file_path).lexically_normal().string();
    const auto key = MakeKey("file", normalized);
    graph_.upsert_node(Node{
        .key = key,
        .kind = EntityKind::kFile,
        .label = LabelForKind(EntityKind::kFile),
        .name = fs::path(normalized).filename().string(),
        .qualified_name = normalized,
        .file_path = normalized,
    });
    return key;
  }

  std::string EnsureNamespaceNode(const std::string& qualified_name,
                                  const fs::path& file_path) {
    const auto key = MakeKey("namespace", qualified_name);
    const auto separator = qualified_name.rfind("::");
    const auto short_name =
        separator == std::string::npos ? qualified_name : qualified_name.substr(separator + 2);
    graph_.upsert_node(Node{
        .key = key,
        .kind = EntityKind::kNamespace,
        .label = LabelForKind(EntityKind::kNamespace),
        .name = short_name,
        .qualified_name = qualified_name,
        .file_path = file_path.string(),
    });
    graph_.add_edge(EnsureFileNode(file_path), key, "CONTAINS");
    return key;
  }

  void HandleNamespace(const json& node, TraversalContext context) {
    if (IsImplicit(node)) {
      TraverseChildren(node, context);
      return;
    }

    const auto name = node.value("name", "");
    if (name.empty()) {
      TraverseChildren(node, context);
      return;
    }

    context.namespaces.push_back(name);
    const auto qualified_name = JoinScope(context.namespaces);
    const auto namespace_key = EnsureNamespaceNode(qualified_name, context.current_file);
    if (context.namespaces.size() > 1) {
      auto parent_parts = context.namespaces;
      parent_parts.pop_back();
      graph_.add_edge(MakeKey("namespace", JoinScope(parent_parts)), namespace_key, "CONTAINS");
    }
    TraverseChildren(node, context);
  }

  void HandleRecord(const json& node, TraversalContext context) {
    if (IsImplicit(node) || !node.value("completeDefinition", false)) {
      TraverseChildren(node, context);
      return;
    }

    const auto name = node.value("name", "");
    if (name.empty()) {
      TraverseChildren(node, context);
      return;
    }

    const auto qualified_name = BuildQualifiedName(context.namespaces, context.types, name);
    const auto key = MakeKey("type", qualified_name);
    graph_.upsert_node(Node{
        .key = key,
        .kind = EntityKind::kType,
        .label = LabelForKind(EntityKind::kType),
        .name = name,
        .qualified_name = qualified_name,
        .file_path = context.current_file.string(),
    });

    if (auto declaration_id = GetString(node, {"id"})) {
      declaration_id_to_key_[*declaration_id] = key;
    }

    graph_.add_edge(EnsureFileNode(context.current_file), key, "CONTAINS");
    if (!context.namespaces.empty()) {
      graph_.add_edge(MakeKey("namespace", JoinScope(context.namespaces)), key, "CONTAINS");
    }
    if (!context.types.empty()) {
      graph_.add_edge(MakeKey("type", CurrentTypeQualifiedName(context)), key, "CONTAINS");
    }

    if (node.contains("bases") && node.at("bases").is_array()) {
      for (const auto& base : node.at("bases")) {
        const auto base_name = BaseTypeName(base);
        if (base_name.empty()) {
          continue;
        }
        const auto base_key = MakeKey("type", base_name);
        graph_.upsert_node(Node{
            .key = base_key,
            .kind = EntityKind::kType,
            .label = LabelForKind(EntityKind::kType),
            .name = base_name.substr(base_name.rfind("::") + 2),
            .qualified_name = base_name,
            .external = !graph_.contains_node(base_key),
        });
        graph_.add_edge(key, base_key, "INHERITS");
      }
    }

    context.types.push_back(name);
    TraverseChildren(node, context);
  }

  void HandleFunction(const json& node, TraversalContext context) {
    if (IsImplicit(node)) {
      TraverseChildren(node, context);
      return;
    }

    const auto name = node.value("name", "");
    if (name.empty()) {
      TraverseChildren(node, context);
      return;
    }

    const auto signature = ExtractSignature(node);
    const auto qualified_name = BuildQualifiedName(context.namespaces, context.types, name);
    const auto key = MakeKey("function", qualified_name + "|" + signature);
    graph_.upsert_node(Node{
        .key = key,
        .kind = EntityKind::kFunction,
        .label = LabelForKind(EntityKind::kFunction),
        .name = name,
        .qualified_name = qualified_name,
        .signature = signature,
        .file_path = context.current_file.string(),
    });

    if (auto declaration_id = GetString(node, {"id"})) {
      declaration_id_to_key_[*declaration_id] = key;
    }

    graph_.add_edge(EnsureFileNode(context.current_file), key, "CONTAINS");
    if (!context.namespaces.empty()) {
      graph_.add_edge(MakeKey("namespace", JoinScope(context.namespaces)), key, "CONTAINS");
    }
    if (!context.types.empty()) {
      graph_.add_edge(MakeKey("type", CurrentTypeQualifiedName(context)), key, "DECLARES");
    }

    context.current_function_key = key;
    TraverseChildren(node, context);
  }

  void HandleField(const json& node, const TraversalContext& context) {
    if (context.types.empty() || IsImplicit(node)) {
      return;
    }

    const auto name = node.value("name", "");
    if (name.empty()) {
      return;
    }

    const auto qualified_name = BuildQualifiedName(context.namespaces, context.types, name);
    const auto key = MakeKey("field", qualified_name);
    graph_.upsert_node(Node{
        .key = key,
        .kind = EntityKind::kField,
        .label = LabelForKind(EntityKind::kField),
        .name = name,
        .qualified_name = qualified_name,
        .signature = ExtractSignature(node),
        .file_path = context.current_file.string(),
    });
    graph_.add_edge(EnsureFileNode(context.current_file), key, "CONTAINS");
    graph_.add_edge(MakeKey("type", CurrentTypeQualifiedName(context)), key, "HAS_FIELD");
  }

  void HandleCall(const json& node, const TraversalContext& context) {
    if (!context.current_function_key.has_value()) {
      return;
    }

    PendingCall pending_call;
    pending_call.caller_key = *context.current_function_key;

    if (node.value("kind", "") == "CallExpr") {
      auto decl_ref = FindNodeByKind(node, "DeclRefExpr");
      if (!decl_ref.has_value()) {
        return;
      }
      pending_call.referenced_decl_id =
          GetString(*decl_ref, {"referencedDecl", "id"}).value_or("");
      pending_call.fallback_name =
          GetString(*decl_ref, {"referencedDecl", "name"}).value_or("");
      pending_call.fallback_signature =
          GetString(*decl_ref, {"referencedDecl", "type", "qualType"}).value_or("");
    } else {
      auto member_expr = FindNodeByKind(node, "MemberExpr");
      if (!member_expr.has_value()) {
        return;
      }
      pending_call.referenced_decl_id =
          member_expr->value("referencedMemberDecl", "");
      pending_call.fallback_name = member_expr->value("name", "");
      if (auto receiver = FindNodeByKind(*member_expr, "DeclRefExpr")) {
        pending_call.fallback_owner =
            GetString(*receiver, {"type", "desugaredQualType"})
                .value_or(GetString(*receiver, {"type", "qualType"}).value_or(""));
      }
    }

    if (pending_call.referenced_decl_id.empty() && pending_call.fallback_name.empty()) {
      return;
    }
    pending_calls_.push_back(std::move(pending_call));
  }

  fs::path source_root_;
  GraphStore graph_;
  std::unordered_map<std::string, std::string> declaration_id_to_key_;
  std::vector<PendingCall> pending_calls_;
};

}  // namespace

ProjectGraphExtractor::ProjectGraphExtractor(ProjectOptions options)
    : options_(std::move(options)) {}

GraphStore ProjectGraphExtractor::BuildGraph() const {
  const auto normalized_root =
      fs::absolute(options_.source_root).lexically_normal();
  std::vector<TranslationUnitPlan> units;

  if (!options_.compile_commands_path.empty()) {
    auto database = CompilationDatabase::load(options_.compile_commands_path);
    units = database.plans();
  } else {
    units = discover_translation_units(normalized_root);
  }

  if (units.empty()) {
    throw std::runtime_error("No translation units found under " +
                             normalized_root.string());
  }

  GraphAssembler assembler(normalized_root);
  ClangAstJsonCompiler compiler(options_.clang_binary);

  for (const auto& unit : units) {
    const auto ast =
        compiler.BuildAst(unit, options_.fallback_compile_args, options_.verbose);
    TraversalContext context;
    context.current_file = unit.file;
    assembler.Traverse(ast, context);
  }

  assembler.ResolvePendingCalls();
  return assembler.Finish();
}

}  // namespace code_graph
