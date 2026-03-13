#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace code_graph {

struct TranslationUnitPlan {
  std::filesystem::path file;
  std::filesystem::path directory;
  std::vector<std::string> arguments;
};

class CompilationDatabase {
 public:
  static CompilationDatabase load(
      const std::filesystem::path& compile_commands_path);

  const std::vector<TranslationUnitPlan>& plans() const { return plans_; }
  bool empty() const { return plans_.empty(); }

 private:
  std::vector<TranslationUnitPlan> plans_;
};

std::vector<TranslationUnitPlan> discover_translation_units(
    const std::filesystem::path& root_directory);

}  // namespace code_graph
