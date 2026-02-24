#include <cassert>
#include <cmath>
#include <vector>

#include "engine/board.hpp"
#include "nn/evaluator.hpp"
#include "nn/policy_codec.hpp"

int main()
{
    using fairy::engine::Move;
    using fairy::nn::Evaluator;

    const std::vector<Move> legal_moves = {
        Move{"e2e4"},
        Move{"d2d4"},
        Move{"g1f3"},
    };

    {
        const std::vector<float> raw = {0.1F, 0.2F, 0.3F};
        const auto mapped = Evaluator::map_policy_to_legal_moves(raw, legal_moves);
        assert(mapped.size() == legal_moves.size());
        assert(mapped[0] == 0.1F);
        assert(mapped[1] == 0.2F);
        assert(mapped[2] == 0.3F);
    }

    {
        const std::vector<float> raw = {0.4F, -0.7F};
        const auto mapped_a = Evaluator::map_policy_to_legal_moves(raw, legal_moves);
        const auto mapped_b = Evaluator::map_policy_to_legal_moves(raw, legal_moves);
        assert(mapped_a.size() == legal_moves.size());
        assert(mapped_b.size() == legal_moves.size());

        // Deterministic mapping should always match across calls.
        for (std::size_t i = 0; i < mapped_a.size(); ++i)
        {
            assert(mapped_a[i] == mapped_b[i]);
            assert(mapped_a[i] == 0.4F || mapped_a[i] == -0.7F);
        }
    }

    {
        std::vector<float> raw(fairy::nn::policy::kPolicySize, -5.0F);

        const auto idx_e2e4 = fairy::nn::policy::move_to_index("e2e4");
        const auto idx_d2d4 = fairy::nn::policy::move_to_index("d2d4");
        const auto idx_g1f3 = fairy::nn::policy::move_to_index("g1f3");

        assert(idx_e2e4.has_value());
        assert(idx_d2d4.has_value());
        assert(idx_g1f3.has_value());

        raw[*idx_e2e4] = 0.11F;
        raw[*idx_d2d4] = 0.22F;
        raw[*idx_g1f3] = 0.33F;

        const auto mapped = Evaluator::map_policy_to_legal_moves(raw, legal_moves);
        assert(mapped.size() == legal_moves.size());
        assert(mapped[0] == 0.11F);
        assert(mapped[1] == 0.22F);
        assert(mapped[2] == 0.33F);
    }

    {
        const std::vector<float> raw;
        const auto mapped = Evaluator::map_policy_to_legal_moves(raw, legal_moves);
        assert(mapped.size() == legal_moves.size());
        for (const float v : mapped)
        {
            assert(v == -1.0F);
        }
    }

    {
        fairy::engine::Board board;
        board.set_startpos();

        Evaluator eval;
        const auto legal = board.legal_moves();
        const auto out = eval.evaluate(board, legal);

        assert(out.policy.size() == legal.size());
        assert(out.value >= -1.0F && out.value <= 1.0F);

        std::size_t idx_e2e4 = legal.size();
        std::size_t idx_a2a3 = legal.size();
        float sum = 0.0F;
        for (std::size_t i = 0; i < legal.size(); ++i)
        {
            if (legal[i].uci == "e2e4")
            {
                idx_e2e4 = i;
            }
            if (legal[i].uci == "a2a3")
            {
                idx_a2a3 = i;
            }

            assert(out.policy[i] >= 0.0F);
            sum += out.policy[i];
        }

        assert(std::fabs(sum - 1.0F) < 1.0e-3F);
        if (idx_e2e4 < legal.size() && idx_a2a3 < legal.size())
        {
            assert(out.policy[idx_e2e4] > out.policy[idx_a2a3]);
        }
    }

    return 0;
}
