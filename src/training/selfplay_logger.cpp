#include "training/selfplay_logger.hpp"

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace fairy::training
{

    namespace
    {

        [[nodiscard]] std::string json_escape(const std::string &in)
        {
            std::string out;
            out.reserve(in.size() + 16);
            for (const char c : in)
            {
                switch (c)
                {
                case '\\':
                    out += "\\\\";
                    break;
                case '"':
                    out += "\\\"";
                    break;
                case '\n':
                    out += "\\n";
                    break;
                case '\r':
                    out += "\\r";
                    break;
                case '\t':
                    out += "\\t";
                    break;
                default:
                    out += c;
                    break;
                }
            }
            return out;
        }

        [[nodiscard]] std::string to_json_line(const SelfplayRecord &record)
        {
            std::ostringstream os;
            os << "{";
            if (!record.game_id.empty())
            {
                os << "\"game_id\":\"" << json_escape(record.game_id) << "\",";
            }
            os << "\"ply\":" << record.ply;
            os << ",\"fen\":\"" << json_escape(record.fen) << "\"";
            os << ",\"score_cp\":" << record.score_cp;
            os << ",\"result\":" << std::fixed << std::setprecision(1) << record.result;
            os << ",\"policy\":[";
            for (std::size_t i = 0; i < record.policy.size(); ++i)
            {
                if (i > 0)
                {
                    os << ',';
                }
                os << "[\"" << json_escape(record.policy[i].first) << "\",";
                os << std::setprecision(9) << record.policy[i].second << ']';
            }
            os << "]}";
            return os.str();
        }

    } // namespace

    bool SelfplayLogger::append_jsonl(const std::string &path, const SelfplayRecord &record) const
    {
        if (path.empty())
        {
            return false;
        }

        std::error_code ec;
        const std::filesystem::path out_path(path);
        if (out_path.has_parent_path())
        {
            std::filesystem::create_directories(out_path.parent_path(), ec);
        }

        std::ofstream out(path, std::ios::app);
        if (!out.is_open())
        {
            return false;
        }

        out << to_json_line(record) << '\n';
        return out.good();
    }

} // namespace fairy::training
