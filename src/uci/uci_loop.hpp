#pragma once

#include <atomic>
#include <cstdint>
#include <istream>
#include <mutex>
#include <string>

#include "engine/board.hpp"
#include "nn/evaluator.hpp"
#include "search/mcts.hpp"
#include "training/selfplay_logger.hpp"

namespace fairy::uci
{

    class UciLoop
    {
    public:
        UciLoop();
        void run(std::istream &in, std::ostream &out);

    private:
        void handle_command(const std::string &line, std::ostream &out);
        void cmd_uci(std::ostream &out) const;
        void cmd_isready(std::ostream &out) const;
        void cmd_ucinewgame();
        void cmd_setoption(const std::string &args);
        void cmd_position(const std::string &args);
        void cmd_go(const std::string &args, std::ostream &out);
        void cmd_stop();
        void apply_selfplay_mode_preset(bool enabled);

        engine::Board board_;
        nn::Evaluator evaluator_;
        search::Mcts mcts_;
        training::SelfplayLogger selfplay_logger_;

        std::atomic<bool> should_stop_{false};
        mutable std::mutex state_mutex_;

        bool selfplay_log_enabled_ = false;
        std::string selfplay_log_path_;
        bool selfplay_mode_enabled_ = false;
        bool selfplay_root_noise_enabled_ = false;
        float selfplay_dirichlet_alpha_ = 0.3F;
        float selfplay_dirichlet_epsilon_ = 0.25F;
        float selfplay_temperature_ = 1.0F;
        int selfplay_temperature_plies_ = 20;
        std::uint64_t selfplay_seed_ = 0;
        std::string time_profile_ = "auto";
        int tt_max_eval_entries_ = 0;
        int tt_max_node_entries_ = 0;
        std::uint64_t game_counter_ = 1;
        int position_ply_ = 0;
    };

} // namespace fairy::uci
