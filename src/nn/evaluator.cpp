#include "nn/evaluator.hpp"

#include "nn/policy_codec.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cmath>
#include <limits>
#include <stdexcept>

#if defined(FAIRY_ENABLE_ONNXRUNTIME)
#include <onnxruntime_cxx_api.h>
#endif

namespace
{

    [[nodiscard]] std::uint64_t fnv1a_64(const std::string &text)
    {
        std::uint64_t hash = 1469598103934665603ULL;
        for (const char c : text)
        {
            hash ^= static_cast<std::uint8_t>(c);
            hash *= 1099511628211ULL;
        }
        return hash;
    }

    [[nodiscard]] float piece_value_from_fen_char(const char c)
    {
        switch (static_cast<char>(std::tolower(static_cast<unsigned char>(c))))
        {
        case 'p':
            return 1.0F;
        case 'n':
        case 'b':
            return 3.0F;
        case 'r':
            return 5.0F;
        case 'q':
            return 9.0F;
        default:
            return 0.0F;
        }
    }

    [[nodiscard]] float fallback_material_value(const fairy::engine::Board &board)
    {
        const std::string fen = board.fen();
        const auto first_space = fen.find(' ');
        const std::string board_part = (first_space == std::string::npos) ? fen : fen.substr(0, first_space);

        float white_material = 0.0F;
        float black_material = 0.0F;

        for (const char c : board_part)
        {
            if (!std::isalpha(static_cast<unsigned char>(c)))
            {
                continue;
            }

            const float value = piece_value_from_fen_char(c);
            if (std::isupper(static_cast<unsigned char>(c)) != 0)
            {
                white_material += value;
            }
            else
            {
                black_material += value;
            }
        }

        const float stm_advantage = board.side_to_move_is_white()
                                        ? (white_material - black_material)
                                        : (black_material - white_material);
        return std::clamp(stm_advantage / 20.0F, -1.0F, 1.0F);
    }

    [[nodiscard]] int file_index(const char file_char)
    {
        if (file_char < 'a' || file_char > 'h')
        {
            return -1;
        }
        return static_cast<int>(file_char - 'a');
    }

    [[nodiscard]] int rank_index(const char rank_char)
    {
        if (rank_char < '1' || rank_char > '8')
        {
            return -1;
        }
        return static_cast<int>(rank_char - '1');
    }

    [[nodiscard]] float center_bonus_from_uci(const std::string &uci)
    {
        if (uci.size() < 4)
        {
            return 0.0F;
        }

        const int f = file_index(uci[2]);
        const int r = rank_index(uci[3]);
        if (f < 0 || r < 0)
        {
            return 0.0F;
        }

        const float df = std::fabs(static_cast<float>(f) - 3.5F);
        const float dr = std::fabs(static_cast<float>(r) - 3.5F);
        const float dist = df + dr;
        return std::max(0.0F, 1.0F - dist / 7.0F);
    }

    [[nodiscard]] bool is_promotion_uci(const std::string &uci)
    {
        return uci.size() == 5;
    }

#if defined(FAIRY_ENABLE_ONNXRUNTIME)
    constexpr std::int64_t kInputFeatureCount = 832; // 12 planes * 64 + side-to-move plane

    [[nodiscard]] bool is_finite(const float v)
    {
        return std::isfinite(v);
    }

    [[nodiscard]] std::vector<float> sanitize_policy_raw(const float *data, const std::size_t count)
    {
        std::vector<float> out(count, 0.0F);
        bool any_finite = false;
        for (std::size_t i = 0; i < count; ++i)
        {
            const float v = data[i];
            if (is_finite(v))
            {
                out[i] = v;
                any_finite = true;
            }
            else
            {
                out[i] = 0.0F;
            }
        }

        if (!any_finite)
        {
            out.clear();
        }
        return out;
    }

    [[nodiscard]] int piece_plane_index(const char c)
    {
        switch (c)
        {
        case 'P':
            return 0;
        case 'N':
            return 1;
        case 'B':
            return 2;
        case 'R':
            return 3;
        case 'Q':
            return 4;
        case 'K':
            return 5;
        case 'p':
            return 6;
        case 'n':
            return 7;
        case 'b':
            return 8;
        case 'r':
            return 9;
        case 'q':
            return 10;
        case 'k':
            return 11;
        default:
            return -1;
        }
    }

    [[nodiscard]] std::vector<float> encode_features(const fairy::engine::Board &board)
    {
        std::vector<float> features(static_cast<std::size_t>(kInputFeatureCount), 0.0F);

        const std::string fen = board.fen();
        const auto first_space = fen.find(' ');
        const std::string board_part = (first_space == std::string::npos) ? fen : fen.substr(0, first_space);

        int rank = 7;
        int file = 0;
        for (const char c : board_part)
        {
            if (c == '/')
            {
                --rank;
                file = 0;
                continue;
            }

            if (std::isdigit(static_cast<unsigned char>(c)) != 0)
            {
                file += (c - '0');
                continue;
            }

            const int plane = piece_plane_index(c);
            if (plane >= 0 && rank >= 0 && rank < 8 && file >= 0 && file < 8)
            {
                const int square = rank * 8 + file;
                const int offset = plane * 64 + square;
                features[static_cast<std::size_t>(offset)] = 1.0F;
            }
            ++file;
        }

        const float stm = board.side_to_move_is_white() ? 1.0F : 0.0F;
        for (int sq = 0; sq < 64; ++sq)
        {
            features[12 * 64 + sq] = stm;
        }

        return features;
    }
#endif

} // namespace

#if defined(FAIRY_ENABLE_ONNXRUNTIME)
namespace fairy::nn::ort
{

    class InferenceSession
    {
    public:
        explicit InferenceSession(const std::string &model_path)
            : env_(ORT_LOGGING_LEVEL_WARNING, "fairy"),
              session_options_(),
              session_(nullptr)
        {
            session_options_.SetIntraOpNumThreads(1);
            session_options_.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_EXTENDED);

#if defined(_WIN32)
            std::wstring model_path_w(model_path.begin(), model_path.end());
            session_ = Ort::Session(env_, model_path_w.c_str(), session_options_);
#else
            session_ = Ort::Session(env_, model_path.c_str(), session_options_);
#endif

            Ort::AllocatorWithDefaultOptions allocator;
            const auto input_name_ptr = session_.GetInputNameAllocated(0, allocator);
            input_name_ = input_name_ptr.get();

            const auto output_count = session_.GetOutputCount();
            for (std::size_t i = 0; i < output_count; ++i)
            {
                const auto out_name_ptr = session_.GetOutputNameAllocated(i, allocator);
                output_names_.push_back(out_name_ptr.get());
            }
        }

        [[nodiscard]] fairy::nn::Evaluation infer(const fairy::engine::Board &board,
                                                  const std::vector<fairy::engine::Move> &legal_moves) const
        {
            fairy::nn::Evaluation result;
            if (legal_moves.empty())
            {
                return result;
            }

            auto features = encode_features(board);
            std::array<std::int64_t, 2> input_shape{1, kInputFeatureCount};

            Ort::MemoryInfo mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
            Ort::Value input_tensor = Ort::Value::CreateTensor<float>(
                mem,
                features.data(),
                features.size(),
                input_shape.data(),
                input_shape.size());

            std::vector<const char *> input_names{input_name_.c_str()};
            std::vector<const char *> output_names;
            output_names.reserve(output_names_.size());
            for (const auto &name : output_names_)
            {
                output_names.push_back(name.c_str());
            }

            auto outputs = session_.Run(
                Ort::RunOptions{nullptr},
                input_names.data(),
                &input_tensor,
                1,
                output_names.data(),
                output_names.size());

            if (outputs.empty())
            {
                return result;
            }

            const float *policy_data = outputs[0].GetTensorData<float>();
            const std::size_t policy_count = outputs[0].GetTensorTypeAndShapeInfo().GetElementCount();

            if (policy_count == 0)
            {
                return result;
            }

            std::vector<float> raw_policy = sanitize_policy_raw(policy_data, policy_count);
            if (raw_policy.empty())
            {
                return result;
            }

            result.policy = fairy::nn::Evaluator::map_policy_to_legal_moves(raw_policy, legal_moves);

            if (outputs.size() >= 2)
            {
                const std::size_t value_count = outputs[1].GetTensorTypeAndShapeInfo().GetElementCount();
                if (value_count > 0)
                {
                    const float *value_data = outputs[1].GetTensorData<float>();
                    const float raw_v = value_data[0];
                    result.value = is_finite(raw_v) ? std::clamp(raw_v, -1.0F, 1.0F) : 0.0F;
                }
                else
                {
                    result.value = 0.0F;
                }
            }
            else
            {
                result.value = 0.0F;
            }

            return result;
        }

    private:
        Ort::Env env_;
        Ort::SessionOptions session_options_;
        Ort::Session session_;
        std::string input_name_;
        std::vector<std::string> output_names_;
    };

} // namespace fairy::nn::ort
#endif

namespace fairy::nn
{

    std::vector<float> Evaluator::map_policy_to_legal_moves(
        const std::vector<float> &raw_policy,
        const std::vector<engine::Move> &legal_moves)
    {
        if (legal_moves.empty())
        {
            return {};
        }

        std::vector<float> mapped(legal_moves.size(), -1.0F);

        if (raw_policy.empty())
        {
            return mapped;
        }

        if (raw_policy.size() == legal_moves.size())
        {
            return raw_policy;
        }

        if (raw_policy.size() == policy::kPolicySize)
        {
            for (std::size_t i = 0; i < legal_moves.size(); ++i)
            {
                const auto idx = policy::move_to_index(legal_moves[i].uci);
                if (idx.has_value())
                {
                    mapped[i] = raw_policy[*idx];
                }
            }
            return mapped;
        }

        for (std::size_t i = 0; i < legal_moves.size(); ++i)
        {
            const std::uint64_t h = fnv1a_64(legal_moves[i].uci);
            const std::size_t idx = static_cast<std::size_t>(h % raw_policy.size());
            mapped[i] = raw_policy[idx];
        }

        return mapped;
    }

    bool Evaluator::load_model(const std::string &model_path)
    {
        model_path_ = model_path;
        used_model_last_eval_ = false;

        if (model_path_.empty())
        {
            model_loaded_ = false;
#if defined(FAIRY_ENABLE_ONNXRUNTIME)
            session_.reset();
#endif
            return false;
        }

#if defined(FAIRY_ENABLE_ONNXRUNTIME)
        try
        {
            session_ = std::make_unique<ort::InferenceSession>(model_path_);
            model_loaded_ = true;
            return true;
        }
        catch (const std::exception &)
        {
            session_.reset();
            model_loaded_ = false;
            return false;
        }
#else
        model_loaded_ = false;
        return false;
#endif
    }

    bool Evaluator::has_model() const
    {
        return model_loaded_;
    }

    EvaluatorStats Evaluator::get_stats() const
    {
        EvaluatorStats stats;
        stats.model_loaded = model_loaded_;
#if defined(FAIRY_ENABLE_ONNXRUNTIME)
        stats.onnx_runtime_enabled = true;
#else
        stats.onnx_runtime_enabled = false;
#endif
        stats.used_model_last_eval = used_model_last_eval_;
        stats.onnx_inference_attempts = onnx_inference_attempts_;
        stats.onnx_inference_successes = onnx_inference_successes_;
        stats.onnx_inference_fallbacks = onnx_inference_fallbacks_;
        return stats;
    }

    Evaluation Evaluator::evaluate(const engine::Board &board,
                                   const std::vector<engine::Move> &legal_moves) const
    {
        used_model_last_eval_ = false;

#if defined(FAIRY_ENABLE_ONNXRUNTIME)
        if (model_loaded_ && session_ != nullptr)
        {
            ++onnx_inference_attempts_;
            try
            {
                const auto inferred = session_->infer(board, legal_moves);
                if (!inferred.policy.empty())
                {
                    used_model_last_eval_ = true;
                    ++onnx_inference_successes_;
                    return inferred;
                }
            }
            catch (const std::exception &)
            {
                // Swallow and fallback deterministically.
            }

            ++onnx_inference_fallbacks_;
        }
#endif

        return fallback_evaluate(board, legal_moves);
    }

    Evaluation Evaluator::fallback_evaluate(const engine::Board &board,
                                            const std::vector<engine::Move> &legal_moves) const
    {
        Evaluation result;

        if (legal_moves.empty())
        {
            result.value = 0.0F;
            return result;
        }

        result.policy.resize(legal_moves.size(), 0.0F);
        float weight_sum = 0.0F;

        for (std::size_t i = 0; i < legal_moves.size(); ++i)
        {
            const auto &mv = legal_moves[i];

            float score = 1.0F;
            if (board.is_capture_move(mv))
            {
                score += 1.5F;
            }
            if (board.gives_check_move(mv))
            {
                score += 0.75F;
            }
            if (is_promotion_uci(mv.uci))
            {
                score += 2.0F;
            }

            score += 0.6F * center_bonus_from_uci(mv.uci);

            result.policy[i] = std::max(0.01F, score);
            weight_sum += result.policy[i];
        }

        if (weight_sum > 0.0F)
        {
            for (float &p : result.policy)
            {
                p /= weight_sum;
            }
        }

        result.value = fallback_material_value(board);
        return result;
    }

} // namespace fairy::nn
