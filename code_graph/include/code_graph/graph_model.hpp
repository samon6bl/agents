#pragma once

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace code_graph {

enum class EntityKind {
  kFile,
  kNamespace,
  kType,
  kFunction,
  kField,
};

struct Node {
  std::string key;
  EntityKind kind{};
  std::string label;
  std::string name;
  std::string qualified_name;
  std::string signature;
  std::string file_path;
  bool external = false;
};

struct Edge {
  std::string from;
  std::string to;
  std::string type;
};

class GraphStore {
 public:
  const std::vector<Node>& nodes() const { return ordered_nodes_; }
  const std::vector<Edge>& edges() const { return ordered_edges_; }

  Node& upsert_node(const Node& candidate) {
    auto it = nodes_by_key_.find(candidate.key);
    if (it == nodes_by_key_.end()) {
      ordered_nodes_.push_back(candidate);
      const auto index = ordered_nodes_.size() - 1;
      nodes_by_key_.emplace(candidate.key, index);
      return ordered_nodes_.back();
    }

    auto& current = ordered_nodes_[it->second];
    if (current.label.empty()) {
      current.label = candidate.label;
    }
    if (current.name.empty()) {
      current.name = candidate.name;
    }
    if (current.qualified_name.empty()) {
      current.qualified_name = candidate.qualified_name;
    }
    if (current.signature.empty()) {
      current.signature = candidate.signature;
    }
    if (current.file_path.empty()) {
      current.file_path = candidate.file_path;
    }
    current.external = current.external && candidate.external;
    return current;
  }

  void add_edge(const std::string& from, const std::string& to,
                const std::string& type) {
    const auto fingerprint = from + '\n' + type + '\n' + to;
    if (!edge_fingerprints_.insert(fingerprint).second) {
      return;
    }
    ordered_edges_.push_back(Edge{from, to, type});
  }

  bool contains_node(const std::string& key) const {
    return nodes_by_key_.find(key) != nodes_by_key_.end();
  }

  const Node* find_node(const std::string& key) const {
    auto it = nodes_by_key_.find(key);
    if (it == nodes_by_key_.end()) {
      return nullptr;
    }
    return &ordered_nodes_[it->second];
  }

 private:
  std::vector<Node> ordered_nodes_;
  std::vector<Edge> ordered_edges_;
  std::unordered_map<std::string, std::size_t> nodes_by_key_;
  std::unordered_set<std::string> edge_fingerprints_;
};

}  // namespace code_graph
