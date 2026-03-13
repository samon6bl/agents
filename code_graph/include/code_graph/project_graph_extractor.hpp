#pragma once

#include "code_graph/graph_model.hpp"
#include "code_graph/project_options.hpp"

namespace code_graph {

class ProjectGraphExtractor {
 public:
  explicit ProjectGraphExtractor(ProjectOptions options);

  GraphStore BuildGraph() const;

 private:
  ProjectOptions options_;
};

}  // namespace code_graph
