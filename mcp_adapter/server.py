"""Expose the Windows inference backend to Codex over MCP stdio."""

from collections.abc import Awaitable
from contextlib import asynccontextmanager
from typing import Any

import grpc
from google.protobuf.json_format import MessageToDict
from google.protobuf.message import Message
from mcp.server.fastmcp import Context, FastMCP
from mcp.server.fastmcp.exceptions import ToolError

from .backend import Backend, backend_address, open_backend, rpc_error


@asynccontextmanager
async def lifespan(server: FastMCP):
    async with open_backend(backend_address()) as channel:
        yield Backend(channel)


mcp = FastMCP(
    "local-ai",
    instructions=(
        "Send bounded coding prompts to the Windows local model. Create a backend session first, "
        "reuse its session_id for related prompts, poll task status before retrieving a result, "
        "and close the session when finished. Review generated output before using it."
    ),
    lifespan=lifespan,
)


def backend(ctx: Context) -> Backend:
    return ctx.request_context.lifespan_context


async def response(call: Awaitable[Message]) -> dict[str, Any]:
    try:
        reply = await call
    except grpc.aio.AioRpcError as error:
        raise ToolError(rpc_error(error)) from error
    return MessageToDict(
        reply,
        preserving_proto_field_name=True,
        always_print_fields_with_no_presence=True,
    )


@mcp.tool()
async def create_session(ctx: Context) -> dict[str, Any]:
    """Start an independent backend conversation and return its session_id."""
    return await response(backend(ctx).create_session())


@mcp.tool()
async def submit_task(session_id: str, prompt: str, ctx: Context) -> dict[str, Any]:
    """Queue a bounded prompt in the given backend session and return its task_id."""
    return await response(backend(ctx).submit_task(session_id, prompt))


@mcp.tool()
async def get_task_status(task_id: str, ctx: Context) -> dict[str, Any]:
    """Return a task's current state and any task error. Poll while queued or running."""
    return await response(backend(ctx).get_task_status(task_id))


@mcp.tool()
async def get_task_result(task_id: str, ctx: Context) -> dict[str, Any]:
    """Return a task's state and its output or error once the backend sets an outcome."""
    return await response(backend(ctx).get_task_result(task_id))


@mcp.tool()
async def close_session(session_id: str, ctx: Context) -> dict[str, Any]:
    """Close a backend conversation, release its history, and cancel its queued tasks."""
    return await response(backend(ctx).close_session(session_id))


if __name__ == "__main__":
    mcp.run(transport="stdio")
