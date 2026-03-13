#include "code_graph/compilation_database.hpp"

#include <fstream>
#include <sstream>
#include <stdexcept>

#include <nlohmann/json.hpp>

namespace code_graph {
namespace {

std::vector<std::string> SplitCommandLine(const std::string& command_line) {
  std::vector<std::string> tokens;
  std::string current;
  bool in_single_quotes = false;
  bool in_double_quotes = false;
  bool escape_next = false;

  for (char ch : command_line) {
    if (escape_next) {
      current.push_back(ch);
      escape_next = false;
      continue;
    }

    if (ch == '\\' && !in_single_quotes) {
      escape_next = true;
      continue;
    }

    if (ch == '\'' && !in_double_quotes) {
      in_single_quotes = !in_single_quotes;
      continue;
    }

    if (ch == '"' && !in_single_quotes) {
      in_double_quotes = !in_double_quotes;
      continue;
    }

    if (std::isspace(static_cast<unsigned char>(ch)) && !in_single_quotes &&
        !in_double_quotes) {
      if (!current.empty()) {
        tokens.push_back(current);
        current.clear();
      }
      continue;
    }

    current.push_back(ch);
  }

  if (!current.empty()) {
    tokens.push_back(current);
  }

  return tokens;
}

std::filesystem::path NormalizeExistingOrAbsolute(
    const std::filesystem::path& candidate) {
  if (std::filesystem::exists(candidate)) {
    return std::filesystem::weakly_canonical(candidate);
  }
  return std::filesystem::absolute(candidate).lexically_normal();
}

bool IsSourceCandidate(const std::filesystem::path& file_path) {
  const auto extension = file_path.extension().string();
  return extension == ".cpp" || extension == ".cc" || extension == ".cxx" ||
         extension == ".c++" || extension == ".ixx";
}

}  // namespace

CompilationDatabase CompilationDatabase::load(
    const std::filesystem::path& compile_commands_path) {
  CompilationDatabase database;

  std::ifstream input(compile_commands_path);
  if (!input.is_open()) {
    throw std::runtime_error("Unable to open compile_commands.json: " +
                             compile_commands_path.string());
  }

  nlohmann::json payload = nlohmann::json::parse(input);
  if (!payload.is_array()) {
    throw std::runtime_error("compile_commands.json must be a JSON array");
  }

  for (const auto& entry : payload) {
    if (!entry.contains("file") || !entry.contains("directory")) {
      continue;
    }

    TranslationUnitPlan unit_plan;
    unit_plan.directory =
        NormalizeExistingOrAbsolute(entry.at("directory").get<std::string>());

    auto file_path = std::filesystem::path(entry.at("file").get<std::string>());
    if (file_path.is_relative()) {
      file_path = unit_plan.directory / file_path;
    }
    unit_plan.file = NormalizeExistingOrAbsolute(file_path);

    if (entry.contains("arguments") && entry.at("arguments").is_array()) {
      for (const auto& argument : entry.at("arguments")) {
        unit_plan.arguments.push_back(argument.get<std::string>());
      }
    } else if (entry.contains("command")) {
      unit_plan.arguments =
          SplitCommandLine(entry.at("command").get<std::string>());
    }

    if (!unit_plan.arguments.empty()) {
      database.plans_.push_back(std::move(unit_plan));
    }
  }

  return database;
}

std::vector<TranslationUnitPlan> discover_translation_units(
    const std::filesystem::path& root_directory) {
  std::vector<TranslationUnitPlan> source_units;
  std::vector<TranslationUnitPlan> header_units;
  const auto normalized_root = NormalizeExistingOrAbsolute(root_directory);

  for (const auto& entry : std::filesystem::recursive_directory_iterator(
           normalized_root, std::filesystem::directory_options::skip_permission_denied)) {
    if (!entry.is_regular_file()) {
      continue;
    }

    const auto path = entry.path();
    const auto extension = path.extension().string();

    TranslationUnitPlan unit_plan;
    unit_plan.file = NormalizeExistingOrAbsolute(path);
    unit_plan.directory = unit_plan.file.parent_path();

    if (IsSourceCandidate(path)) {
      source_units.push_back(std::move(unit_plan));
      continue;
    }

    if (extension == ".h" || extension == ".hh" || extension == ".hpp" ||
        extension == ".hxx") {
      header_units.push_back(std::move(unit_plan));
    }
  }

  if (!source_units.empty()) {
    return source_units;
  }
  return header_units;
}

}  // namespace code_graph
