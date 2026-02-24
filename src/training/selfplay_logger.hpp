#pragma once

#include <string>
#include <utility>
#include <vector>

namespace fairy::training
{

    struct SelfplayRecord
    {
        std::string game_id;
        int ply = 0;
        std::string fen;
        int score_cp = 0;
        float result = 0.5F;
        std::vector<std::pair<std::string, float>> policy;
    };

    class SelfplayLogger
    {
    public:
        [[nodiscard]] bool append_jsonl(const std::string &path, const SelfplayRecord &record) const;
    };

} // namespace fairy::training
