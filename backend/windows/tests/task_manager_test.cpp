#include "local_ai/task_manager.h"

#include <chrono>
#include <condition_variable>
#include <exception>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>

namespace {

using namespace std::chrono_literals;

void require(bool condition, std::string_view message) {
    if (!condition) {
        throw std::runtime_error(std::string{message});
    }
}

class EchoProvider final : public local_ai::InferenceProvider {
public:
    [[nodiscard]] std::string generate(
        const std::vector<local_ai::ChatMessage>& messages) override {
        return "echo: " + messages.back().content;
    }
};

class FailingProvider final : public local_ai::InferenceProvider {
public:
    [[nodiscard]] std::string generate(
        const std::vector<local_ai::ChatMessage>&) override {
        throw std::runtime_error("provider unavailable");
    }
};

class RecordingProvider final : public local_ai::InferenceProvider {
public:
    [[nodiscard]] std::string generate(
        const std::vector<local_ai::ChatMessage>& messages) override {
        {
            const std::lock_guard lock(mutex_);
            requests_.push_back(messages);
        }
        return "reply: " + messages.back().content;
    }

    [[nodiscard]] std::vector<std::vector<local_ai::ChatMessage>> requests() const {
        const std::lock_guard lock(mutex_);
        return requests_;
    }

private:
    mutable std::mutex mutex_;
    std::vector<std::vector<local_ai::ChatMessage>> requests_;
};

class BlockingProvider final : public local_ai::InferenceProvider {
public:
    [[nodiscard]] std::string generate(
        const std::vector<local_ai::ChatMessage>& messages) override {
        std::unique_lock lock(mutex_);
        started_ = true;
        changed_.notify_all();
        changed_.wait(lock, [this] { return released_; });
        return "echo: " + messages.back().content;
    }

    [[nodiscard]] bool wait_until_started(std::chrono::milliseconds timeout) {
        std::unique_lock lock(mutex_);
        return changed_.wait_for(lock, timeout, [this] { return started_; });
    }

    void release() {
        {
            const std::lock_guard lock(mutex_);
            released_ = true;
        }
        changed_.notify_all();
    }

private:
    std::mutex mutex_;
    std::condition_variable changed_;
    bool started_{false};
    bool released_{false};
};

class ReleaseProviderOnExit {
public:
    explicit ReleaseProviderOnExit(BlockingProvider& provider)
        : provider_(provider) {}

    ~ReleaseProviderOnExit() {
        provider_.release();
    }

private:
    BlockingProvider& provider_;
};

[[nodiscard]] local_ai::TaskSnapshot wait_for_terminal_task(
    const local_ai::TaskManager& manager,
    std::string_view id) {
    const auto deadline = std::chrono::steady_clock::now() + 2s;
    while (std::chrono::steady_clock::now() < deadline) {
        const auto task = manager.get_task(id);
        require(task.has_value(), "submitted task should exist");
        if (task->state == local_ai::TaskState::succeeded ||
            task->state == local_ai::TaskState::failed ||
            task->state == local_ai::TaskState::cancelled) {
            return *task;
        }
        std::this_thread::sleep_for(1ms);
    }
    throw std::runtime_error("task did not reach a terminal state in time");
}

void test_success_and_unknown_id() {
    local_ai::SessionManager sessions;
    const std::string session_id = sessions.create_session();
    EchoProvider provider;
    local_ai::TaskManager manager{sessions, provider};

    require(!manager.get_task("missing"), "unknown ID should not return a task");

    const std::string task_id = manager.submit(session_id, "hello");
    const auto task = wait_for_terminal_task(manager, task_id);
    require(task.state == local_ai::TaskState::succeeded,
            "echo task should succeed");
    require(task.output == "echo: hello", "task should store provider output");
    require(task.error.empty(), "successful task should not contain an error");
}

void test_provider_failure() {
    local_ai::SessionManager sessions;
    const std::string session_id = sessions.create_session();
    FailingProvider provider;
    local_ai::TaskManager manager{sessions, provider};

    const std::string task_id = manager.submit(session_id, "hello");
    const auto task = wait_for_terminal_task(manager, task_id);
    require(task.state == local_ai::TaskState::failed,
            "provider exception should fail the task");
    require(task.error == "provider unavailable",
            "task should preserve the provider error");
}

void test_bounded_queue() {
    local_ai::SessionManager sessions;
    const std::string session_id = sessions.create_session();
    BlockingProvider provider;
    local_ai::TaskManager manager{sessions, provider, 1};
    ReleaseProviderOnExit release_provider{provider};

    const std::string first_id = manager.submit(session_id, "first");
    require(provider.wait_until_started(2s), "worker should start first task");

    const auto first_running = manager.get_task(first_id);
    require(first_running.has_value() &&
                first_running->state == local_ai::TaskState::running,
            "active task should report RUNNING");

    const std::string second_id = manager.submit(session_id, "second");
    const auto second_queued = manager.get_task(second_id);
    require(second_queued.has_value() &&
                second_queued->state == local_ai::TaskState::queued,
            "pending task should report QUEUED");

    bool queue_full = false;
    try {
        static_cast<void>(manager.submit(session_id, "third"));
    } catch (const std::runtime_error&) {
        queue_full = true;
    }
    require(queue_full, "submission should fail when the pending queue is full");

    provider.release();
    const auto first = wait_for_terminal_task(manager, first_id);
    const auto second = wait_for_terminal_task(manager, second_id);
    require(first.state == local_ai::TaskState::succeeded,
            "first task should finish after provider is released");
    require(second.state == local_ai::TaskState::succeeded,
            "queued task should finish after the first task");
    require(first.output == "echo: first", "first task should receive its own result");
    require(second.output == "echo: second", "second task should receive its own result");
}

void test_session_context_is_persistent_isolated_and_bounded() {
    local_ai::SessionManager sessions{1};
    const std::string first_session = sessions.create_session();
    const std::string second_session = sessions.create_session();
    RecordingProvider provider;
    local_ai::TaskManager manager{sessions, provider};

    const auto first = wait_for_terminal_task(
        manager, manager.submit(first_session, "first prompt"));
    const auto second = wait_for_terminal_task(
        manager, manager.submit(first_session, "second prompt"));
    const auto third = wait_for_terminal_task(
        manager, manager.submit(first_session, "third prompt"));
    const auto isolated = wait_for_terminal_task(
        manager, manager.submit(second_session, "independent prompt"));

    require(first.state == local_ai::TaskState::succeeded &&
                second.state == local_ai::TaskState::succeeded &&
                third.state == local_ai::TaskState::succeeded &&
                isolated.state == local_ai::TaskState::succeeded,
            "all context test tasks should succeed");

    const auto requests = provider.requests();
    require(requests.size() == 4, "provider should receive four requests");
    require(requests[0].size() == 1 &&
                requests[0][0].content == "first prompt",
            "new session should start with only its first prompt");
    require(requests[1].size() == 3 &&
                requests[1][0].content == "first prompt" &&
                requests[1][1].content == "reply: first prompt" &&
                requests[1][2].content == "second prompt",
            "follow-up should include the previous user and assistant messages");
    require(requests[2].size() == 3 &&
                requests[2][0].content == "second prompt" &&
                requests[2][1].content == "reply: second prompt" &&
                requests[2][2].content == "third prompt",
            "session history should retain only the configured recent turn");
    require(requests[3].size() == 1 &&
                requests[3][0].content == "independent prompt",
            "a different session should not receive the first session's history");
}

void test_closing_session_cancels_queued_tasks() {
    local_ai::SessionManager sessions;
    const std::string session_id = sessions.create_session();
    BlockingProvider provider;
    local_ai::TaskManager manager{sessions, provider};
    ReleaseProviderOnExit release_provider{provider};

    const std::string running_id = manager.submit(session_id, "running prompt");
    require(provider.wait_until_started(2s), "worker should start the first task");
    const std::string queued_id = manager.submit(session_id, "queued prompt");

    require(manager.close_session(session_id), "open session should close");
    const auto queued = manager.get_task(queued_id);
    require(queued.has_value() && queued->state == local_ai::TaskState::cancelled,
            "closing a session should cancel its queued task");

    bool rejected = false;
    try {
        static_cast<void>(manager.submit(session_id, "after close"));
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    require(rejected, "closed session should reject new tasks");

    provider.release();
    const auto running = wait_for_terminal_task(manager, running_id);
    require(running.state == local_ai::TaskState::succeeded,
            "running task may finish after its session closes");
}

}  // namespace

int main() {
    try {
        test_success_and_unknown_id();
        test_provider_failure();
        test_bounded_queue();
        test_session_context_is_persistent_isolated_and_bounded();
        test_closing_session_cancels_queued_tasks();
        std::cout << "task_manager_test passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "task_manager_test failed: " << error.what() << '\n';
        return 1;
    }
}
