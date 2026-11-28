#pragma once

#include "local_ai/inference_provider.h"

#include <chrono>
#include <cstdint>
#include <string>

namespace local_ai {

struct OllamaConfig {
    std::string host{"127.0.0.1"};
    std::uint16_t port{11434};
    std::string model{"qwen2.5-coder:7b"};
    std::string keep_alive{"5m"};
    std::chrono::seconds connection_timeout{5};
    std::chrono::seconds read_timeout{300};
    std::chrono::seconds write_timeout{30};
};

class OllamaProvider final : public InferenceProvider {
public:
    explicit OllamaProvider(OllamaConfig config = {});

    [[nodiscard]] const std::string& model() const noexcept {
        return config_.model;
    }

    [[nodiscard]] std::string generate(
        const std::vector<ChatMessage>& messages) override;

private:
    OllamaConfig config_;
};

}  // namespace local_ai
