#include "local_ai/grpc_service.h"

#include <stdexcept>

namespace local_ai {
namespace {

v1::TaskState to_rpc_state(TaskState state) {
    switch (state) {
        case TaskState::queued:
            return v1::TASK_STATE_QUEUED;
        case TaskState::running:
            return v1::TASK_STATE_RUNNING;
        case TaskState::succeeded:
            return v1::TASK_STATE_SUCCEEDED;
        case TaskState::failed:
            return v1::TASK_STATE_FAILED;
        case TaskState::cancelled:
            return v1::TASK_STATE_CANCELLED;
    }
    return v1::TASK_STATE_UNSPECIFIED;
}

}  // namespace

::grpc::Status GrpcService::CreateSession(
    ::grpc::ServerContext* /*context*/,
    const v1::CreateSessionRequest* /*request*/,
    v1::CreateSessionResponse* response) {
    response->set_session_id(sessions_.create_session());
    return ::grpc::Status::OK;
}

::grpc::Status GrpcService::SubmitTask(
    ::grpc::ServerContext* /*context*/,
    const v1::SubmitTaskRequest* request,
    v1::SubmitTaskResponse* response) {
    if (request->session_id().empty()) {
        return {::grpc::StatusCode::INVALID_ARGUMENT, "session_id is required."};
    }
    if (request->prompt().empty()) {
        return {::grpc::StatusCode::INVALID_ARGUMENT, "prompt is required."};
    }

    try {
        response->set_task_id(tasks_.submit(request->session_id(), request->prompt()));
        return ::grpc::Status::OK;
    } catch (const std::invalid_argument& error) {
        return {::grpc::StatusCode::FAILED_PRECONDITION, error.what()};
    } catch (const std::runtime_error& error) {
        return {::grpc::StatusCode::RESOURCE_EXHAUSTED, error.what()};
    } catch (const std::exception& error) {
        return {::grpc::StatusCode::INTERNAL, error.what()};
    }
}

::grpc::Status GrpcService::GetTaskStatus(
    ::grpc::ServerContext* /*context*/,
    const v1::GetTaskStatusRequest* request,
    v1::GetTaskStatusResponse* response) {
    if (request->task_id().empty()) {
        return {::grpc::StatusCode::INVALID_ARGUMENT, "task_id is required."};
    }

    const auto task = tasks_.get_task(request->task_id());
    if (!task) {
        return {::grpc::StatusCode::NOT_FOUND, "Task does not exist."};
    }

    response->set_state(to_rpc_state(task->state));
    if (task->state == TaskState::failed || task->state == TaskState::cancelled) {
        response->set_error(task->error);
    }
    return ::grpc::Status::OK;
}

::grpc::Status GrpcService::GetTaskResult(
    ::grpc::ServerContext* /*context*/,
    const v1::GetTaskResultRequest* request,
    v1::GetTaskResultResponse* response) {
    if (request->task_id().empty()) {
        return {::grpc::StatusCode::INVALID_ARGUMENT, "task_id is required."};
    }

    const auto task = tasks_.get_task(request->task_id());
    if (!task) {
        return {::grpc::StatusCode::NOT_FOUND, "Task does not exist."};
    }

    response->set_state(to_rpc_state(task->state));
    if (task->state == TaskState::succeeded) {
        response->set_output(task->output);
    } else if (task->state == TaskState::failed || task->state == TaskState::cancelled) {
        response->set_error(task->error);
    }
    return ::grpc::Status::OK;
}

::grpc::Status GrpcService::CloseSession(
    ::grpc::ServerContext* /*context*/,
    const v1::CloseSessionRequest* request,
    v1::CloseSessionResponse* response) {
    if (request->session_id().empty()) {
        return {::grpc::StatusCode::INVALID_ARGUMENT, "session_id is required."};
    }
    if (!tasks_.close_session(request->session_id())) {
        return {::grpc::StatusCode::NOT_FOUND, "Session does not exist or is already closed."};
    }

    response->set_closed(true);
    return ::grpc::Status::OK;
}

}  // namespace local_ai
