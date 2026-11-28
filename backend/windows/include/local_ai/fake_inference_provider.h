#pragma once

#include "local_ai/inference_provider.h"

namespace local_ai {

class FakeInferenceProvider final : public InferenceProvider {
public:
    [[nodiscard]] std::string generate(
        const std::vector<ChatMessage>& messages) override;
};

}  // namespace local_ai
