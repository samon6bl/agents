#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>
#include <sys/wait.h>

namespace fs = std::filesystem;

namespace {

struct Message {
  std::string role;
  std::string content;
};

struct ToolCall {
  std::string name;
  std::string command;
};

struct ParsedResponse {
  bool is_final = false;
  std::string final_text;
  std::optional<ToolCall> tool_call;
};

std::string trim(std::string value) {
  auto not_space = [](unsigned char ch) { return !std::isspace(ch); };
  value.erase(value.begin(),
              std::find_if(value.begin(), value.end(), not_space));
  value.erase(std::find_if(value.rbegin(), value.rend(), not_space).base(),
              value.end());
  return value;
}

std::string shell_quote(const std::string& value) {
  std::string quoted = "'";
  for (char ch : value) {
    if (ch == '\'') {
      quoted += "'\"'\"'";
    } else {
      quoted += ch;
    }
  }
  quoted += "'";
  return quoted;
}

std::string read_text_file(const fs::path& path) {
  std::ifstream input(path, std::ios::binary);
  if (!input) {
    throw std::runtime_error("failed to open file: " + path.string());
  }
  std::ostringstream buffer;
  buffer << input.rdbuf();
  return buffer.str();
}

void write_text_file(const fs::path& path, const std::string& content) {
  std::ofstream output(path, std::ios::binary | std::ios::trunc);
  if (!output) {
    throw std::runtime_error("failed to open file for writing: " +
                             path.string());
  }
  output << content;
}

fs::path make_temp_file(const std::string& prefix, const std::string& suffix) {
  std::random_device rd;
  std::mt19937_64 gen(rd());
  std::uniform_int_distribution<unsigned long long> dist;

  for (int attempt = 0; attempt < 16; ++attempt) {
    const auto token = std::to_string(dist(gen));
    fs::path candidate =
        fs::temp_directory_path() / (prefix + token + suffix);
    if (!fs::exists(candidate)) {
      return candidate;
    }
  }

  throw std::runtime_error("failed to allocate a temporary file path");
}

int normalize_exit_code(int status) {
#ifdef WIFEXITED
  if (WIFEXITED(status)) {
    return WEXITSTATUS(status);
  }
  if (WIFSIGNALED(status)) {
    return 128 + WTERMSIG(status);
  }
#endif
  return status;
}

std::optional<std::string> extract_tag(const std::string& body,
                                       const std::string& tag_name) {
  const std::string open = "<" + tag_name + ">";
  const std::string close = "</" + tag_name + ">";
  const std::size_t start = body.find(open);
  if (start == std::string::npos) {
    return std::nullopt;
  }
  const std::size_t end = body.find(close, start + open.size());
  if (end == std::string::npos) {
    return std::nullopt;
  }
  return body.substr(start + open.size(), end - (start + open.size()));
}

std::string tool_response_block(const std::string& payload) {
  std::ostringstream out;
  out << "<tool_result>\n" << payload << "\n</tool_result>\n";
  return out.str();
}

class Workspace {
 public:
  explicit Workspace(fs::path root)
      : root_(fs::weakly_canonical(std::move(root))) {}

  const fs::path& root() const { return root_; }

 private:
  fs::path root_;
};

class Tool {
 public:
  virtual ~Tool() = default;
  virtual std::string name() const = 0;
  virtual std::string invoke(const ToolCall& call, const Workspace& workspace) = 0;
};

class BashTool : public Tool {
 public:
  std::string name() const override { return "bash"; }

  std::string invoke(const ToolCall& call, const Workspace& workspace) override {
    const fs::path output_path = make_temp_file("pi-bash-", ".log");
    const std::string command =
        "cd " + shell_quote(workspace.root().string()) + " && bash -lc " +
        shell_quote(call.command) + " > " + shell_quote(output_path.string()) +
        " 2>&1";
    const int status = normalize_exit_code(std::system(command.c_str()));
    std::string output;
    if (fs::exists(output_path)) {
      output = read_text_file(output_path);
      fs::remove(output_path);
    }
    std::ostringstream out;
    out << "EXIT_CODE " << status << "\n";
    out << output;
    return out.str();
  }
};

class ToolRegistry {
 public:
  ToolRegistry() { tools_.push_back(std::make_unique<BashTool>()); }

  Tool& require(const std::string& name) {
    for (const auto& tool : tools_) {
      if (tool->name() == name) {
        return *tool;
      }
    }
    throw std::runtime_error("unknown tool: " + name);
  }

 private:
  std::vector<std::unique_ptr<Tool>> tools_;
};

class ModelAdapter {
 public:
  explicit ModelAdapter(std::string command) : command_(std::move(command)) {}

  std::string call(const std::string& prompt, const Workspace& workspace) const {
    if (command_.empty()) {
      throw std::runtime_error(
          "PI_MODEL_CMD is not set. Example: export PI_MODEL_CMD='python3 tests/fake_model.py'");
    }

    const fs::path prompt_path = make_temp_file("pi-prompt-", ".txt");
    const fs::path out_path = make_temp_file("pi-model-out-", ".txt");
    const fs::path err_path = make_temp_file("pi-model-err-", ".txt");

    write_text_file(prompt_path, prompt);
    ::setenv("PI_WORKSPACE", workspace.root().c_str(), 1);

    const std::string system_command =
        "cd " + shell_quote(workspace.root().string()) +
        " && bash -lc \"$PI_MODEL_CMD\" < " + shell_quote(prompt_path.string()) +
        " > " + shell_quote(out_path.string()) + " 2> " +
        shell_quote(err_path.string());

    const int status = normalize_exit_code(std::system(system_command.c_str()));
    std::string stdout_text = fs::exists(out_path) ? read_text_file(out_path) : "";
    std::string stderr_text = fs::exists(err_path) ? read_text_file(err_path) : "";

    fs::remove(prompt_path);
    fs::remove(out_path);
    fs::remove(err_path);

    if (status != 0) {
      throw std::runtime_error("model command failed: " + trim(stderr_text));
    }
    return trim(stdout_text);
  }

 private:
  std::string command_;
};

ParsedResponse parse_model_response(const std::string& response) {
  ParsedResponse parsed;

  if (auto final = extract_tag(response, "final")) {
    parsed.is_final = true;
    parsed.final_text = trim(*final);
    return parsed;
  }

  const std::string open = "<tool name=\"";
  const std::size_t start = response.find(open);
  if (start == std::string::npos) {
    throw std::runtime_error("model response must contain <tool ...> or <final>");
  }
  const std::size_t name_end = response.find("\">", start + open.size());
  const std::size_t close_start = response.rfind("</tool>");
  if (name_end == std::string::npos || close_start == std::string::npos ||
      close_start <= name_end + 2) {
    throw std::runtime_error("malformed <tool> block");
  }

  ToolCall call;
  call.name = response.substr(start + open.size(), name_end - (start + open.size()));
  const std::string body = response.substr(name_end + 2, close_start - (name_end + 2));

  if (auto command = extract_tag(body, "command")) {
    call.command = *command;
  }
  if (call.name != "bash") {
    throw std::runtime_error("only the bash tool is supported");
  }
  if (call.command.empty()) {
    throw std::runtime_error("bash tool requires a <command> block");
  }

  parsed.tool_call = call;
  return parsed;
}

std::string build_prompt(const std::vector<Message>& transcript,
                         const Workspace& workspace,
                         int step,
                         int max_steps) {
  std::ostringstream prompt;
  prompt
      << "You are Pi, a minimal coding agent.\n"
      << "Use only one primitive: bash.\n"
      << "Prefer execution over narration.\n"
      << "Rules:\n"
      << "- Return exactly one block.\n"
      << "- For tool use, return:\n"
      << "  <tool name=\"bash\"><command>...</command></tool>\n"
      << "- All file work must happen through shell commands.\n"
      << "- Commands run inside the workspace.\n"
      << "- If the task is complete, return <final>short answer</final>.\n"
      << "- Do not emit JSON or markdown fences.\n\n"
      << "Workspace: " << workspace.root().string() << "\n"
      << "Step: " << step << "/" << max_steps << "\n\n"
      << "Transcript:\n";

  for (const auto& message : transcript) {
    prompt << "[" << message.role << "]\n" << message.content << "\n\n";
  }

  prompt << "Respond with one block only.\n";
  return prompt.str();
}

struct AgentOptions {
  fs::path workspace = fs::current_path();
  int max_steps = 12;
  std::string task;
};

AgentOptions parse_args(int argc, char** argv) {
  AgentOptions options;
  std::vector<std::string> task_parts;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--workspace") {
      if (i + 1 >= argc) {
        throw std::runtime_error("--workspace requires a path");
      }
      options.workspace = argv[++i];
      continue;
    }
    if (arg == "--max-steps") {
      if (i + 1 >= argc) {
        throw std::runtime_error("--max-steps requires a number");
      }
      options.max_steps = std::stoi(argv[++i]);
      continue;
    }
    task_parts.push_back(arg);
  }

  std::ostringstream task_stream;
  for (std::size_t i = 0; i < task_parts.size(); ++i) {
    if (i > 0) {
      task_stream << ' ';
    }
    task_stream << task_parts[i];
  }
  options.task = trim(task_stream.str());
  if (options.task.empty()) {
    throw std::runtime_error(
        "usage: pi_agent [--workspace PATH] [--max-steps N] \"task\"");
  }
  return options;
}

int run_agent(const AgentOptions& options) {
  Workspace workspace(options.workspace);
  ToolRegistry registry;
  ModelAdapter model(std::getenv("PI_MODEL_CMD") ? std::getenv("PI_MODEL_CMD") : "");

  std::vector<Message> transcript;
  transcript.push_back({"user", options.task});

  for (int step = 1; step <= options.max_steps; ++step) {
    const std::string prompt =
        build_prompt(transcript, workspace, step, options.max_steps);
    const std::string response = model.call(prompt, workspace);
    std::cerr << "step " << step << " model: " << response << "\n";
    transcript.push_back({"assistant", response});

    ParsedResponse parsed = parse_model_response(response);
    if (parsed.is_final) {
      std::cout << parsed.final_text << "\n";
      return 0;
    }

    const ToolCall& tool_call = *parsed.tool_call;
    std::string tool_result;
    try {
      tool_result = registry.require(tool_call.name).invoke(tool_call, workspace);
    } catch (const std::exception& error) {
      tool_result = std::string("ERROR ") + error.what();
    }
    std::cerr << "step " << step << " tool[" << tool_call.name << "]: "
              << trim(tool_result) << "\n";
    transcript.push_back({"tool", tool_response_block(tool_result)});
  }

  std::cout << "Stopped after reaching the max step limit.\n";
  return 2;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    return run_agent(parse_args(argc, argv));
  } catch (const std::exception& error) {
    std::cerr << "error: " << error.what() << "\n";
    return 1;
  }
}
