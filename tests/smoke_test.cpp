#include <cassert>
#include <atomic>

#include "engine/board.hpp"
#include "nn/evaluator.hpp"
#include "search/mcts.hpp"

int main()
{
    fairy::engine::Board board;
    board.set_startpos();

    fairy::nn::Evaluator eval;
    fairy::search::Mcts mcts(eval);

    std::atomic<bool> stop = false;
    const auto move = mcts.search(board, stop);

    assert(!move.uci.empty());
    assert(move.uci != "0000");

    return 0;
}
