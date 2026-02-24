#include "uci/uci_loop.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace
{

    constexpr int kUciInfoHeartbeatMs = 500;
    constexpr int kUciInfoSignificantMinGapMs = 120;

    struct InfoEmitState
    {
        bool has_emitted = false;
        int last_depth = -1;
        std::string last_best_move;
        std::string last_pv_head;
        std::chrono::steady_clock::time_point last_emit_time{};
    };

    [[nodiscard]] std::optional<std::string> extract_option_value(const std::string &args,
                                                                  const std::string &option_name)
    {
        const std::string name_token = "name " + option_name;
        const auto name_pos = args.find(name_token);
        if (name_pos == std::string::npos)
        {
            return std::nullopt;
        }

        const auto value_pos = args.find(" value ", name_pos + name_token.size());
        if (value_pos == std::string::npos)
        {
            return std::string{};
        }

        std::string value = args.substr(value_pos + 7);
        while (!value.empty() && value.front() == ' ')
        {
            value.erase(value.begin());
        }
        return value;
    }

    [[nodiscard]] bool parse_bool_option(std::string value)
    {
        std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c)
                       { return static_cast<char>(std::tolower(c)); });
        return value == "true" || value == "1" || value == "on" || value == "yes";
    }

    struct GoTimeSettings
    {
        int movetime_ms = -1;
        int wtime_ms = -1;
        int btime_ms = -1;
        int winc_ms = 0;
        int binc_ms = 0;
        int movestogo = -1;
        int nodes = -1;
        int depth = -1;
    };

    struct TimeProfilePreset
    {
        int mtg = 30;
        double safety_pct = 0.02;
        int safety_min_ms = 20;
        double inc_factor = 0.50;
        double max_spend_frac = 0.30;
    };

    [[nodiscard]] std::string normalize_profile_name(std::string value)
    {
        std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c)
                       { return static_cast<char>(std::tolower(c)); });
        if (value == "bullet" || value == "blitz" || value == "rapid" || value == "classical" || value == "auto")
        {
            return value;
        }
        return "auto";
    }

    [[nodiscard]] TimeProfilePreset preset_for_name(const std::string &name)
    {
        if (name == "bullet")
        {
            return {.mtg = 20, .safety_pct = 0.015, .safety_min_ms = 15, .inc_factor = 0.70, .max_spend_frac = 0.35};
        }
        if (name == "blitz")
        {
            return {.mtg = 30, .safety_pct = 0.020, .safety_min_ms = 20, .inc_factor = 0.50, .max_spend_frac = 0.30};
        }
        if (name == "rapid")
        {
            return {.mtg = 35, .safety_pct = 0.025, .safety_min_ms = 30, .inc_factor = 0.40, .max_spend_frac = 0.25};
        }
        if (name == "classical")
        {
            return {.mtg = 40, .safety_pct = 0.030, .safety_min_ms = 50, .inc_factor = 0.30, .max_spend_frac = 0.20};
        }
        return {.mtg = 30, .safety_pct = 0.020, .safety_min_ms = 20, .inc_factor = 0.50, .max_spend_frac = 0.30};
    }

    [[nodiscard]] std::string auto_profile_name_for_remaining(const int remaining_ms)
    {
        if (remaining_ms <= 60'000)
        {
            return "bullet";
        }
        if (remaining_ms <= 300'000)
        {
            return "blitz";
        }
        if (remaining_ms <= 1'800'000)
        {
            return "rapid";
        }
        return "classical";
    }

    [[nodiscard]] std::optional<int> parse_int_token(const std::string &text)
    {
        try
        {
            std::size_t consumed = 0;
            const int value = std::stoi(text, &consumed);
            if (consumed != text.size())
            {
                return std::nullopt;
            }
            return value;
        }
        catch (const std::exception &)
        {
            return std::nullopt;
        }
    }

    [[nodiscard]] std::optional<std::uint64_t> parse_u64_token(const std::string &text)
    {
        try
        {
            std::size_t consumed = 0;
            const auto value = std::stoull(text, &consumed);
            if (consumed != text.size())
            {
                return std::nullopt;
            }
            return static_cast<std::uint64_t>(value);
        }
        catch (const std::exception &)
        {
            return std::nullopt;
        }
    }

    [[nodiscard]] std::optional<float> parse_float_token(const std::string &text)
    {
        try
        {
            std::size_t consumed = 0;
            const float value = std::stof(text, &consumed);
            if (consumed != text.size())
            {
                return std::nullopt;
            }
            return value;
        }
        catch (const std::exception &)
        {
            return std::nullopt;
        }
    }

    [[nodiscard]] GoTimeSettings parse_go_time_settings(const std::string &args)
    {
        GoTimeSettings settings;
        std::istringstream stream(args);
        std::vector<std::string> tokens;
        std::string token;
        while (stream >> token)
        {
            tokens.push_back(token);
        }

        for (std::size_t i = 0; i + 1 < tokens.size(); ++i)
        {
            const auto &key = tokens[i];
            const auto parsed = parse_int_token(tokens[i + 1]);
            if (!parsed.has_value())
            {
                continue;
            }

            const int value = *parsed;
            if (key == "movetime")
            {
                settings.movetime_ms = std::max(0, value);
                ++i;
            }
            else if (key == "wtime")
            {
                settings.wtime_ms = std::max(0, value);
                ++i;
            }
            else if (key == "btime")
            {
                settings.btime_ms = std::max(0, value);
                ++i;
            }
            else if (key == "winc")
            {
                settings.winc_ms = std::max(0, value);
                ++i;
            }
            else if (key == "binc")
            {
                settings.binc_ms = std::max(0, value);
                ++i;
            }
            else if (key == "movestogo")
            {
                settings.movestogo = std::max(1, value);
                ++i;
            }
            else if (key == "nodes")
            {
                settings.nodes = std::max(1, value);
                ++i;
            }
            else if (key == "depth")
            {
                settings.depth = std::max(1, value);
                ++i;
            }
        }
        return settings;
    }

    [[nodiscard]] fairy::search::SearchLimits compute_search_limits(const GoTimeSettings &settings,
                                                                    const bool white_to_move,
                                                                    const std::string &configured_profile,
                                                                    std::string &applied_profile)
    {
        fairy::search::SearchLimits limits;

        if (settings.nodes > 0)
        {
            limits.max_simulations = settings.nodes;
        }

        if (settings.depth > 0)
        {
            limits.max_depth = settings.depth;
        }

        limits.progress_interval_simulations = 64;

        if (settings.movetime_ms >= 0)
        {
            limits.max_time_ms = std::max(1, settings.movetime_ms);
            applied_profile = "movetime";
            if (settings.nodes <= 0)
            {
                limits.max_simulations = 1000000;
            }
            return limits;
        }

        const int remaining = white_to_move ? settings.wtime_ms : settings.btime_ms;
        const int increment = white_to_move ? settings.winc_ms : settings.binc_ms;
        if (remaining > 0)
        {
            const std::string normalized_profile = normalize_profile_name(configured_profile);
            applied_profile = (normalized_profile == "auto")
                                  ? auto_profile_name_for_remaining(remaining)
                                  : normalized_profile;
            const TimeProfilePreset preset = preset_for_name(applied_profile);

            const int mtg = (settings.movestogo > 0) ? settings.movestogo : preset.mtg;
            const int safety = std::max(
                preset.safety_min_ms,
                static_cast<int>(static_cast<double>(remaining) * preset.safety_pct));

            int allocated = (remaining - safety) / std::max(1, mtg);
            allocated += static_cast<int>(static_cast<double>(increment) * preset.inc_factor);

            const int max_spend = static_cast<int>(
                static_cast<double>(std::max(1, remaining - safety)) * preset.max_spend_frac);
            allocated = std::min(allocated, std::max(1, max_spend));
            allocated = std::clamp(allocated, 1, 10000);

            limits.max_time_ms = allocated;
            if (settings.nodes <= 0)
            {
                limits.max_simulations = 1000000;
            }
        }
        else
        {
            applied_profile = "none";
        }

        return limits;
    }

    void emit_info_line(std::ostream &out,
                        const fairy::search::SearchResult &search_result,
                        const int score_cp,
                        const std::chrono::steady_clock::time_point &start_time)
    {
        const auto now = std::chrono::steady_clock::now();
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - start_time);
        const std::int64_t time_ms = std::max<std::int64_t>(0, elapsed.count());
        const std::int64_t nodes = std::max<std::int64_t>(0, search_result.simulations);
        const std::int64_t nps = (time_ms > 0) ? (nodes * 1000 / time_ms) : 0;
        const int depth = std::max(0, search_result.max_depth);

        out << "info depth " << depth
            << " seldepth " << depth
            << " nodes " << nodes
            << " nps " << nps
            << " time " << time_ms
            << " score cp " << score_cp;
        if (!search_result.principal_variation.empty())
        {
            out << " pv";
            for (const auto &mv : search_result.principal_variation)
            {
                if (!mv.empty() && mv != "0000")
                {
                    out << ' ' << mv;
                }
            }
        }
        else if (!search_result.best_move.uci.empty() && search_result.best_move.uci != "0000")
        {
            out << " pv " << search_result.best_move.uci;
        }
        out << "\n";
    }

    [[nodiscard]] bool should_emit_info_line(const fairy::search::SearchResult &search_result,
                                             const std::chrono::steady_clock::time_point &now,
                                             InfoEmitState &state)
    {
        const int depth = std::max(0, search_result.max_depth);
        const std::string best_move = search_result.best_move.uci;
        const std::string pv_head = !search_result.principal_variation.empty()
                                        ? search_result.principal_variation.front()
                                        : best_move;

        if (!state.has_emitted)
        {
            state.has_emitted = true;
            state.last_depth = depth;
            state.last_best_move = best_move;
            state.last_pv_head = pv_head;
            state.last_emit_time = now;
            return true;
        }

        const bool significant_change =
            depth != state.last_depth ||
            best_move != state.last_best_move ||
            pv_head != state.last_pv_head;

        const auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(now - state.last_emit_time).count();
        const bool heartbeat_due = elapsed_ms >= kUciInfoHeartbeatMs;

        if (heartbeat_due)
        {
            state.last_depth = depth;
            state.last_best_move = best_move;
            state.last_pv_head = pv_head;
            state.last_emit_time = now;
            return true;
        }

        const bool significant_due = significant_change && (elapsed_ms >= kUciInfoSignificantMinGapMs);
        if (significant_due)
        {
            state.last_depth = depth;
            state.last_best_move = best_move;
            state.last_pv_head = pv_head;
            state.last_emit_time = now;
            return true;
        }

        return false;
    }

    [[nodiscard]] std::string build_limit_source(const GoTimeSettings &settings)
    {
        std::string source = "default";
        if (settings.movetime_ms >= 0)
        {
            source = "movetime";
        }
        else if (settings.wtime_ms >= 0 || settings.btime_ms >= 0)
        {
            source = "clock";
        }

        if (settings.nodes > 0)
        {
            source += "+nodes";
        }
        if (settings.depth > 0)
        {
            source += "+depth";
        }

        return source;
    }

} // namespace

namespace fairy::uci
{

    UciLoop::UciLoop() : mcts_(evaluator_) {}

    void UciLoop::run(std::istream &in, std::ostream &out)
    {
        std::string line;
        while (std::getline(in, line))
        {
            handle_command(line, out);
            if (line == "quit")
            {
                break;
            }
        }
    }

    void UciLoop::handle_command(const std::string &line, std::ostream &out)
    {
        std::istringstream stream(line);
        std::string token;
        stream >> token;

        if (token == "uci")
        {
            cmd_uci(out);
        }
        else if (token == "isready")
        {
            cmd_isready(out);
        }
        else if (token == "ucinewgame")
        {
            cmd_ucinewgame();
        }
        else if (token == "setoption")
        {
            std::string args;
            std::getline(stream, args);
            cmd_setoption(args);
        }
        else if (token == "position")
        {
            std::string args;
            std::getline(stream, args);
            cmd_position(args);
        }
        else if (token == "go")
        {
            std::string args;
            std::getline(stream, args);
            cmd_go(args, out);
        }
        else if (token == "stop")
        {
            cmd_stop();
        }
        else if (token == "quit")
        {
            cmd_stop();
        }
    }

    void UciLoop::cmd_uci(std::ostream &out) const
    {
        out << "id name FairyMCTS\n";
        out << "id author You+Copilot\n";
        out << "option name ModelPath type string default \n";
        out << "option name SelfplayMode type check default false\n";
        out << "option name SelfplayLogEnabled type check default false\n";
        out << "option name SelfplayLogPath type string default \n";
        out << "option name SelfplayRootNoise type check default false\n";
        out << "option name SelfplayDirichletAlpha type string default 0.3\n";
        out << "option name SelfplayDirichletEpsilon type string default 0.25\n";
        out << "option name SelfplayTemperature type string default 1.0\n";
        out << "option name SelfplayTemperaturePlies type spin default 20 min 0 max 200\n";
        out << "option name SelfplaySeed type string default 0\n";
        out << "option name TimeProfile type combo default auto var auto var bullet var blitz var rapid var classical\n";
        out << "option name TTMaxEvalEntries type spin default 0 min 0 max 10000000\n";
        out << "option name TTMaxNodeEntries type spin default 0 min 0 max 10000000\n";
        out << "option name ClearTT type button\n";
        out << "uciok\n";
    }

    void UciLoop::cmd_isready(std::ostream &out) const
    {
        out << "readyok\n";
    }

    void UciLoop::cmd_ucinewgame()
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        board_.set_startpos();
        mcts_.clear_transposition_tables();
        should_stop_.store(false);
        ++game_counter_;
        position_ply_ = 0;
    }

    void UciLoop::cmd_setoption(const std::string &args)
    {
        std::lock_guard<std::mutex> lock(state_mutex_);

        if (const auto selfplay_mode_value = extract_option_value(args, "SelfplayMode"); selfplay_mode_value.has_value())
        {
            apply_selfplay_mode_preset(parse_bool_option(*selfplay_mode_value));
            return;
        }

        if (const auto clear_tt_value = extract_option_value(args, "ClearTT"); clear_tt_value.has_value())
        {
            mcts_.clear_transposition_tables();
            return;
        }

        if (const auto model_value = extract_option_value(args, "ModelPath"); model_value.has_value())
        {
            [[maybe_unused]] const bool loaded = evaluator_.load_model(*model_value);
            return;
        }

        if (const auto log_enabled_value = extract_option_value(args, "SelfplayLogEnabled"); log_enabled_value.has_value())
        {
            selfplay_log_enabled_ = parse_bool_option(*log_enabled_value);
            return;
        }

        if (const auto log_path_value = extract_option_value(args, "SelfplayLogPath"); log_path_value.has_value())
        {
            selfplay_log_path_ = *log_path_value;
            return;
        }

        if (const auto noise_value = extract_option_value(args, "SelfplayRootNoise"); noise_value.has_value())
        {
            selfplay_root_noise_enabled_ = parse_bool_option(*noise_value);
            return;
        }

        if (const auto alpha_value = extract_option_value(args, "SelfplayDirichletAlpha"); alpha_value.has_value())
        {
            if (const auto parsed = parse_float_token(*alpha_value); parsed.has_value())
            {
                selfplay_dirichlet_alpha_ = std::max(0.01F, *parsed);
            }
            return;
        }

        if (const auto eps_value = extract_option_value(args, "SelfplayDirichletEpsilon"); eps_value.has_value())
        {
            if (const auto parsed = parse_float_token(*eps_value); parsed.has_value())
            {
                selfplay_dirichlet_epsilon_ = std::clamp(*parsed, 0.0F, 1.0F);
            }
            return;
        }

        if (const auto temp_value = extract_option_value(args, "SelfplayTemperature"); temp_value.has_value())
        {
            if (const auto parsed = parse_float_token(*temp_value); parsed.has_value())
            {
                selfplay_temperature_ = std::max(0.0F, *parsed);
            }
            return;
        }

        if (const auto temp_plies_value = extract_option_value(args, "SelfplayTemperaturePlies"); temp_plies_value.has_value())
        {
            if (const auto parsed = parse_int_token(*temp_plies_value); parsed.has_value())
            {
                selfplay_temperature_plies_ = std::max(0, *parsed);
            }
            return;
        }

        if (const auto seed_value = extract_option_value(args, "SelfplaySeed"); seed_value.has_value())
        {
            if (const auto parsed = parse_u64_token(*seed_value); parsed.has_value())
            {
                selfplay_seed_ = *parsed;
            }
            return;
        }

        if (const auto profile_value = extract_option_value(args, "TimeProfile"); profile_value.has_value())
        {
            time_profile_ = normalize_profile_name(*profile_value);
            return;
        }

        if (const auto tt_eval_value = extract_option_value(args, "TTMaxEvalEntries"); tt_eval_value.has_value())
        {
            if (const auto parsed = parse_int_token(*tt_eval_value); parsed.has_value())
            {
                tt_max_eval_entries_ = std::max(0, *parsed);
            }
            return;
        }

        if (const auto tt_node_value = extract_option_value(args, "TTMaxNodeEntries"); tt_node_value.has_value())
        {
            if (const auto parsed = parse_int_token(*tt_node_value); parsed.has_value())
            {
                tt_max_node_entries_ = std::max(0, *parsed);
            }
            return;
        }
    }

    void UciLoop::cmd_position(const std::string &args)
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        std::istringstream stream(args);
        std::string token;
        stream >> token;
        int ply = 0;

        if (token == "startpos")
        {
            board_.set_startpos();
        }
        else if (token == "fen")
        {
            std::string fen;
            std::string part;
            for (int i = 0; i < 6 && (stream >> part); ++i)
            {
                if (!fen.empty())
                {
                    fen += ' ';
                }
                fen += part;
            }
            board_.set_fen(fen);
        }

        std::string moves_token;
        stream >> moves_token;
        if (moves_token == "moves")
        {
            std::string mv;
            while (stream >> mv)
            {
                if (!board_.make_move(engine::Move{mv}))
                {
                    break;
                }
                ++ply;
            }
        }

        position_ply_ = ply;
    }

    void UciLoop::cmd_go(const std::string &args, std::ostream &out)
    {
        should_stop_.store(false);

        const auto go_start = std::chrono::steady_clock::now();

        engine::Move best;
        search::SearchResult search_result;
        int score_cp = 0;
        std::optional<training::SelfplayRecord> log_record;
        std::string log_path;
        bool do_log = false;
        InfoEmitState info_emit_state;
        {
            std::lock_guard<std::mutex> lock(state_mutex_);
            const auto legal = board_.legal_moves();
            const auto eval = evaluator_.evaluate(board_, legal);
            const auto eval_stats = evaluator_.get_stats();
            score_cp = static_cast<int>(std::lround(std::clamp(eval.value, -1.0F, 1.0F) * 400.0F));

            const GoTimeSettings go_settings = parse_go_time_settings(args);
            std::string applied_time_profile;
            search::SearchLimits limits = compute_search_limits(
                go_settings,
                board_.side_to_move_is_white(),
                time_profile_,
                applied_time_profile);
            limits.tt_max_eval_entries = tt_max_eval_entries_;
            limits.tt_max_node_entries = tt_max_node_entries_;
            if (selfplay_log_enabled_)
            {
                limits.add_root_dirichlet_noise = selfplay_root_noise_enabled_;
                limits.dirichlet_alpha = selfplay_dirichlet_alpha_;
                limits.dirichlet_epsilon = selfplay_dirichlet_epsilon_;
                if (position_ply_ < selfplay_temperature_plies_)
                {
                    limits.move_temperature = selfplay_temperature_;
                }
                else
                {
                    limits.move_temperature = 0.0F;
                }

                if (selfplay_seed_ != 0)
                {
                    limits.rng_seed = selfplay_seed_ ^
                                      (game_counter_ * 0x9e3779b97f4a7c15ULL) ^
                                      static_cast<std::uint64_t>(std::max(0, position_ply_));
                }
            }

            out << "info string limits"
                << " source=" << build_limit_source(go_settings)
                << " nodes=" << limits.max_simulations
                << " depth=" << limits.max_depth
                << " time_ms=" << limits.max_time_ms
                << " movestogo=" << go_settings.movestogo
                << " time_profile=" << time_profile_
                << " applied_time_profile=" << applied_time_profile
                << " progress_every=" << limits.progress_interval_simulations
                << " tt_eval_max=" << limits.tt_max_eval_entries
                << " tt_node_max=" << limits.tt_max_node_entries
                << "\n";

            out << "info string selfplay"
                << " mode=" << (selfplay_mode_enabled_ ? "on" : "off")
                << " log=" << (selfplay_log_enabled_ ? "on" : "off")
                << " noise=" << (limits.add_root_dirichlet_noise ? "on" : "off")
                << " alpha=" << limits.dirichlet_alpha
                << " epsilon=" << limits.dirichlet_epsilon
                << " temp=" << limits.move_temperature
                << " temp_plies=" << selfplay_temperature_plies_
                << " seed=" << selfplay_seed_
                << "\n";

            out << "info string eval"
                << " backend=" << (eval_stats.used_model_last_eval ? "onnx" : "fallback")
                << " model_loaded=" << (eval_stats.model_loaded ? "1" : "0")
                << " onnx_enabled=" << (eval_stats.onnx_runtime_enabled ? "1" : "0")
                << " attempts=" << eval_stats.onnx_inference_attempts
                << " successes=" << eval_stats.onnx_inference_successes
                << " fallbacks=" << eval_stats.onnx_inference_fallbacks
                << "\n";

            search_result = mcts_.search_detailed(
                board_,
                should_stop_,
                limits,
                [&](const search::SearchResult &progress)
                {
                    const auto now = std::chrono::steady_clock::now();
                    if (should_emit_info_line(progress, now, info_emit_state))
                    {
                        emit_info_line(out, progress, score_cp, go_start);
                    }
                });
            best = search_result.best_move;

            do_log = selfplay_log_enabled_ && !selfplay_log_path_.empty() && !legal.empty();
            if (do_log)
            {
                training::SelfplayRecord rec;
                rec.game_id = "g" + std::to_string(game_counter_);
                rec.ply = position_ply_;
                rec.fen = board_.fen();
                rec.score_cp = score_cp;
                rec.result = 0.5F;

                rec.policy.reserve(search_result.root_policy.size());
                for (const auto &entry : search_result.root_policy)
                {
                    if (entry.second > 0.0F)
                    {
                        rec.policy.emplace_back(entry.first, entry.second);
                    }
                }

                if (rec.policy.empty() && !best.uci.empty() && best.uci != "0000")
                {
                    rec.policy.emplace_back(best.uci, 1.0F);
                }

                log_record = rec;
                log_path = selfplay_log_path_;
            }
        }

        if (do_log && log_record.has_value())
        {
            [[maybe_unused]] const bool logged = selfplay_logger_.append_jsonl(log_path, *log_record);
        }

        out << "info string tt hits=" << search_result.tt_hits
            << " stores=" << search_result.tt_stores
            << " node_hits=" << search_result.tt_node_hits
            << " node_updates=" << search_result.tt_node_updates
            << " eval_evictions=" << search_result.tt_eval_evictions
            << " node_evictions=" << search_result.tt_node_evictions
            << "\n";

        emit_info_line(out, search_result, score_cp, go_start);

        if (best.uci.empty())
        {
            out << "bestmove 0000\n";
            return;
        }

        out << "bestmove " << best.uci << "\n";
    }

    void UciLoop::cmd_stop()
    {
        should_stop_.store(true);
    }

    void UciLoop::apply_selfplay_mode_preset(const bool enabled)
    {
        selfplay_mode_enabled_ = enabled;
        if (enabled)
        {
            selfplay_log_enabled_ = true;
            selfplay_root_noise_enabled_ = true;
            selfplay_dirichlet_alpha_ = 0.3F;
            selfplay_dirichlet_epsilon_ = 0.25F;
            selfplay_temperature_ = 1.0F;
            selfplay_temperature_plies_ = 20;
        }
        else
        {
            selfplay_root_noise_enabled_ = false;
            selfplay_temperature_ = 0.0F;
            selfplay_temperature_plies_ = 0;
        }
    }

} // namespace fairy::uci
