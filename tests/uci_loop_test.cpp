#include <cassert>
#include <sstream>
#include <string>

#include "uci/uci_loop.hpp"

int main()
{
    fairy::uci::UciLoop uci;

    std::istringstream in(
        "uci\n"
        "isready\n"
        "setoption name SelfplayMode value true\n"
        "setoption name SelfplaySeed value 123\n"
        "setoption name TimeProfile value blitz\n"
        "setoption name TTMaxEvalEntries value 512\n"
        "setoption name TTMaxNodeEntries value 1024\n"
        "setoption name ClearTT\n"
        "position startpos\n"
        "go nodes 64 depth 3\n"
        "quit\n");
    std::ostringstream out;

    uci.run(in, out);

    const std::string output = out.str();
    assert(output.find("uciok") != std::string::npos);
    assert(output.find("readyok") != std::string::npos);
    assert(output.find("info depth ") != std::string::npos);
    assert(output.find(" nodes ") != std::string::npos);
    assert(output.find(" nps ") != std::string::npos);
    assert(output.find(" time ") != std::string::npos);
    assert(output.find(" score cp ") != std::string::npos);
    assert(output.find(" pv ") != std::string::npos);
    assert(output.find("bestmove ") != std::string::npos);
    assert(output.find("option name SelfplayMode type check") != std::string::npos);
    assert(output.find("option name TimeProfile type combo") != std::string::npos);
    assert(output.find("option name TTMaxEvalEntries type spin") != std::string::npos);
    assert(output.find("option name TTMaxNodeEntries type spin") != std::string::npos);
    assert(output.find("option name ClearTT type button") != std::string::npos);
    assert(output.find("info string limits") != std::string::npos);
    assert(output.find("source=default+nodes+depth") != std::string::npos);
    assert(output.find("nodes=64") != std::string::npos);
    assert(output.find("depth=3") != std::string::npos);
    assert(output.find("tt_eval_max=512") != std::string::npos);
    assert(output.find("tt_node_max=1024") != std::string::npos);
    assert(output.find("info string tt hits=") != std::string::npos);
    assert(output.find(" node_hits=") != std::string::npos);
    assert(output.find(" node_updates=") != std::string::npos);
    assert(output.find(" eval_evictions=") != std::string::npos);
    assert(output.find(" node_evictions=") != std::string::npos);
    assert(output.find("info string selfplay mode=on") != std::string::npos);
    assert(output.find("info string eval backend=") != std::string::npos);
    assert(output.find(" model_loaded=") != std::string::npos);
    assert(output.find(" onnx_enabled=") != std::string::npos);
    assert(output.find(" attempts=") != std::string::npos);
    assert(output.find(" successes=") != std::string::npos);
    assert(output.find(" fallbacks=") != std::string::npos);
    assert(output.find(" noise=on") != std::string::npos);
    assert(output.find(" temp=1") != std::string::npos);

    std::istringstream in_clock(
        "uci\n"
        "setoption name TimeProfile value blitz\n"
        "position startpos\n"
        "go wtime 60000 btime 60000 winc 0 binc 0 movestogo 20\n"
        "quit\n");
    std::ostringstream out_clock;

    fairy::uci::UciLoop uci_clock;
    uci_clock.run(in_clock, out_clock);
    const std::string output_clock = out_clock.str();
    assert(output_clock.find("info string limits") != std::string::npos);
    assert(output_clock.find("source=clock") != std::string::npos);
    assert(output_clock.find("time_profile=blitz") != std::string::npos);
    assert(output_clock.find("applied_time_profile=blitz") != std::string::npos);
    assert(output_clock.find("movestogo=20") != std::string::npos);
    assert(output_clock.find("bestmove ") != std::string::npos);

    std::size_t info_lines = 0;
    std::size_t pos = 0;
    while ((pos = output.find("info depth ", pos)) != std::string::npos)
    {
        ++info_lines;
        pos += 11;
    }
    assert(info_lines >= 2);

    return 0;
}
