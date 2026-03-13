#include "code_graph/clang_json_compiler.hpp"

#include <unistd.h>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace code_graph {
namespace {

std::string ShellQuote(const std::string& value) {
  std::string quoted = "'";
  for (char ch : value) {
    if (ch == '\'') {
      quoted += "'\"'\"'";
      continue;
    }
    quoted.push_back(ch);
  }
  quoted.push_back('\'');
  return quoted;
}

std::string ReadFileToString(const std::filesystem::path& file_path) {
  std::ifstream input(file_path);
  std::ostringstream buffer;
  buffer << input.rdbuf();
  return buffer.str();
}

std::filesystem::path MakeTemporaryPath(const std::string& suffix) {
  auto temp_template =
      (std::filesystem::temp_directory_path() /
       ("code_graph_XXXXXX" + suffix))
          .string();
  std::vector<char> writable(temp_template.begin(), temp_template.end());
  writable.push_back('\0');

  const auto descriptor = mkstemps(writable.data(), static_cast<int>(suffix.size()));
  if (descriptor == -1) {
    throw std::runtime_error("Unable to create temporary file");
  }
  close(descriptor);
  return std::filesystem::path(writable.data());
}

std::vector<std::string> BuildCompilerArguments(
    const TranslationUnitPlan& unit_plan,
    const std::vector<std::string>& fallback_args) {
  if (unit_plan.arguments.empty()) {
    std::vector<std::string> arguments = fallback_args;
    arguments.push_back("-x");
    arguments.push_back("c++");
    arguments.push_back(unit_plan.file.string());
    return arguments;
  }

  std::vector<std::string> arguments;
  for (std::size_t index = 1; index < unit_plan.arguments.size(); ++index) {
    arguments.push_back(unit_plan.arguments[index]);
  }
  return arguments;
}

}  // namespace

ClangAstJsonCompiler::ClangAstJsonCompiler(std::string clang_binary)
    : clang_binary_(std::move(clang_binary)) {}

nlohmann::json ClangAstJsonCompiler::BuildAst(
    const TranslationUnitPlan& unit_plan,
    const std::vector<std::string>& fallback_args, bool verbose) const {
  auto result = RunCompiler(unit_plan, BuildCompilerArguments(unit_plan, fallback_args),
                            verbose);

  if (!result.stderr_text.empty() && verbose) {
    std::cerr << result.stderr_text << '\n';
  }

  if (result.exit_code != 0) {
    throw std::runtime_error("Clang AST dump failed for " +
                             unit_plan.file.string() + "\n" + result.stderr_text);
  }

  if (result.stdout_text.empty()) {
    throw std::runtime_error("Clang produced empty AST output for " +
                             unit_plan.file.string());
  }

  return nlohmann::json::parse(result.stdout_text);
}

CompilerInvocationResult ClangAstJsonCompiler::RunCompiler(
    const TranslationUnitPlan& unit_plan, const std::vector<std::string>& extra_args,
    bool verbose) const {
  const auto stdout_path = MakeTemporaryPath(".json");
  const auto stderr_path = MakeTemporaryPath(".log");

  std::ostringstream command;
  command << "cd " << ShellQuote(unit_plan.directory.string()) << " && "
          << ShellQuote(clang_binary_);

  for (const auto& argument : extra_args) {
    command << ' ' << ShellQuote(argument);
  }

  command << " -Xclang -ast-dump=json -fsyntax-only"
          << " > " << ShellQuote(stdout_path.string())
          << " 2> " << ShellQuote(stderr_path.string());

  if (verbose) {
    std::cerr << "[code_graph] " << command.str() << '\n';
  }

  const auto exit_code = std::system(command.str().c_str());
  CompilerInvocationResult result;
  result.exit_code = exit_code;
  result.stdout_text = ReadFileToString(stdout_path);
  result.stderr_text = ReadFileToString(stderr_path);

  std::error_code error;
  std::filesystem::remove(stdout_path, error);
  std::filesystem::remove(stderr_path, error);
  return result;
}

}  // namespace code_graph
