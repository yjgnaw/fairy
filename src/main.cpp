#include <iostream>

#include "uci/uci_loop.hpp"

int main()
{
    fairy::uci::UciLoop loop;
    loop.run(std::cin, std::cout);
    return 0;
}
