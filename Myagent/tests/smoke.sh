#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT

export PI_MODEL_CMD="python3 $ROOT_DIR/tests/fake_model.py"

OUTPUT="$("$ROOT_DIR/pi_agent" --workspace "$TMP_DIR" "exercise the bash primitive")"

if [[ "$OUTPUT" != "completed smoke test" ]]; then
  echo "unexpected agent output: $OUTPUT" >&2
  exit 1
fi

if [[ ! -f "$TMP_DIR/hello.txt" ]]; then
  echo "expected output file was not created" >&2
  exit 1
fi

if [[ "$(cat "$TMP_DIR/hello.txt")" != "hello world" ]]; then
  echo "file contents are incorrect" >&2
  exit 1
fi

echo "smoke test passed"
