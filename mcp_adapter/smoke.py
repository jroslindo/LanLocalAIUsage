"""Exercise the Windows gRPC API directly from the Mac."""

import argparse
import asyncio
import secrets
import sys
from contextlib import asynccontextmanager

import grpc

from .backend import Backend, backend_address, open_backend, rpc_error
from .generated import ai_workload_pb2 as api


@asynccontextmanager
async def session(backend: Backend):
    session_id = (await backend.create_session()).session_id
    print(f"Created session {session_id}", flush=True)
    try:
        yield session_id
    finally:
        closed = await backend.close_session(session_id)
        if not closed.closed:
            raise RuntimeError(f"Backend did not close session {session_id}")
        print(f"Closed session {session_id}", flush=True)


async def run_task(backend: Backend, session_id: str, prompt: str) -> str:
    task_id = (await backend.submit_task(session_id, prompt)).task_id
    print(f"Submitted task {task_id}", flush=True)
    try:
        async with asyncio.timeout(120):
            while True:
                status = await backend.get_task_status(task_id)
                if status.state not in (api.TASK_STATE_QUEUED, api.TASK_STATE_RUNNING):
                    break
                await asyncio.sleep(1)
    except TimeoutError as error:
        raise RuntimeError(f"Timed out waiting for task {task_id}") from error

    result = await backend.get_task_result(task_id)
    if result.state != api.TASK_STATE_SUCCEEDED or not result.HasField("output"):
        state = api.TaskState.Name(result.state)
        raise RuntimeError(f"Task {task_id} ended with {state}: {result.error or status.error}")
    print(f"Completed task {task_id}", flush=True)
    return result.output


async def run_smoke(check_history: bool) -> None:
    async with open_backend(backend_address()) as channel:
        backend = Backend(channel)
        async with session(backend) as session_id:
            if not check_history:
                print(await run_task(backend, session_id, "What is 6 * 7? Reply briefly."))
                return

            token = f"zebra-{secrets.token_hex(6)}"
            initial = await run_task(
                backend, session_id, f"Write a C++ comment containing the exact text {token}."
            )
            print(f"First turn output: {initial!r}")
            question = "Repeat the C++ comment from your last answer. If none, reply UNKNOWN."
            recalled = await run_task(backend, session_id, question)
            async with session(backend) as other_id:
                isolated = await run_task(backend, other_id, question)
                if token in isolated:
                    raise RuntimeError("A different session recalled the first session's code")
                print("Separate-session isolation passed.")
            if token not in initial:
                raise RuntimeError("Model failed to include the text on the first turn")
            if token not in recalled:
                raise RuntimeError(f"Same session failed to recall the code: {recalled!r}")
            print("Same-session recall passed.")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--history", action="store_true", help="Check recall and session isolation.")
    args = parser.parse_args()
    try:
        asyncio.run(run_smoke(args.history))
    except grpc.aio.AioRpcError as error:
        print(rpc_error(error), file=sys.stderr)
        return 1
    except (RuntimeError, ValueError) as error:
        print(error, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
