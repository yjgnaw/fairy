#pragma once

#include <memory>
#include <string>
#include <cstdint>
#include <vector>

#include "engine/board.hpp"

namespace fairy::nn
{

#if defined(FAIRY_ENABLE_ONNXRUNTIME)
    namespace ort
    {
        class InferenceSession;
    }
#endif

    struct Evaluation
    {
        std::vector<float> policy;
        float value = 0.0F;
    };

    struct EvaluatorStats
    {
        bool model_loaded = false;
        bool onnx_runtime_enabled = false;
        bool used_model_last_eval = false;
        std::uint64_t onnx_inference_attempts = 0;
        std::uint64_t onnx_inference_successes = 0;
        std::uint64_t onnx_inference_fallbacks = 0;
    };

    class Evaluator
    {
    public:
        Evaluator() = default;

        [[nodiscard]] static std::vector<float> map_policy_to_legal_moves(
            const std::vector<float> &raw_policy,
            const std::vector<engine::Move> &legal_moves);

        [[nodiscard]] bool load_model(const std::string &model_path);
        [[nodiscard]] bool has_model() const;
        [[nodiscard]] EvaluatorStats get_stats() const;

        [[nodiscard]] Evaluation evaluate(
            const engine::Board &board,
            const std::vector<engine::Move> &legal_moves) const;

    private:
        [[nodiscard]] Evaluation fallback_evaluate(
            const engine::Board &board,
            const std::vector<engine::Move> &legal_moves) const;

        std::string model_path_;
        bool model_loaded_ = false;
        mutable bool used_model_last_eval_ = false;
        mutable std::uint64_t onnx_inference_attempts_ = 0;
        mutable std::uint64_t onnx_inference_successes_ = 0;
        mutable std::uint64_t onnx_inference_fallbacks_ = 0;

#if defined(FAIRY_ENABLE_ONNXRUNTIME)
        std::unique_ptr<ort::InferenceSession> session_;
#endif
    };

} // namespace fairy::nn
