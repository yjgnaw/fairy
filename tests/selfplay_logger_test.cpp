#include <cassert>
#include <filesystem>
#include <fstream>
#include <string>

#include "training/selfplay_logger.hpp"

int main()
{
    namespace fs = std::filesystem;

    const fs::path temp_file = fs::temp_directory_path() / "fairy_selfplay_logger_test.jsonl";
    if (fs::exists(temp_file))
    {
        fs::remove(temp_file);
    }

    fairy::training::SelfplayLogger logger;
    fairy::training::SelfplayRecord rec;
    rec.fen = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
    rec.score_cp = 12;
    rec.result = 0.5F;
    rec.policy = {{"e2e4", 0.7F}, {"d2d4", 0.3F}};

    const bool ok = logger.append_jsonl(temp_file.string(), rec);
    assert(ok);
    assert(fs::exists(temp_file));

    {
        std::ifstream in(temp_file);
        std::string line;
        std::getline(in, line);
        assert(line.find("\"fen\"") != std::string::npos);
        assert(line.find("\"policy\"") != std::string::npos);
        assert(line.find("e2e4") != std::string::npos);
    }

    std::error_code ec;
    fs::remove(temp_file, ec);
    return 0;
}
