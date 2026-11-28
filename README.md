# Mac MCP Adapter

## Requirements

- macOS.
- Python 3.13.
- Codex CLI.
- A reachable gRPC service address.

## Install

Run from the repository root:

```sh
python3.13 -m venv .venv
source .venv/bin/activate
python -m pip install -r mcp_adapter/requirements.txt
mkdir -p mcp_adapter/generated
python -m grpc_tools.protoc \
  -Imcp_adapter/generated=backend/windows/proto \
  --python_out=. --grpc_python_out=. \
  backend/windows/proto/ai_workload.proto
```

Set the gRPC endpoint address and register the adapter with Codex:

```sh
export LOCAL_AI_GRPC_ADDRESS="HOST:PORT"
export PYTHONPATH="$PWD"
codex mcp add local-ai \
  --env LOCAL_AI_GRPC_ADDRESS="$LOCAL_AI_GRPC_ADDRESS" \
  --env PYTHONPATH="$PWD" \
  -- "$PWD/.venv/bin/python" -m mcp_adapter.server
codex mcp get local-ai
```
