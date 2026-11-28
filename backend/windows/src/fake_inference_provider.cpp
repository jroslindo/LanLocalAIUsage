#include "local_ai/fake_inference_provider.h"

#include <string>

namespace local_ai {

std::string FakeInferenceProvider::generate(
    const std::vector<ChatMessage>& messages) {
    for (auto message = messages.rbegin(); message != messages.rend(); ++message) {
        if (message->role == MessageRole::user) {
            return "Fake response to: " + message->content + " (received " +
                   std::to_string(messages.size()) + " chat messages)";
        }
    }

    return "Fake response: no user message was provided.";
}

}  // namespace local_ai
