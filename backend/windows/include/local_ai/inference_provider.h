#pragma once

#include <string>
#include <vector>

namespace local_ai {

enum class MessageRole {
    system,
    user,
    assistant,
};

struct ChatMessage {
    MessageRole role;
    std::string content;
};

class InferenceProvider {
public:
    virtual ~InferenceProvider() = default;

    [[nodiscard]] virtual std::string generate(
        const std::vector<ChatMessage>& messages) = 0;
};

}  // namespace local_ai
