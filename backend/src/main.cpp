// PodClass backend entry point.
// Phase 1: prints build information. Phase 3 turns this into the HTTP server.
#include <cstdlib>
#include <iostream>

#include "config/build_info.hpp"

int main() {
    std::cout << podclass::build_summary() << '\n';
    std::cout << "Backend skeleton OK. HTTP server arrives in Phase 3.\n";
    return EXIT_SUCCESS;
}
