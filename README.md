# LanLocalAIUsage

LanLocalAIUsage is a small learning and portfolio experiment about delegating selected AI coding tasks across two computers. The goal is to keep Codex as the coding agent on a MacBook while making use of local AI compute available on a Windows desktop.

Codex remains the orchestrator: it decides what to delegate, calls tools exposed through MCP, reviews the returned work, and integrates it. The Mac-side MCP adapter forwards those tool calls to a Windows gRPC backend, where sessions, task scheduling, and Ollama requests are handled.

## Architecture

```mermaid
flowchart LR
  subgraph MacBook
    Codex["Codex<br/>MCP host and orchestrator"]
    MCP["Python MCP adapter<br/>stdio server"]
    Codex -->|"MCP tool calls over stdio"| MCP
    MCP -->|"Tool results"| Codex
  end

  subgraph Windows["Windows desktop"]
    GRPC["C++20 gRPC service<br/>port 50051"]
    Managers["Session manager and task manager<br/>one worker; bounded FIFO queue"]
    Provider["Ollama provider"]
    Ollama["Ollama API<br/>localhost:11434"]
    Model["Local model<br/>qwen2.5-coder:7b"]
    GRPC --> Managers
    Managers --> Provider
    Provider -->|"HTTP /api/chat"| Ollama
    Ollama --> Model
    Model -. "generated response" .-> Ollama
    Ollama -. "inference result" .-> Provider
    Provider -. "task output and state" .-> Managers
  end

  MCP -->|"gRPC over the private LAN"| GRPC
  GRPC -. "RPC responses" .-> MCP
```

The Windows backend and Mac MCP adapter are implemented in their respective branches. Together they provide the components for the delegation flow shown above.

## What each part does

| Part | Where | Responsibility |
|---|---|---|
| Codex | MacBook | Stays in the coding workflow, chooses when to delegate, invokes MCP tools, and reviews returned results. |
| MCP adapter | MacBook | Python stdio server that exposes session and task operations as MCP tools, then forwards them to gRPC. It does not own scheduling or conversation history. |
| gRPC backend | Windows desktop | C++20 service that validates requests and exposes session and task operations over the shared Protocol Buffers contract. Built with Bazel. |
| Session manager | Windows desktop | Keeps conversation history for each backend session in memory. Reusing a session ID carries context across tasks. Up to 10 successful turns are retained; closing the session or restarting the server clears the history. |
| Task manager | Windows desktop | Accepts work into a FIFO queue, assigns task IDs, and reports queued, running, succeeded, failed, or cancelled status. The current implementation has one worker and a pending queue capacity of 16. |
| Ollama provider and Ollama | Windows desktop | The provider sends the current prompt and retained conversation history to Ollama's local HTTP chat API. Ollama loads and runs the selected model; GPU allocation and inference are handled by Ollama. |

The MCP adapter exposes tools corresponding to the backend operations: CreateSession, SubmitTask, GetTaskStatus, GetTaskResult, and CloseSession.

## Request flow

1. Codex creates a backend session through an MCP tool.
2. Codex submits a prompt using that session ID. The adapter forwards the request to the Windows gRPC service.
3. The backend queues the task and returns a task ID.
4. Its worker sends the prompt plus retained session history to Ollama.
5. Codex polls task status and retrieves the result through MCP.
6. Follow-up tasks can reuse the same session ID. Codex closes the session when finished.

## Current status

- The Windows C++20 gRPC backend builds with Bazel 9.3.3. Its gRPC API and conversation history were tested with Postman.
- The Mac has connected to the Windows gRPC server and exercised session creation, task submission, result polling, and session closing.
- The Mac MCP adapter is published in the Mac branch. Its repository includes a direct gRPC smoke script with an optional session-history check.

## Project branches

| Side | Branch | Branch README |
|---|---|---|
| Windows backend | [grpc-backend-windows](https://github.com/jroslindo/LanLocalAIUsage/tree/grpc-backend-windows) | [Setup and usage](https://github.com/jroslindo/LanLocalAIUsage/blob/grpc-backend-windows/README.md) |
| Mac MCP adapter | [mcp-server/mac](https://github.com/jroslindo/LanLocalAIUsage/tree/mcp-server/mac) | [Setup and usage](https://github.com/jroslindo/LanLocalAIUsage/blob/mcp-server/mac/README.md) |

The branch READMEs contain side-specific installation, setup, and run instructions.

## Scope

This is a learning and demonstration project, not a production delegation platform. The current gRPC endpoint uses plaintext without authentication and is intended for a trusted private LAN. Do not expose it to the public internet.
