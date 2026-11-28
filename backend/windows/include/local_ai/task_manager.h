#pragma once

#include "local_ai/session_manager.h"

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <queue>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>

namespace local_ai {

enum class TaskState {
    queued,
    running,
    succeeded,
    failed,
    cancelled,
};

struct TaskSnapshot {
    std::string id;
    std::string session_id;
    TaskState state;
    std::string output;
    std::string error;
};

[[nodiscard]] std::string_view task_state_name(TaskState state) noexcept;

class TaskManager {
public:
    explicit TaskManager(SessionManager& sessions,
                         InferenceProvider& provider,
                         std::size_t queue_capacity = 16);
    ~TaskManager();

    TaskManager(const TaskManager&) = delete;
    TaskManager& operator=(const TaskManager&) = delete;

    [[nodiscard]] std::string submit(std::string_view session_id,
                                     std::string prompt);
    [[nodiscard]] bool close_session(std::string_view session_id);
    [[nodiscard]] std::optional<TaskSnapshot> get_task(std::string_view id) const;

private:
    struct TaskRecord {
        std::string session_id;
        std::string prompt;
        TaskState state{TaskState::queued};
        std::string output;
        std::string error;
    };

    void worker_loop();

    SessionManager& sessions_;
    InferenceProvider& provider_;
    const std::size_t queue_capacity_;
    mutable std::mutex mutex_;
    std::condition_variable work_available_;
    bool stopping_{false};
    std::uint64_t next_task_id_{1};
    std::unordered_map<std::string, TaskRecord> tasks_;
    std::queue<std::string> pending_tasks_;
    std::thread worker_;
};

}  // namespace local_ai
