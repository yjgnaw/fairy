#include <cassert>
#include <cstdint>

#include "chess.hpp"
#include "engine/board.hpp"

namespace
{

    uint64_t perft(chess::Board &board, const int depth)
    {
        chess::Movelist moves;
        chess::movegen::legalmoves(moves, board);

        if (depth == 1)
        {
            return static_cast<uint64_t>(moves.size());
        }

        uint64_t nodes = 0;
        for (const auto &move : moves)
        {
            board.makeMove(move);
            nodes += perft(board, depth - 1);
            board.unmakeMove(move);
        }

        return nodes;
    }

} // namespace

int main()
{
    // External library verification against canonical startpos perft numbers.
    chess::Board board(chess::constants::STARTPOS);
    assert(perft(board, 1) == 20ULL);
    assert(perft(board, 2) == 400ULL);
    assert(perft(board, 3) == 8902ULL);

    // Engine wrapper sanity with real move generation.
    fairy::engine::Board wrapped;
    wrapped.set_startpos();
    const auto start_moves = wrapped.legal_moves();
    assert(start_moves.size() == 20U);

    const bool move_ok = wrapped.make_move(fairy::engine::Move{"e2e4"});
    assert(move_ok);
    const auto after_e4_moves = wrapped.legal_moves();
    assert(after_e4_moves.size() == 20U);

    return 0;
}
