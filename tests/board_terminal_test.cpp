#include <cassert>

#include "engine/board.hpp"

int main()
{
    fairy::engine::Board board;

    {
        // Black to move is checkmated.
        const bool ok = board.set_fen("7k/6Q1/6K1/8/8/8/8/8 b - - 0 1");
        assert(ok);
        assert(board.terminal_result_for_side_to_move() == fairy::engine::Board::TerminalResult::Lose);
        const auto value = board.terminal_value_for_side_to_move();
        assert(value.has_value());
        assert(*value == -1.0F);
    }

    {
        // Black to move is stalemated.
        const bool ok = board.set_fen("7k/5Q2/7K/8/8/8/8/8 b - - 0 1");
        assert(ok);
        assert(board.terminal_result_for_side_to_move() == fairy::engine::Board::TerminalResult::Draw);
        const auto value = board.terminal_value_for_side_to_move();
        assert(value.has_value());
        assert(*value == 0.0F);
    }

    {
        board.set_startpos();
        assert(board.terminal_result_for_side_to_move() == fairy::engine::Board::TerminalResult::Ongoing);
        const auto value = board.terminal_value_for_side_to_move();
        assert(!value.has_value());
    }

    return 0;
}
