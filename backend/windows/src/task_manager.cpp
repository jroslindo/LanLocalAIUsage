#include "local_ai/task_manager.h"

#include <cstdlib>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <utility>

namespace local_ai {
namespace {

const char* role_name(MessageRole role) noexcept {
    switch (role) {
        case MessageRole::system:
            return "system";
        case MessageRole::user:
            return "user";
        case MessageRole::assistant:
            return "assistant";
    }
    return "unknown";
}

bool message_tracing_enabled() noexcept {
    const char* value = std::getenv("LOCAL_AI_TRACE_MESSAGES");
    return value != nullptr && value[0] == '1' && value[1] == '\0';
}

void trace_messages(std::string_view task_id,
                    std::string_view session_id,
                    const std::vector<ChatMessage>& messages) {
    std::cerr << "[history-trace] task_id=" << task_id
              << " session_id=" << session_id
              << " message_count=" << messages.size() << '\n';
    for (std::size_t index = 0; index < messages.size(); ++index) {
        const ChatMessage& message = messages[index];
        std::cerr << "[history-trace] begin task_id=" << task_id
                  << " index=" << index
                  << " role=" << role_name(message.role)
                  << " bytes=" << message.content.size() << '\n'
                  << message.content << '\n'
                  << "[history-trace] end task_id=" << task_id
                  << " index=" << index << '\n';
    }
    std::cerr.flush();
}

}  // namespace

std::string_view task_state_name(TaskState state) noexcept {
    switch (state) {
        case TaskState::queued:
            return "QUEUED";
        case TaskState::running:
            return "RUNNING";
        case TaskState::succeeded:
            return "SUCCEEDED";
        case TaskState::failed:
            return "FAILED";
        case TaskState::cancelled:
            return "CANCELLED";
    }
    return "UNKNOWN";
}

TaskManager::TaskManager(SessionManager& sessions,
                         InferenceProvider& provider,
                         std::size_t queue_capacity)
    : sessions_(sessions), provider_(provider), queue_capacity_(queue_capacity) {
    if (queue_capacity_ == 0) {
        throw std::invalid_argument("Task queue capacity must be greater than zero.");
    }

    worker_ = std::thread(&TaskManager::worker_loop, this);
}

TaskManager::~TaskManager() {
    {
        const std::lock_guard lock(mutex_);
        stopping_ = true;
    }
    work_available_.notify_one();

    if (worker_.joinable()) {
        worker_.join();
    }
}

std::string TaskManager::submit(std::string_view session_id, std::string prompt) {
    std::string task_id;
    {
        const std::lock_guard lock(mutex_);
        if (stopping_) {
            throw std::logic_error("Task manager is shutting down.");
        }
        if (!sessions_.is_open(session_id)) {
            throw std::invalid_argument("Session does not exist or is closed.");
        }
        if (pending_tasks_.size() >= queue_capacity_) {
            throw std::runtime_error("Task queue is full.");
        }

        task_id = "task-" + std::to_string(next_task_id_++);
        tasks_.emplace(task_id, TaskRecord{
            .session_id = std::string{session_id},
            .prompt = std::move(prompt),
        });
        pending_tasks_.push(task_id);
    }

    work_available_.notify_one();
    return task_id;
}

bool TaskManager::close_session(std::string_view session_id) {
    const std::string session_key{session_id};
    if (!sessions_.close_session(session_key)) {
        return false;
    }

    const std::lock_guard lock(mutex_);
    std::queue<std::string> remaining_tasks;
    while (!pending_tasks_.empty()) {
        std::string task_id = std::move(pending_tasks_.front());
        pending_tasks_.pop();

        auto task = tasks_.find(task_id);
        if (task != tasks_.end() && task->second.session_id == session_key) {
            task->second.state = TaskState::cancelled;
            task->second.error = "Session closed before task started.";
        } else {
            remaining_tasks.push(std::move(task_id));
        }
    }
    pending_tasks_.swap(remaining_tasks);
    return true;
}

std::optional<TaskSnapshot> TaskManager::get_task(std::string_view id) const {
    const std::lock_guard lock(mutex_);
    const auto task = tasks_.find(std::string{id});
    if (task == tasks_.end()) {
        return std::nullopt;
    }

    return TaskSnapshot{
        .id = task->first,
        .session_id = task->second.session_id,
        .state = task->second.state,
        .output = task->second.output,
        .error = task->second.error,
    };
}

void TaskManager::worker_loop() {
    while (true) {
        std::string task_id;
        std::string session_id;
        std::string prompt;
        {
            std::unique_lock lock(mutex_);
            work_available_.wait(lock, [this] {
                return stopping_ || !pending_tasks_.empty();
            });

            if (stopping_ && pending_tasks_.empty()) {
                return;
            }

            task_id = std::move(pending_tasks_.front());
            pending_tasks_.pop();
            auto& task = tasks_.at(task_id);
            task.state = TaskState::running;
            session_id = task.session_id;
            prompt = task.prompt;
        }

        auto messages = sessions_.messages_for_turn(session_id, prompt);
        if (!messages.has_value()) {
            const std::lock_guard lock(mutex_);
            auto& task = tasks_.at(task_id);
            task.state = TaskState::cancelled;
            task.error = "Session closed before inference started.";
            continue;
        }

        if (message_tracing_enabled()) {
            trace_messages(task_id, session_id, *messages);
        }

        try {
            std::string output = provider_.generate(*messages);
            static_cast<void>(sessions_.record_successful_turn(
                session_id, prompt, output));
            {
                const std::lock_guard lock(mutex_);
                auto& task = tasks_.at(task_id);
                task.output = std::move(output);
                task.state = TaskState::succeeded;
            }
        } catch (const std::exception& error) {
            const std::lock_guard lock(mutex_);
            auto& task = tasks_.at(task_id);
            task.error = error.what();
            task.state = TaskState::failed;
        } catch (...) {
            const std::lock_guard lock(mutex_);
            auto& task = tasks_.at(task_id);
            task.error = "Unknown inference error.";
            task.state = TaskState::failed;
        }
    }
}

}  // namespace local_ai
