#include "search/mcts.hpp"

#include <algorithm>
#include <chrono>
#include <deque>
#include <cmath>
#include <functional>
#include <limits>
#include <memory>
#include <random>
#include <unordered_map>
#include <utility>
#include <vector>

#include "nn/evaluator.hpp"

namespace fairy::search
{

    namespace
    {

        constexpr int kDefaultSimulationBudget = 256;
        constexpr int kMaxSimulationBudget = 1000000;
        constexpr int kMaxPlayoutDepth = 128;
        constexpr float kCpuct = 1.4F;
        constexpr int kMaxSearchDepthLimit = 256;

        struct Node
        {
            explicit Node(engine::Board pos) : position(std::move(pos)) {}

            engine::Board position;
            bool expanded = false;
            bool terminal = false;
            float terminal_value = 0.0F;
            int visits = 0;
            float value_sum = 0.0F;

            std::vector<engine::Move> legal_moves;
            std::vector<float> priors;
            std::vector<int> child_visits;
            std::vector<float> child_value_sums;
            std::vector<std::unique_ptr<Node>> children;
        };

        struct CachedEval
        {
            bool terminal = false;
            float terminal_value = 0.0F;
            float value = 0.0F;
            std::unordered_map<std::string, float> priors_by_move;
        };

        struct NodeStats
        {
            int visits = 0;
            float value_sum = 0.0F;
            std::unordered_map<std::string, std::pair<int, float>> edge_stats;
        };

        template <typename T>
        void bounded_store(std::unordered_map<std::uint64_t, T> &table,
                           std::deque<std::uint64_t> &insertion_order,
                           const std::uint64_t key,
                           T value,
                           const int max_entries,
                           int &evictions)
        {
            if (auto it = table.find(key); it != table.end())
            {
                it->second = std::move(value);
                return;
            }

            if (max_entries > 0)
            {
                while (static_cast<int>(table.size()) >= max_entries && !insertion_order.empty())
                {
                    const std::uint64_t old_key = insertion_order.front();
                    insertion_order.pop_front();
                    if (table.erase(old_key) > 0)
                    {
                        ++evictions;
                    }
                }
            }

            insertion_order.push_back(key);
            table.emplace(key, std::move(value));
        }

        NodeStats &get_or_create_node_stats(std::unordered_map<std::uint64_t, NodeStats> &table,
                                            std::deque<std::uint64_t> &insertion_order,
                                            const std::uint64_t key,
                                            const int max_entries,
                                            int &evictions)
        {
            if (auto it = table.find(key); it != table.end())
            {
                return it->second;
            }

            bounded_store(table, insertion_order, key, NodeStats{}, max_entries, evictions);
            return table.find(key)->second;
        }

        void apply_node_stats_to_node(Node &node,
                                      const NodeStats &stats,
                                      int &tt_node_hits)
        {
            ++tt_node_hits;
            node.visits = std::max(node.visits, stats.visits);
            node.value_sum = stats.value_sum;

            if (node.legal_moves.empty())
            {
                return;
            }

            for (std::size_t i = 0; i < node.legal_moves.size(); ++i)
            {
                const auto it = stats.edge_stats.find(node.legal_moves[i].uci);
                if (it == stats.edge_stats.end())
                {
                    continue;
                }

                node.child_visits[i] = std::max(node.child_visits[i], it->second.first);
                node.child_value_sums[i] = it->second.second;
            }
        }

        [[nodiscard]] std::vector<float> normalize_priors(const std::vector<float> &policy,
                                                          const std::size_t move_count)
        {
            if (move_count == 0)
            {
                return {};
            }

            std::vector<float> priors(move_count, 1.0F / static_cast<float>(move_count));
            if (policy.size() != move_count)
            {
                return priors;
            }

            float positive_sum = 0.0F;
            for (const float value : policy)
            {
                if (std::isfinite(value) && value > 0.0F)
                {
                    positive_sum += value;
                }
            }

            if (positive_sum > 0.0F)
            {
                for (std::size_t i = 0; i < move_count; ++i)
                {
                    const float value = policy[i];
                    priors[i] = (std::isfinite(value) && value > 0.0F) ? (value / positive_sum) : 0.0F;
                }
                return priors;
            }

            float max_value = -std::numeric_limits<float>::infinity();
            bool has_finite = false;
            for (const float value : policy)
            {
                if (std::isfinite(value))
                {
                    max_value = std::max(max_value, value);
                    has_finite = true;
                }
            }

            if (!has_finite)
            {
                return priors;
            }

            float softmax_sum = 0.0F;
            for (std::size_t i = 0; i < move_count; ++i)
            {
                const float value = std::isfinite(policy[i]) ? policy[i] : -std::numeric_limits<float>::infinity();
                const float shifted = std::clamp(value - max_value, -20.0F, 20.0F);
                priors[i] = std::exp(shifted);
                softmax_sum += priors[i];
            }

            if (softmax_sum <= 0.0F)
            {
                std::fill(priors.begin(), priors.end(), 1.0F / static_cast<float>(move_count));
                return priors;
            }

            for (float &prior : priors)
            {
                prior /= softmax_sum;
            }

            return priors;
        }

        [[nodiscard]] float expand_node(Node &node,
                                        nn::Evaluator &evaluator,
                                        std::unordered_map<std::uint64_t, CachedEval> &tt,
                                        std::deque<std::uint64_t> &tt_order,
                                        const int tt_max_entries,
                                        std::unordered_map<std::uint64_t, NodeStats> &node_tt,
                                        int &tt_hits,
                                        int &tt_stores,
                                        int &tt_eval_evictions,
                                        int &tt_node_hits)
        {
            if (node.expanded)
            {
                return node.terminal ? node.terminal_value : 0.0F;
            }

            const std::uint64_t hash = node.position.hash_key();

            if (const auto it = tt.find(hash); it != tt.end())
            {
                const CachedEval &cached = it->second;
                ++tt_hits;

                node.expanded = true;
                node.terminal = cached.terminal;
                node.terminal_value = cached.terminal_value;

                if (cached.terminal)
                {
                    node.legal_moves.clear();
                    node.priors.clear();
                    node.child_visits.clear();
                    node.child_value_sums.clear();
                    node.children.clear();
                    return node.terminal_value;
                }

                node.legal_moves = node.position.legal_moves();
                if (node.legal_moves.empty())
                {
                    node.terminal = true;
                    node.terminal_value = 0.0F;
                    return node.terminal_value;
                }

                node.priors.assign(node.legal_moves.size(), 0.0F);
                float sum = 0.0F;
                for (std::size_t i = 0; i < node.legal_moves.size(); ++i)
                {
                    const auto pit = cached.priors_by_move.find(node.legal_moves[i].uci);
                    if (pit != cached.priors_by_move.end() && pit->second > 0.0F)
                    {
                        node.priors[i] = pit->second;
                        sum += pit->second;
                    }
                }

                if (sum > 0.0F)
                {
                    for (float &p : node.priors)
                    {
                        p /= sum;
                    }
                }
                else
                {
                    std::fill(node.priors.begin(), node.priors.end(), 1.0F / static_cast<float>(node.priors.size()));
                }

                node.child_visits.assign(node.legal_moves.size(), 0);
                node.child_value_sums.assign(node.legal_moves.size(), 0.0F);
                node.children.resize(node.legal_moves.size());

                if (const auto nit = node_tt.find(hash); nit != node_tt.end())
                {
                    apply_node_stats_to_node(node, nit->second, tt_node_hits);
                }

                return std::clamp(cached.value, -1.0F, 1.0F);
            }

            if (const auto terminal_value = node.position.terminal_value_for_side_to_move(); terminal_value.has_value())
            {
                node.expanded = true;
                node.terminal = true;
                node.terminal_value = *terminal_value;
                node.legal_moves.clear();
                node.priors.clear();
                node.child_visits.clear();
                node.child_value_sums.clear();
                node.children.clear();

                CachedEval cached;
                cached.terminal = true;
                cached.terminal_value = node.terminal_value;
                bounded_store(tt, tt_order, hash, std::move(cached), tt_max_entries, tt_eval_evictions);
                ++tt_stores;
                return node.terminal_value;
            }

            node.legal_moves = node.position.legal_moves();
            node.expanded = true;
            if (node.legal_moves.empty())
            {
                node.terminal = true;
                node.terminal_value = 0.0F;
                return node.terminal_value;
            }

            const nn::Evaluation eval = evaluator.evaluate(node.position, node.legal_moves);
            node.priors = normalize_priors(eval.policy, node.legal_moves.size());
            node.child_visits.assign(node.legal_moves.size(), 0);
            node.child_value_sums.assign(node.legal_moves.size(), 0.0F);
            node.children.resize(node.legal_moves.size());
            node.terminal = false;

            if (const auto nit = node_tt.find(hash); nit != node_tt.end())
            {
                apply_node_stats_to_node(node, nit->second, tt_node_hits);
            }

            CachedEval cached;
            cached.terminal = false;
            cached.terminal_value = 0.0F;
            cached.value = std::clamp(eval.value, -1.0F, 1.0F);
            cached.priors_by_move.reserve(node.legal_moves.size());
            for (std::size_t i = 0; i < node.legal_moves.size() && i < node.priors.size(); ++i)
            {
                cached.priors_by_move.emplace(node.legal_moves[i].uci, node.priors[i]);
            }

            bounded_store(tt, tt_order, hash, std::move(cached), tt_max_entries, tt_eval_evictions);
            ++tt_stores;
            return std::clamp(eval.value, -1.0F, 1.0F);
        }

        [[nodiscard]] std::size_t select_child_index(const Node &node)
        {
            std::size_t best_index = 0;
            float best_score = -std::numeric_limits<float>::infinity();
            const float root_scale = std::sqrt(static_cast<float>(node.visits + 1));

            for (std::size_t i = 0; i < node.legal_moves.size(); ++i)
            {
                const int n = node.child_visits[i];
                const float child_mean = (n > 0) ? (node.child_value_sums[i] / static_cast<float>(n)) : 0.0F;
                const float q = -child_mean;
                const float u = kCpuct * node.priors[i] * root_scale / (1.0F + static_cast<float>(n));
                const float score = q + u;
                if (score > best_score)
                {
                    best_score = score;
                    best_index = i;
                }
            }

            return best_index;
        }

        [[nodiscard]] std::size_t select_best_root_index(const Node &root_node)
        {
            std::size_t best_index = 0;
            int best_visits = -1;
            float best_tie_break = -std::numeric_limits<float>::infinity();
            for (std::size_t i = 0; i < root_node.legal_moves.size(); ++i)
            {
                const int visits = root_node.child_visits[i];
                const float tie_break = root_node.priors[i];
                if (visits > best_visits || (visits == best_visits && tie_break > best_tie_break))
                {
                    best_visits = visits;
                    best_tie_break = tie_break;
                    best_index = i;
                }
            }
            return best_index;
        }

        [[nodiscard]] std::size_t select_best_pv_index(const Node &node)
        {
            std::size_t best_index = 0;
            int best_visits = -1;
            float best_tie_break = -std::numeric_limits<float>::infinity();
            for (std::size_t i = 0; i < node.legal_moves.size(); ++i)
            {
                const int visits = node.child_visits[i];
                const float tie_break = node.priors[i];
                if (visits > best_visits || (visits == best_visits && tie_break > best_tie_break))
                {
                    best_visits = visits;
                    best_tie_break = tie_break;
                    best_index = i;
                }
            }
            return best_index;
        }

        [[nodiscard]] std::vector<std::string> extract_principal_variation(const Node &root_node,
                                                                           const std::unordered_map<std::uint64_t, NodeStats> &node_tt,
                                                                           const std::unordered_map<std::uint64_t, CachedEval> &eval_tt,
                                                                           const int max_plies = 64)
        {
            std::vector<std::string> pv;
            pv.reserve(static_cast<std::size_t>(std::max(0, max_plies)));

            engine::Board pv_position = root_node.position;
            const Node *node = &root_node;
            int remaining = std::max(1, max_plies);
            while (remaining-- > 0)
            {
                std::string selected_move;
                std::size_t selected_index = std::numeric_limits<std::size_t>::max();

                if (node != nullptr && !node->legal_moves.empty())
                {
                    selected_index = select_best_pv_index(*node);
                    selected_move = node->legal_moves[selected_index].uci;
                }
                else
                {
                    const std::uint64_t hash = pv_position.hash_key();
                    const auto legal_moves = pv_position.legal_moves();
                    if (legal_moves.empty())
                    {
                        break;
                    }

                    int best_visits = -1;
                    float best_tie_break = -std::numeric_limits<float>::infinity();
                    if (const auto it = node_tt.find(hash);
                        it != node_tt.end() && !it->second.edge_stats.empty())
                    {
                        for (const auto &legal_move : legal_moves)
                        {
                            const auto edge_it = it->second.edge_stats.find(legal_move.uci);
                            if (edge_it == it->second.edge_stats.end())
                            {
                                continue;
                            }

                            const int visits = edge_it->second.first;
                            const float tie_break = edge_it->second.second;
                            if (visits > best_visits || (visits == best_visits && tie_break > best_tie_break))
                            {
                                best_visits = visits;
                                best_tie_break = tie_break;
                                selected_move = legal_move.uci;
                            }
                        }
                    }

                    if (selected_move.empty())
                    {
                        if (const auto eit = eval_tt.find(hash);
                            eit != eval_tt.end() && !eit->second.priors_by_move.empty())
                        {
                            float best_prior = -std::numeric_limits<float>::infinity();
                            for (const auto &legal_move : legal_moves)
                            {
                                const auto prior_it = eit->second.priors_by_move.find(legal_move.uci);
                                if (prior_it == eit->second.priors_by_move.end())
                                {
                                    continue;
                                }

                                const float prior = prior_it->second;
                                if (prior > best_prior)
                                {
                                    best_prior = prior;
                                    selected_move = legal_move.uci;
                                }
                            }
                        }
                    }

                    if (selected_move.empty())
                    {
                        break;
                    }
                }

                pv.push_back(selected_move);
                if (!pv_position.make_move(engine::Move{selected_move}))
                {
                    break;
                }

                if (node == nullptr || selected_index >= node->children.size() || !node->children[selected_index])
                {
                    node = nullptr;
                    continue;
                }

                node = node->children[selected_index].get();
                if (node->terminal)
                {
                    break;
                }
                if (!node->expanded)
                {
                    node = nullptr;
                }
            }

            return pv;
        }

        void apply_dirichlet_noise(std::vector<float> &priors,
                                   const float alpha,
                                   const float epsilon,
                                   std::mt19937_64 &rng)
        {
            if (priors.size() <= 1)
            {
                return;
            }

            const float eps = std::clamp(epsilon, 0.0F, 1.0F);
            const float a = std::max(1.0e-4F, alpha);
            if (eps <= 0.0F)
            {
                return;
            }

            std::gamma_distribution<float> gamma(a, 1.0F);
            std::vector<float> noise(priors.size(), 0.0F);
            float noise_sum = 0.0F;
            for (float &v : noise)
            {
                v = gamma(rng);
                noise_sum += v;
            }
            if (!(noise_sum > 0.0F))
            {
                return;
            }

            for (std::size_t i = 0; i < priors.size(); ++i)
            {
                const float n = noise[i] / noise_sum;
                priors[i] = (1.0F - eps) * priors[i] + eps * n;
            }
        }

        [[nodiscard]] std::size_t sample_root_index(const Node &root_node,
                                                    const float temperature,
                                                    std::mt19937_64 &rng)
        {
            if (root_node.legal_moves.empty())
            {
                return 0;
            }

            if (!(temperature > 0.0F))
            {
                return select_best_root_index(root_node);
            }

            const float inv_temp = 1.0F / std::max(1.0e-4F, temperature);
            std::vector<double> weights(root_node.legal_moves.size(), 0.0);

            int total_visits = 0;
            for (const int v : root_node.child_visits)
            {
                total_visits += v;
            }

            if (total_visits > 0)
            {
                for (std::size_t i = 0; i < root_node.child_visits.size(); ++i)
                {
                    const double base = static_cast<double>(std::max(0, root_node.child_visits[i]));
                    weights[i] = std::pow(base, static_cast<double>(inv_temp));
                }
            }
            else
            {
                for (std::size_t i = 0; i < root_node.priors.size(); ++i)
                {
                    const double base = static_cast<double>(std::max(0.0F, root_node.priors[i]));
                    weights[i] = std::pow(base, static_cast<double>(inv_temp));
                }
            }

            double sum = 0.0;
            for (const double w : weights)
            {
                sum += w;
            }
            if (!(sum > 0.0))
            {
                return select_best_root_index(root_node);
            }

            std::discrete_distribution<std::size_t> dist(weights.begin(), weights.end());
            return dist(rng);
        }

        [[nodiscard]] SearchResult build_result_from_root(const Node &root_node,
                                                          const std::unordered_map<std::uint64_t, NodeStats> &node_tt,
                                                          const std::unordered_map<std::uint64_t, CachedEval> &eval_tt,
                                                          const int simulations,
                                                          const int max_depth,
                                                          const int tt_hits,
                                                          const int tt_stores,
                                                          const int tt_node_hits,
                                                          const int tt_node_updates,
                                                          const int tt_eval_evictions,
                                                          const int tt_node_evictions)
        {
            SearchResult result;
            result.simulations = simulations;
            result.max_depth = max_depth;
            result.tt_hits = tt_hits;
            result.tt_stores = tt_stores;
            result.tt_node_hits = tt_node_hits;
            result.tt_node_updates = tt_node_updates;
            result.tt_eval_evictions = tt_eval_evictions;
            result.tt_node_evictions = tt_node_evictions;

            if (root_node.legal_moves.empty())
            {
                return result;
            }

            const std::size_t best_index = select_best_root_index(root_node);
            int total_visits = 0;
            for (std::size_t i = 0; i < root_node.legal_moves.size(); ++i)
            {
                const int visits = root_node.child_visits[i];
                total_visits += visits;
            }

            result.best_move = root_node.legal_moves[best_index];
            result.principal_variation = extract_principal_variation(root_node, node_tt, eval_tt);

            result.root_policy.reserve(root_node.legal_moves.size());
            if (total_visits > 0)
            {
                for (std::size_t i = 0; i < root_node.legal_moves.size(); ++i)
                {
                    const float p = static_cast<float>(root_node.child_visits[i]) /
                                    static_cast<float>(total_visits);
                    if (p > 0.0F)
                    {
                        result.root_policy.emplace_back(root_node.legal_moves[i].uci, p);
                    }
                }
            }
            else
            {
                for (std::size_t i = 0; i < root_node.legal_moves.size(); ++i)
                {
                    const float p = root_node.priors[i];
                    if (p > 0.0F)
                    {
                        result.root_policy.emplace_back(root_node.legal_moves[i].uci, p);
                    }
                }
            }

            return result;
        }

    } // namespace

    struct Mcts::PersistentCache
    {
        std::unordered_map<std::uint64_t, CachedEval> eval_tt;
        std::deque<std::uint64_t> eval_order;

        std::unordered_map<std::uint64_t, NodeStats> node_tt;
        std::deque<std::uint64_t> node_order;

        void clear()
        {
            eval_tt.clear();
            eval_order.clear();
            node_tt.clear();
            node_order.clear();
        }
    };

    Mcts::Mcts(nn::Evaluator &evaluator)
        : evaluator_(evaluator),
          cache_(std::make_unique<PersistentCache>())
    {
    }

    Mcts::~Mcts() = default;

    engine::Move Mcts::search(const engine::Board &root,
                              const std::atomic<bool> &should_stop)
    {
        return search_detailed(root, should_stop).best_move;
    }

    SearchResult Mcts::search_detailed(const engine::Board &root,
                                       const std::atomic<bool> &should_stop,
                                       const SearchLimits &limits,
                                       const std::function<void(const SearchResult &)> &on_progress)
    {
        SearchResult result;

        if (should_stop.load())
        {
            return result;
        }

        const auto legal = root.legal_moves();
        if (legal.empty())
        {
            return result;
        }

        const int simulation_budget = std::clamp(
            (limits.max_simulations > 0) ? limits.max_simulations : kDefaultSimulationBudget,
            1,
            kMaxSimulationBudget);
        const int depth_budget = std::clamp(
            (limits.max_depth > 0) ? limits.max_depth : kMaxPlayoutDepth,
            1,
            kMaxSearchDepthLimit);
        const int progress_interval = std::max(0, limits.progress_interval_simulations);
        const int tt_max_eval_entries = (limits.tt_max_eval_entries > 0)
                                            ? limits.tt_max_eval_entries
                                            : std::max(256, simulation_budget / 2);
        const int tt_max_node_entries = (limits.tt_max_node_entries > 0)
                                            ? limits.tt_max_node_entries
                                            : std::max(256, simulation_budget / 2);
        std::mt19937_64 rng;
        if (limits.rng_seed != 0)
        {
            rng.seed(limits.rng_seed);
        }
        else
        {
            std::random_device rd;
            const std::uint64_t seed = (static_cast<std::uint64_t>(rd()) << 32U) ^ static_cast<std::uint64_t>(rd());
            rng.seed(seed);
        }

        using Clock = std::chrono::steady_clock;
        const auto start_time = Clock::now();
        const bool use_time_limit = limits.max_time_ms > 0;
        const auto deadline = start_time + std::chrono::milliseconds(limits.max_time_ms > 0 ? limits.max_time_ms : 0);

        auto &tt = cache_->eval_tt;
        auto &tt_order = cache_->eval_order;
        auto &node_tt = cache_->node_tt;
        auto &node_tt_order = cache_->node_order;

        if (tt.bucket_count() < static_cast<std::size_t>(tt_max_eval_entries))
        {
            tt.reserve(static_cast<std::size_t>(tt_max_eval_entries));
        }
        if (node_tt.bucket_count() < static_cast<std::size_t>(tt_max_node_entries))
        {
            node_tt.reserve(static_cast<std::size_t>(tt_max_node_entries));
        }

        int tt_hits = 0;
        int tt_stores = 0;
        int tt_node_hits = 0;
        int tt_node_updates = 0;
        int tt_eval_evictions = 0;
        int tt_node_evictions = 0;

        Node root_node(root);
        float root_value = expand_node(
            root_node,
            evaluator_,
            tt,
            tt_order,
            tt_max_eval_entries,
            node_tt,
            tt_hits,
            tt_stores,
            tt_eval_evictions,
            tt_node_hits);
        if (limits.add_root_dirichlet_noise)
        {
            apply_dirichlet_noise(root_node.priors, limits.dirichlet_alpha, limits.dirichlet_epsilon, rng);
        }
        root_node.visits += 1;
        root_node.value_sum += root_value;

        for (int sim = 0; sim < simulation_budget; ++sim)
        {
            if (should_stop.load())
            {
                break;
            }
            if (use_time_limit && Clock::now() >= deadline)
            {
                break;
            }

            Node *node = &root_node;
            std::vector<Node *> path_nodes;
            std::vector<std::size_t> path_edges;
            path_nodes.push_back(node);

            float leaf_value = 0.0F;
            bool reached_leaf = false;
            int depth = 0;

            while (!reached_leaf && depth < depth_budget)
            {
                if (!node->expanded)
                {
                    leaf_value = expand_node(
                        *node,
                        evaluator_,
                        tt,
                        tt_order,
                        tt_max_eval_entries,
                        node_tt,
                        tt_hits,
                        tt_stores,
                        tt_eval_evictions,
                        tt_node_hits);
                    reached_leaf = true;
                    break;
                }

                if (node->terminal)
                {
                    leaf_value = node->terminal_value;
                    reached_leaf = true;
                    break;
                }

                const std::size_t edge_index = select_child_index(*node);
                if (!node->children[edge_index])
                {
                    engine::Board child_position = node->position;
                    if (!child_position.make_move(node->legal_moves[edge_index]))
                    {
                        leaf_value = 0.0F;
                        reached_leaf = true;
                        break;
                    }
                    node->children[edge_index] = std::make_unique<Node>(child_position);
                }

                path_edges.push_back(edge_index);
                node = node->children[edge_index].get();
                path_nodes.push_back(node);
                ++depth;
                result.max_depth = std::max(result.max_depth, depth);
            }

            if (!reached_leaf)
            {
                leaf_value = 0.0F;
            }

            float value = leaf_value;
            for (std::size_t i = path_nodes.size(); i-- > 0;)
            {
                Node *current = path_nodes[i];
                current->visits += 1;
                current->value_sum += value;

                {
                    auto &entry = get_or_create_node_stats(
                        node_tt,
                        node_tt_order,
                        current->position.hash_key(),
                        tt_max_node_entries,
                        tt_node_evictions);
                    entry.visits += 1;
                    entry.value_sum += value;
                    ++tt_node_updates;
                }

                if (i > 0)
                {
                    Node *parent = path_nodes[i - 1];
                    const std::size_t edge = path_edges[i - 1];
                    parent->child_visits[edge] += 1;
                    parent->child_value_sums[edge] += value;

                    auto &entry = get_or_create_node_stats(
                        node_tt,
                        node_tt_order,
                        parent->position.hash_key(),
                        tt_max_node_entries,
                        tt_node_evictions);
                    auto &edge_stat = entry.edge_stats[parent->legal_moves[edge].uci];
                    edge_stat.first += 1;
                    edge_stat.second += value;
                    ++tt_node_updates;
                }

                value = -value;
            }

            result.simulations = sim + 1;

            if (on_progress != nullptr &&
                progress_interval > 0 &&
                ((result.simulations % progress_interval) == 0))
            {
                on_progress(build_result_from_root(
                    root_node,
                    node_tt,
                    tt,
                    result.simulations,
                    result.max_depth,
                    tt_hits,
                    tt_stores,
                    tt_node_hits,
                    tt_node_updates,
                    tt_eval_evictions,
                    tt_node_evictions));
            }
        }

        SearchResult final_result = build_result_from_root(
            root_node,
            node_tt,
            tt,
            result.simulations,
            result.max_depth,
            tt_hits,
            tt_stores,
            tt_node_hits,
            tt_node_updates,
            tt_eval_evictions,
            tt_node_evictions);
        if (!root_node.legal_moves.empty() && limits.move_temperature > 0.0F)
        {
            const std::size_t sampled_index = sample_root_index(root_node, limits.move_temperature, rng);
            final_result.best_move = root_node.legal_moves[sampled_index];
        }

        return final_result;
    }

    void Mcts::clear_transposition_tables()
    {
        if (cache_ != nullptr)
        {
            cache_->clear();
        }
    }

} // namespace fairy::search
