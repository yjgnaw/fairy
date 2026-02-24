#include "engine/board.hpp"

#include <algorithm>

namespace fairy::engine
{

    Board::Board() : board_(kStartFEN) {}

    void Board::set_startpos()
    {
        board_ = chess::Board(kStartFEN);
    }

    bool Board::set_fen(const std::string &fen)
    {
        return board_.setFen(fen);
    }

    std::string Board::fen() const
    {
        return board_.getFen(true);
    }

    std::vector<Move> Board::legal_moves() const
    {
        chess::Movelist move_list;
        chess::movegen::legalmoves(move_list, board_);

        std::vector<Move> moves;
        moves.reserve(static_cast<std::size_t>(move_list.size()));
        for (const auto &move : move_list)
        {
            moves.push_back(Move{chess::uci::moveToUci(move, board_.chess960())});
        }

        return moves;
    }

    bool Board::make_move(const Move &move)
    {
        if (!chess::uci::isUciMove(move.uci))
        {
            return false;
        }

        const auto parsed = chess::uci::uciToMove(board_, move.uci);
        if (parsed.move() == chess::Move::NO_MOVE)
        {
            return false;
        }

        board_.makeMove(parsed);
        return true;
    }

    bool Board::is_capture_move(const Move &move) const
    {
        if (!chess::uci::isUciMove(move.uci))
        {
            return false;
        }

        const auto parsed = chess::uci::uciToMove(board_, move.uci);
        if (parsed.move() == chess::Move::NO_MOVE)
        {
            return false;
        }

        return board_.isCapture(parsed.move());
    }

    bool Board::gives_check_move(const Move &move) const
    {
        if (!chess::uci::isUciMove(move.uci))
        {
            return false;
        }

        const auto parsed = chess::uci::uciToMove(board_, move.uci);
        if (parsed.move() == chess::Move::NO_MOVE)
        {
            return false;
        }

        return board_.givesCheck(parsed.move()) != chess::CheckType::NO_CHECK;
    }

    bool Board::side_to_move_is_white() const
    {
        return board_.sideToMove() == chess::Color::WHITE;
    }

    Board::TerminalResult Board::terminal_result_for_side_to_move() const
    {
        const auto game_over = board_.isGameOver();
        switch (game_over.second)
        {
        case chess::GameResult::WIN:
            return TerminalResult::Win;
        case chess::GameResult::LOSE:
            return TerminalResult::Lose;
        case chess::GameResult::DRAW:
            return TerminalResult::Draw;
        case chess::GameResult::NONE:
        default:
            return TerminalResult::Ongoing;
        }
    }

    std::optional<float> Board::terminal_value_for_side_to_move() const
    {
        const TerminalResult result = terminal_result_for_side_to_move();
        switch (result)
        {
        case TerminalResult::Win:
            return 1.0F;
        case TerminalResult::Lose:
            return -1.0F;
        case TerminalResult::Draw:
            return 0.0F;
        case TerminalResult::Ongoing:
        default:
            return std::nullopt;
        }
    }

    std::uint64_t Board::hash_key() const
    {
        return board_.hash();
    }

} // namespace fairy::engine
