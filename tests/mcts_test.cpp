#include <algorithm>
#include <atomic>
#include <cassert>
#include <cmath>
#include <unordered_map>
#include <vector>

#include "engine/board.hpp"
#include "nn/evaluator.hpp"
#include "search/mcts.hpp"

int main()
{
    fairy::engine::Board board;
    board.set_startpos();

    fairy::nn::Evaluator evaluator;
    fairy::search::Mcts mcts(evaluator);

    {
        std::atomic<bool> should_stop = true;
        const auto move = mcts.search(board, should_stop);
        assert(move.uci == "0000");
    }

    {
        std::atomic<bool> should_stop = false;
        const auto move = mcts.search(board, should_stop);
        const auto legal = board.legal_moves();

        assert(!move.uci.empty());
        assert(move.uci != "0000");

        const auto found = std::find_if(
            legal.begin(),
            legal.end(),
            [&move](const fairy::engine::Move &candidate)
            {
                return candidate.uci == move.uci;
            });
        assert(found != legal.end());
    }

    {
        std::atomic<bool> should_stop_a = false;
        std::atomic<bool> should_stop_b = false;

        const auto move_a = mcts.search(board, should_stop_a);
        const auto move_b = mcts.search(board, should_stop_b);

        assert(move_a.uci == move_b.uci);
    }

    {
        std::atomic<bool> should_stop = false;
        fairy::search::SearchLimits limits;
        limits.max_simulations = 64;

        const auto detailed = mcts.search_detailed(board, should_stop, limits);
        assert(!detailed.best_move.uci.empty());
        assert(detailed.best_move.uci != "0000");
        assert(!detailed.principal_variation.empty());
        assert(detailed.principal_variation.front() == detailed.best_move.uci);
        assert(detailed.principal_variation.size() >= 2);
        assert(detailed.simulations > 0);
        assert(!detailed.root_policy.empty());
        assert(detailed.tt_stores >= 0);
        assert(detailed.tt_hits >= 0);
        assert((detailed.tt_stores + detailed.tt_hits) > 0);
        assert(detailed.tt_node_updates > 0);
        assert(detailed.tt_node_hits >= 0);
        assert(detailed.tt_eval_evictions >= 0);
        assert(detailed.tt_node_evictions >= 0);

        float prob_sum = 0.0F;
        for (const auto &entry : detailed.root_policy)
        {
            assert(!entry.first.empty());
            assert(entry.second >= 0.0F);
            prob_sum += entry.second;
        }
        assert(std::fabs(prob_sum - 1.0F) < 1.0e-3F);

        for (const auto &pv_move : detailed.principal_variation)
        {
            assert(!pv_move.empty());
            assert(pv_move != "0000");
        }
    }

    {
        std::atomic<bool> should_stop = false;
        fairy::search::SearchLimits limits;
        limits.max_simulations = 1000000;
        limits.max_time_ms = 5;

        const auto detailed = mcts.search_detailed(board, should_stop, limits);
        assert(!detailed.best_move.uci.empty());
        assert(detailed.best_move.uci != "0000");
        assert(detailed.simulations > 0);
        assert(detailed.tt_stores >= 0);
        assert((detailed.tt_stores + detailed.tt_hits) > 0);
        assert(detailed.tt_node_updates > 0);
    }

    {
        std::atomic<bool> should_stop = false;
        fairy::search::SearchLimits limits;
        limits.max_simulations = 32;
        limits.max_depth = 4;
        limits.tt_max_eval_entries = 1;
        limits.tt_max_node_entries = 1;

        fairy::engine::Board b1;
        b1.set_startpos();

        fairy::engine::Board b2;
        b2.set_startpos();
        assert(b2.make_move(fairy::engine::Move{"e2e4"}));

        fairy::engine::Board b3;
        b3.set_startpos();
        assert(b3.make_move(fairy::engine::Move{"d2d4"}));

        [[maybe_unused]] const auto first = mcts.search_detailed(b1, should_stop, limits);
        const auto second = mcts.search_detailed(b2, should_stop, limits);
        const auto third = mcts.search_detailed(b3, should_stop, limits);

        assert(second.simulations > 0);
        assert(third.simulations > 0);
        assert(second.tt_eval_evictions > 0 || second.tt_node_evictions > 0 ||
               third.tt_eval_evictions > 0 || third.tt_node_evictions > 0);
    }

    {
        std::atomic<bool> should_stop = false;
        fairy::search::SearchLimits limits;
        limits.max_simulations = 80;
        limits.max_depth = 2;
        limits.progress_interval_simulations = 20;

        std::vector<int> progress_steps;
        const auto detailed = mcts.search_detailed(
            board,
            should_stop,
            limits,
            [&progress_steps](const fairy::search::SearchResult &progress)
            {
                progress_steps.push_back(progress.simulations);
            });

        assert(detailed.max_depth <= 2);
        assert(!progress_steps.empty());
        assert(progress_steps.front() == 20);
        assert(progress_steps.back() <= detailed.simulations);
    }

    {
        std::atomic<bool> should_stop = false;
        fairy::search::SearchLimits baseline_limits;
        baseline_limits.max_simulations = 128;
        const auto baseline = mcts.search_detailed(board, should_stop, baseline_limits);

        fairy::search::SearchLimits noisy_limits;
        noisy_limits.max_simulations = 128;
        noisy_limits.add_root_dirichlet_noise = true;
        noisy_limits.dirichlet_alpha = 0.3F;
        noisy_limits.dirichlet_epsilon = 0.25F;
        noisy_limits.rng_seed = 42;
        const auto noisy = mcts.search_detailed(board, should_stop, noisy_limits);

        assert(!baseline.root_policy.empty());
        assert(!noisy.root_policy.empty());

        std::unordered_map<std::string, float> baseline_map;
        baseline_map.reserve(baseline.root_policy.size());
        for (const auto &entry : baseline.root_policy)
        {
            baseline_map.emplace(entry.first, entry.second);
        }

        bool any_changed = false;
        for (const auto &entry : noisy.root_policy)
        {
            const auto it = baseline_map.find(entry.first);
            if (it == baseline_map.end())
            {
                continue;
            }

            if (std::fabs(it->second - entry.second) > 1.0e-6F)
            {
                any_changed = true;
                break;
            }
        }
        assert(any_changed);
    }

    {
        std::atomic<bool> should_stop = false;
        fairy::search::SearchLimits temp_limits;
        temp_limits.max_simulations = 128;
        temp_limits.move_temperature = 1.0F;
        temp_limits.rng_seed = 123456;

        const auto sampled_a = mcts.search_detailed(board, should_stop, temp_limits);
        const auto sampled_b = mcts.search_detailed(board, should_stop, temp_limits);
        assert(sampled_a.best_move.uci == sampled_b.best_move.uci);
    }

    {
        fairy::engine::Board terminal_board;
        const bool ok = terminal_board.set_fen("7k/6Q1/6K1/8/8/8/8/8 b - - 0 1");
        assert(ok);

        std::atomic<bool> should_stop = false;
        const auto detailed = mcts.search_detailed(terminal_board, should_stop);
        assert(detailed.best_move.uci == "0000");
        assert(detailed.simulations == 0);
    }

    {
        fairy::engine::Board terminal_board;
        const bool ok = terminal_board.set_fen("7k/5Q2/7K/8/8/8/8/8 b - - 0 1");
        assert(ok);

        std::atomic<bool> should_stop = false;
        const auto detailed = mcts.search_detailed(terminal_board, should_stop);
        assert(detailed.best_move.uci == "0000");
        assert(detailed.simulations == 0);
    }

    return 0;
}
