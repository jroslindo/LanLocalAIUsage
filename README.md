# Windows C++ gRPC Backend

The Windows backend lives in `backend/windows`. It receives gRPC tasks, manages conversation sessions and a bounded task queue, and sends inference requests to Ollama. The MCP adapter is maintained separately on the Mac side.

## Requirements

- Windows 10/11 x64.
- Visual Studio Build Tools with the MSVC C++ compiler and a Windows SDK. The project builds as C++20.
- Bazelisk available as `bazel` on `PATH`. The checked-in `backend/windows/.bazelversion` selects Bazel 9.3.3.
- Git for Windows. Set `BAZEL_SH` to Git Bash if Bazel needs it for external build rules.
- Ollama for Windows, running locally.
- Internet access for Bazel to download dependencies on the first build.

## Install

Clone the backend branch and enter its Bazel workspace:

```powershell
git clone --branch grpc-backend-windows https://github.com/jroslindo/LanLocalAIUsage.git
Set-Location LanLocalAIUsage\backend\windows
```

Pull the default model into Ollama:

```powershell
ollama pull qwen2.5-coder:7b
```

Ensure the Ollama service is running before submitting inference tasks. The backend uses `http://127.0.0.1:11434` by default.

If Bazel does not detect the installed compiler or Git Bash automatically, set these for the current PowerShell window and adjust the paths for your installation:

```powershell
$env:BAZEL_VC = 'C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC'
$env:BAZEL_SH = 'C:\Program Files\Git\usr\bin\bash.exe'
```

## Build

Run the following commands from `backend/windows`. Use a short, writable Bazel output base. `C:/b` was used for the Windows gRPC build to avoid a path-length failure in a dependency; choose another short writable path if needed.

```powershell
bazel --output_base=C:/b build //:grpc_server
```

Run the task-manager unit tests with:

```powershell
bazel --output_base=C:/b test //:task_manager_test
```

## Run locally

Start the gRPC server on loopback with the default model:

```powershell
bazel --output_base=C:/b run //:grpc_server -- 127.0.0.1:50051 qwen2.5-coder:7b
```

The arguments after `--` are `[listen_address] [model]`. Press `Ctrl+C` to stop the server. The simpler interactive Ollama client is available as `//:backend`.

## Connect from a Mac on the LAN

To accept connections from another device, start the server on all Windows interfaces:

```powershell
bazel --output_base=C:/b run //:grpc_server -- 0.0.0.0:50051 qwen2.5-coder:7b
```

Find the Windows LAN IPv4 address with `ipconfig`. On the Mac, connect to `<WINDOWS_LAN_IP>:50051`. Allow inbound TCP port `50051` through Windows Firewall only on the trusted private network. This gRPC endpoint currently uses plaintext and has no authentication; do not expose it to the public internet or forward the port through a router. Keep Ollama bound to loopback.

## Test with Postman

Create a gRPC request to `localhost:50051` (or the Windows LAN address from the Mac), turn TLS off, and import `backend/windows/proto/ai_workload.proto` as the service definition. Invoke the methods in this order:

1. `CreateSession` returns a `session_id`.
2. `SubmitTask` with that ID and a prompt returns a `task_id`.
3. Poll `GetTaskStatus`, then call `GetTaskResult` when complete.
4. Call `CloseSession` when finished.

Use the same backend `session_id` across tasks to carry conversation history. The backend keeps up to 10 successful turns per session in memory; closing the session or restarting the server clears them. Tasks run on one worker, and the default pending queue capacity is 16.

## Mac MCP Adapter

### Requirements

- macOS with Python 3.13.
- Codex CLI.
- A running Windows gRPC backend reachable on the trusted private LAN.

### Install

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

Set `LOCAL_AI_GRPC_ADDRESS` to the Windows LAN address and port, then register the adapter:

```sh
export LOCAL_AI_GRPC_ADDRESS="WINDOWS_LAN_IP:50051"
export PYTHONPATH="$PWD"
codex mcp add local-ai \
  --env LOCAL_AI_GRPC_ADDRESS="$LOCAL_AI_GRPC_ADDRESS" \
  --env PYTHONPATH="$PWD" \
  -- "$PWD/.venv/bin/python" -m mcp_adapter.server
```
