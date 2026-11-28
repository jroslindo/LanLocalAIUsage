#include "local_ai/ollama_provider.h"

#include <httplib.h>
#include <nlohmann/json.hpp>

#include <stdexcept>
#include <string>
#include <utility>

namespace local_ai {
namespace {

[[nodiscard]] const char* role_name(MessageRole role) {
    switch (role) {
        case MessageRole::system:
            return "system";
        case MessageRole::user:
            return "user";
        case MessageRole::assistant:
            return "assistant";
    }
    throw std::invalid_argument("Unsupported chat message role.");
}

[[nodiscard]] std::string error_detail(const std::string& body) {
    const auto json = nlohmann::json::parse(body, nullptr, false);
    if (!json.is_discarded() && json.contains("error") &&
        json["error"].is_string()) {
        return json["error"].get<std::string>();
    }
    return body;
}

}  // namespace

OllamaProvider::OllamaProvider(OllamaConfig config)
    : config_(std::move(config)) {
    if (config_.host.empty()) {
        throw std::invalid_argument("Ollama host cannot be empty.");
    }
    if (config_.port == 0) {
        throw std::invalid_argument("Ollama port must be between 1 and 65535.");
    }
    if (config_.model.empty()) {
        throw std::invalid_argument("Ollama model name cannot be empty.");
    }
    if (config_.connection_timeout <= std::chrono::seconds::zero() ||
        config_.read_timeout <= std::chrono::seconds::zero() ||
        config_.write_timeout <= std::chrono::seconds::zero()) {
        throw std::invalid_argument("Ollama HTTP timeouts must be positive.");
    }
}

std::string OllamaProvider::generate(
    const std::vector<ChatMessage>& messages) {
    nlohmann::json request;
    request["model"] = config_.model;
    request["messages"] = nlohmann::json::array();
    for (const ChatMessage& message : messages) {
        request["messages"].push_back({
            {"role", role_name(message.role)},
            {"content", message.content},
        });
    }
    request["stream"] = false;
    request["keep_alive"] = config_.keep_alive;

    httplib::Client client(config_.host, static_cast<int>(config_.port));
    client.set_connection_timeout(config_.connection_timeout);
    client.set_read_timeout(config_.read_timeout);
    client.set_write_timeout(config_.write_timeout);

    const auto response = client.Post(
        "/api/chat", request.dump(), "application/json");
    if (!response) {
        throw std::runtime_error(
            "Could not reach Ollama at http://" + config_.host + ":" +
            std::to_string(config_.port) + " (HTTP client error: " +
            httplib::to_string(response.error()) + ").");
    }

    if (response->status < 200 || response->status >= 300) {
        const std::string detail = error_detail(response->body);
        throw std::runtime_error(
            "Ollama returned HTTP " + std::to_string(response->status) +
            (detail.empty() ? "." : ": " + detail));
    }

    const auto payload = nlohmann::json::parse(response->body, nullptr, false);
    if (payload.is_discarded()) {
        throw std::runtime_error("Ollama returned an invalid JSON response.");
    }
    if (payload.contains("error") && payload["error"].is_string()) {
        throw std::runtime_error(
            "Ollama error: " + payload["error"].get<std::string>());
    }
    if (!payload.contains("message") ||
        !payload["message"].is_object() ||
        !payload["message"].contains("content") ||
        !payload["message"]["content"].is_string()) {
        throw std::runtime_error(
            "Ollama response did not contain message.content.");
    }

    return payload["message"]["content"].get<std::string>();
}

}  // namespace local_ai
