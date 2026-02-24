#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "engine/board.hpp"

namespace fairy::nn
{
    class Evaluator;
}

namespace fairy::search
{

    struct SearchLimits
    {
        int max_simulations = 256;
        int max_time_ms = 0;
        int max_depth = 0;
        int progress_interval_simulations = 0;
        bool add_root_dirichlet_noise = false;
        float dirichlet_alpha = 0.3F;
        float dirichlet_epsilon = 0.25F;
        float move_temperature = 0.0F;
        std::uint64_t rng_seed = 0;
        int tt_max_eval_entries = 0;
        int tt_max_node_entries = 0;
    };

    struct SearchResult
    {
        engine::Move best_move{"0000"};
        std::vector<std::string> principal_variation;
        std::vector<std::pair<std::string, float>> root_policy;
        int simulations = 0;
        int max_depth = 0;
        int tt_hits = 0;
        int tt_stores = 0;
        int tt_node_hits = 0;
        int tt_node_updates = 0;
        int tt_eval_evictions = 0;
        int tt_node_evictions = 0;
    };

    class Mcts
    {
    public:
        explicit Mcts(nn::Evaluator &evaluator);
        ~Mcts();

        [[nodiscard]] engine::Move search(const engine::Board &root,
                                          const std::atomic<bool> &should_stop);

        [[nodiscard]] SearchResult search_detailed(const engine::Board &root,
                                                   const std::atomic<bool> &should_stop,
                                                   const SearchLimits &limits = {},
                                                   const std::function<void(const SearchResult &)> &on_progress = nullptr);

        void clear_transposition_tables();

    private:
        struct PersistentCache;

        nn::Evaluator &evaluator_;
        std::unique_ptr<PersistentCache> cache_;
    };

} // namespace fairy::search
