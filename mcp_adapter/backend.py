import os

import grpc

from .generated import ai_workload_pb2 as api
from .generated.ai_workload_pb2_grpc import LocalAIServiceStub

RPC_TIMEOUT = 5.0


def backend_address() -> str:
    address = os.environ.get("LOCAL_AI_GRPC_ADDRESS", "").strip()
    if not address:
        raise ValueError("Set LOCAL_AI_GRPC_ADDRESS to the Windows gRPC host:port.")
    return address


def open_backend(address: str) -> grpc.aio.Channel:
    return grpc.aio.insecure_channel(address)


def rpc_error(error: grpc.aio.AioRpcError) -> str:
    return f"Backend RPC {error.code().name}: {error.details()}"


class Backend:
    def __init__(self, channel: grpc.aio.Channel) -> None:
        self.stub = LocalAIServiceStub(channel)

    async def create_session(self) -> api.CreateSessionResponse:
        return await self.stub.CreateSession(api.CreateSessionRequest(), timeout=RPC_TIMEOUT)

    async def submit_task(self, session_id: str, prompt: str) -> api.SubmitTaskResponse:
        request = api.SubmitTaskRequest(session_id=session_id, prompt=prompt)
        return await self.stub.SubmitTask(request, timeout=RPC_TIMEOUT)

    async def get_task_status(self, task_id: str) -> api.GetTaskStatusResponse:
        request = api.GetTaskStatusRequest(task_id=task_id)
        return await self.stub.GetTaskStatus(request, timeout=RPC_TIMEOUT)

    async def get_task_result(self, task_id: str) -> api.GetTaskResultResponse:
        request = api.GetTaskResultRequest(task_id=task_id)
        return await self.stub.GetTaskResult(request, timeout=RPC_TIMEOUT)

    async def close_session(self, session_id: str) -> api.CloseSessionResponse:
        request = api.CloseSessionRequest(session_id=session_id)
        return await self.stub.CloseSession(request, timeout=RPC_TIMEOUT)
