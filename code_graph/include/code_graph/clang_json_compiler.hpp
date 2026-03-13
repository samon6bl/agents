#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "code_graph/compilation_database.hpp"

namespace code_graph {

struct CompilerInvocationResult {
  int exit_code = 0;
  std::string stdout_text;
  std::string stderr_text;
};

class ClangAstJsonCompiler {
 public:
  explicit ClangAstJsonCompiler(std::string clang_binary);

  nlohmann::json BuildAst(const TranslationUnitPlan& unit_plan,
                         const std::vector<std::string>& fallback_args,
                         bool verbose) const;

 private:
  CompilerInvocationResult RunCompiler(const TranslationUnitPlan& unit_plan,
                                       const std::vector<std::string>& extra_args,
                                       bool verbose) const;

  std::string clang_binary_;
};

}  // namespace code_graph
