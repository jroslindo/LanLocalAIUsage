#pragma once

#include "local_ai/inference_provider.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace local_ai {

class SessionManager {
public:
    explicit SessionManager(std::size_t max_history_turns = 10);

    [[nodiscard]] std::string create_session();
    [[nodiscard]] bool close_session(std::string_view session_id);
    [[nodiscard]] bool is_open(std::string_view session_id) const;

    [[nodiscard]] std::optional<std::vector<ChatMessage>> messages_for_turn(
        std::string_view session_id,
        std::string_view prompt) const;
    [[nodiscard]] bool record_successful_turn(
        std::string_view session_id,
        std::string_view prompt,
        std::string_view response);

private:
    struct Turn {
        std::string prompt;
        std::string response;
    };

    struct Session {
        std::deque<Turn> history;
    };

    const std::size_t max_history_turns_;
    mutable std::mutex mutex_;
    std::uint64_t next_session_id_{1};
    std::unordered_map<std::string, Session> sessions_;
};

}  // namespace local_ai
