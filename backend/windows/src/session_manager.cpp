#include "local_ai/session_manager.h"

#include <stdexcept>

namespace local_ai {

SessionManager::SessionManager(std::size_t max_history_turns)
    : max_history_turns_(max_history_turns) {
    if (max_history_turns_ == 0) {
        throw std::invalid_argument("Session history must retain at least one turn.");
    }
}

std::string SessionManager::create_session() {
    const std::lock_guard lock(mutex_);
    const std::string session_id = "session-" + std::to_string(next_session_id_++);
    sessions_.emplace(session_id, Session{});
    return session_id;
}

bool SessionManager::close_session(std::string_view session_id) {
    const std::lock_guard lock(mutex_);
    return sessions_.erase(std::string{session_id}) != 0;
}

bool SessionManager::is_open(std::string_view session_id) const {
    const std::lock_guard lock(mutex_);
    return sessions_.contains(std::string{session_id});
}

std::optional<std::vector<ChatMessage>> SessionManager::messages_for_turn(
    std::string_view session_id,
    std::string_view prompt) const {
    const std::lock_guard lock(mutex_);
    const auto session = sessions_.find(std::string{session_id});
    if (session == sessions_.end()) {
        return std::nullopt;
    }

    std::vector<ChatMessage> messages;
    messages.reserve(session->second.history.size() * 2 + 1);
    for (const Turn& turn : session->second.history) {
        messages.push_back(ChatMessage{MessageRole::user, turn.prompt});
        messages.push_back(ChatMessage{MessageRole::assistant, turn.response});
    }
    messages.push_back(ChatMessage{MessageRole::user, std::string{prompt}});
    return messages;
}

bool SessionManager::record_successful_turn(
    std::string_view session_id,
    std::string_view prompt,
    std::string_view response) {
    const std::lock_guard lock(mutex_);
    const auto session = sessions_.find(std::string{session_id});
    if (session == sessions_.end()) {
        return false;
    }

    session->second.history.push_back(Turn{
        .prompt = std::string{prompt},
        .response = std::string{response},
    });
    while (session->second.history.size() > max_history_turns_) {
        session->second.history.pop_front();
    }
    return true;
}

}  // namespace local_ai
