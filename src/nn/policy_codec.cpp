#include "nn/policy_codec.hpp"

#include <array>
#include <cctype>
#include <cstdint>
#include <cstdlib>

namespace fairy::nn::policy
{

    namespace
    {

        [[nodiscard]] bool parse_square(const char file_c, const char rank_c, int &sq)
        {
            if (file_c < 'a' || file_c > 'h' || rank_c < '1' || rank_c > '8')
            {
                return false;
            }

            const int file = file_c - 'a';
            const int rank = rank_c - '1';
            sq = rank * 8 + file;
            return true;
        }

        [[nodiscard]] std::optional<int> direction_index(const int df, const int dr)
        {
            // N, S, E, W, NE, NW, SE, SW
            if (df == 0 && dr > 0)
            {
                return 0;
            }
            if (df == 0 && dr < 0)
            {
                return 1;
            }
            if (df > 0 && dr == 0)
            {
                return 2;
            }
            if (df < 0 && dr == 0)
            {
                return 3;
            }
            if (df > 0 && dr > 0)
            {
                return 4;
            }
            if (df < 0 && dr > 0)
            {
                return 5;
            }
            if (df > 0 && dr < 0)
            {
                return 6;
            }
            if (df < 0 && dr < 0)
            {
                return 7;
            }

            return std::nullopt;
        }

        [[nodiscard]] std::optional<int> knight_plane(const int df, const int dr)
        {
            static constexpr std::array<std::pair<int, int>, 8> kKnightDeltas = {
                std::pair<int, int>{-1, 2},
                {1, 2},
                {-2, 1},
                {2, 1},
                {-2, -1},
                {2, -1},
                {-1, -2},
                {1, -2},
            };

            for (int i = 0; i < static_cast<int>(kKnightDeltas.size()); ++i)
            {
                if (kKnightDeltas[static_cast<std::size_t>(i)].first == df &&
                    kKnightDeltas[static_cast<std::size_t>(i)].second == dr)
                {
                    return 56 + i;
                }
            }

            return std::nullopt;
        }

        [[nodiscard]] std::optional<int> underpromotion_plane(const int df, const int dr, const char promo)
        {
            int promo_piece = -1;
            switch (static_cast<char>(std::tolower(static_cast<unsigned char>(promo))))
            {
            case 'n':
                promo_piece = 0;
                break;
            case 'b':
                promo_piece = 1;
                break;
            case 'r':
                promo_piece = 2;
                break;
            default:
                return std::nullopt;
            }

            const int forward = (dr > 0) ? 1 : -1;
            if (dr != forward)
            {
                return std::nullopt;
            }

            int dir = -1; // left, straight, right from mover perspective
            if (df == -forward)
            {
                dir = 0;
            }
            else if (df == 0)
            {
                dir = 1;
            }
            else if (df == forward)
            {
                dir = 2;
            }

            if (dir < 0)
            {
                return std::nullopt;
            }

            return 64 + promo_piece * 3 + dir;
        }

    } // namespace

    std::optional<std::size_t> move_to_index(std::string_view uci_move)
    {
        if (uci_move.size() != 4 && uci_move.size() != 5)
        {
            return std::nullopt;
        }

        int from_sq = -1;
        int to_sq = -1;
        if (!parse_square(uci_move[0], uci_move[1], from_sq) ||
            !parse_square(uci_move[2], uci_move[3], to_sq))
        {
            return std::nullopt;
        }

        const int from_file = from_sq % 8;
        const int from_rank = from_sq / 8;
        const int to_file = to_sq % 8;
        const int to_rank = to_sq / 8;

        const int df = to_file - from_file;
        const int dr = to_rank - from_rank;

        int plane = -1;

        if (uci_move.size() == 5)
        {
            const char promo = uci_move[4];
            if (promo == 'q' || promo == 'Q')
            {
                // Queen promotions are encoded as regular move planes.
            }
            else
            {
                const auto under = underpromotion_plane(df, dr, promo);
                if (!under.has_value())
                {
                    return std::nullopt;
                }
                plane = *under;
            }
        }

        if (plane < 0)
        {
            const auto knight = knight_plane(df, dr);
            if (knight.has_value())
            {
                plane = *knight;
            }
            else
            {
                const int abs_df = std::abs(df);
                const int abs_dr = std::abs(dr);
                const bool is_line = ((df == 0) != (dr == 0)) || (abs_df == abs_dr);
                if (!is_line)
                {
                    return std::nullopt;
                }

                const int steps = std::max(abs_df, abs_dr);
                if (steps < 1 || steps > 7)
                {
                    return std::nullopt;
                }

                const auto dir = direction_index(df, dr);
                if (!dir.has_value())
                {
                    return std::nullopt;
                }

                plane = (*dir) * 7 + (steps - 1);
            }
        }

        if (plane < 0 || plane >= 73)
        {
            return std::nullopt;
        }

        return static_cast<std::size_t>(from_sq) * 73U + static_cast<std::size_t>(plane);
    }

} // namespace fairy::nn::policy
