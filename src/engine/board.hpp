#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "chess.hpp"

namespace fairy::engine
{

    struct Move
    {
        std::string uci;
    };

    class Board
    {
    public:
        enum class TerminalResult
        {
            Win,
            Lose,
            Draw,
            Ongoing
        };

        static constexpr const char *kStartFEN =
            "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

        Board();

        void set_startpos();
        bool set_fen(const std::string &fen);
        [[nodiscard]] std::string fen() const;

        [[nodiscard]] std::vector<Move> legal_moves() const;
        [[nodiscard]] bool make_move(const Move &move);
        [[nodiscard]] bool is_capture_move(const Move &move) const;
        [[nodiscard]] bool gives_check_move(const Move &move) const;

        [[nodiscard]] bool side_to_move_is_white() const;
        [[nodiscard]] TerminalResult terminal_result_for_side_to_move() const;
        [[nodiscard]] std::optional<float> terminal_value_for_side_to_move() const;
        [[nodiscard]] std::uint64_t hash_key() const;

    private:
        chess::Board board_;
    };

} // namespace fairy::engine
