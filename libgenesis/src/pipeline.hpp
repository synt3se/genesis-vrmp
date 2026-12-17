#pragma once

#include <vector>

#include "genesis/generation.hpp"

namespace genesis {

class Pipeline {
public:
    Pipeline() = default;
    Pipeline(const Pipeline&) = delete;
    Pipeline& operator=(const Pipeline&) = delete;

    [[nodiscard]] std::optional<InputError> run(const GenerationRequest& request, bool restart);
    [[nodiscard]] bool changed(GenerationStage stage) const;

    GenerationOutcome result;
    std::vector<GenerationStage> changes;

private:
    void evaluate(const GenerationRequest& request, bool restart);
};

} // namespace genesis
