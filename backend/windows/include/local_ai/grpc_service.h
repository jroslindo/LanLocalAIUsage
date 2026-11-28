#pragma once

#include "local_ai/session_manager.h"
#include "local_ai/task_manager.h"
#include "proto/ai_workload.grpc.pb.h"

namespace local_ai {

class GrpcService final : public v1::LocalAIService::Service {
public:
    GrpcService(SessionManager& sessions, TaskManager& tasks)
        : sessions_(sessions), tasks_(tasks) {}

    ::grpc::Status CreateSession(
        ::grpc::ServerContext* context,
        const v1::CreateSessionRequest* request,
        v1::CreateSessionResponse* response) override;

    ::grpc::Status SubmitTask(
        ::grpc::ServerContext* context,
        const v1::SubmitTaskRequest* request,
        v1::SubmitTaskResponse* response) override;

    ::grpc::Status GetTaskStatus(
        ::grpc::ServerContext* context,
        const v1::GetTaskStatusRequest* request,
        v1::GetTaskStatusResponse* response) override;

    ::grpc::Status GetTaskResult(
        ::grpc::ServerContext* context,
        const v1::GetTaskResultRequest* request,
        v1::GetTaskResultResponse* response) override;

    ::grpc::Status CloseSession(
        ::grpc::ServerContext* context,
        const v1::CloseSessionRequest* request,
        v1::CloseSessionResponse* response) override;

private:
    SessionManager& sessions_;
    TaskManager& tasks_;
};

}  // namespace local_ai
