# Pi Agent C++ MVP

This is a minimal coding-agent MVP built around one primitive:

- `bash`

The design follows the Pi philosophy:

- primitives, not feature piles
- a very small system prompt
- no built-in MCP or framework plumbing
- extensibility through external CLI commands

## Build

```bash
make
```

## Run

The agent delegates model inference to an external command exposed through `PI_MODEL_CMD`.

```bash
export PI_MODEL_CMD="python3 tests/fake_model.py"
./pi_agent --workspace /tmp/pi-demo "Create a file and verify it"
```

Any real model backend can be wrapped the same way as long as it:

- reads the prompt from `stdin`
- writes exactly one block to `stdout`

Supported response formats:

```xml
<tool name="bash"><command>ls -la</command></tool>
```

```xml
<final>done</final>
```

## Notes

- `bash` runs inside the workspace directory
- all file operations must be expressed as shell commands
- the MVP is intentionally narrow: the agent loop, tool execution, and model adapter are all in one C++ source file

## Test

```bash
make test
```
