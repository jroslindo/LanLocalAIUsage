#include "local_ai/inference_provider.h"
#include "local_ai/ollama_provider.h"
#include "local_ai/session_manager.h"
#include "local_ai/task_manager.h"

#include <chrono>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace {

using namespace std::chrono_literals;

consteval int cxx_standard() {
    return 20;
}

[[nodiscard]] bool is_terminal(local_ai::TaskState state) {
    return state == local_ai::TaskState::succeeded ||
           state == local_ai::TaskState::failed ||
           state == local_ai::TaskState::cancelled;
}

[[nodiscard]] local_ai::TaskSnapshot wait_for_task(
    const local_ai::TaskManager& task_manager,
    std::string_view task_id) {
    const auto deadline = std::chrono::steady_clock::now() + 6min;
    while (std::chrono::steady_clock::now() < deadline) {
        const auto task = task_manager.get_task(task_id);
        if (!task.has_value()) {
            throw std::runtime_error("Task ID was not found.");
        }
        if (is_terminal(task->state)) {
            return *task;
        }
        std::this_thread::sleep_for(5ms);
    }
    throw std::runtime_error("Task did not finish before the demo timeout.");
}

}  // namespace

int main(int argc, char* argv[]) {
    try {
        if (argc > 2) {
            std::cerr << "Usage: backend [ollama-model]\n";
            return 2;
        }

        local_ai::OllamaConfig ollama_config;
        if (argc == 2) {
            ollama_config.model = argv[1];
        }

        local_ai::SessionManager session_manager;
        std::string session_id = session_manager.create_session();
        local_ai::OllamaProvider ollama_provider{std::move(ollama_config)};
        local_ai::InferenceProvider& provider = ollama_provider;
        local_ai::TaskManager task_manager{session_manager, provider};

        std::cout << "Local AI Delegation backend ready (C++"
                  << cxx_standard()
                  << ")\n"
                  << "Ollama model: " << ollama_provider.model() << "\n"
                  << "Session: " << session_id << "\n"
                  << "Type /new to clear conversation history, /exit to quit.\n\n";

        std::string prompt;
        while (true) {
            std::cout << "You > " << std::flush;
            if (!std::getline(std::cin, prompt)) {
                break;
            }
            if (prompt == "/exit" || prompt == "/quit") {
                break;
            }
            if (prompt == "/new") {
                if (!task_manager.close_session(session_id)) {
                    throw std::runtime_error("Current session could not be closed.");
                }
                session_id = session_manager.create_session();
                std::cout << "Started a fresh session: " << session_id << "\n\n";
                continue;
            }
            if (prompt.empty()) {
                continue;
            }

            try {
                const std::string task_id = task_manager.submit(session_id, prompt);
                const local_ai::TaskSnapshot task =
                    wait_for_task(task_manager, task_id);
                std::cout << "Task " << task.id << ": "
                          << local_ai::task_state_name(task.state) << "\n";
                if (task.state == local_ai::TaskState::succeeded) {
                    std::cout << "Local model > " << task.output << "\n\n";
                } else {
                    std::cerr << "Local model error: " << task.error << "\n\n";
                }
            } catch (const std::exception& error) {
                std::cerr << "Could not submit task: " << error.what() << "\n\n";
            }
        }

        if (!task_manager.close_session(session_id)) {
            std::cerr << "Session was already closed.\n";
        }
        std::cout << "Closed session: " << session_id << "\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
