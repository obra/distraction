#include "transfer.h"
#include <cassert>
#include <cstdio>
#include <csignal>
#include <sodium.h>

volatile sig_atomic_t cancel = 0;
int main(int argc, char** argv) {
    assert(argc == 2 && sodium_init() >= 0);
    std::signal(SIGUSR1, [](int) { cancel = 1; });
    std::signal(SIGPIPE, SIG_IGN);
    books::taildrop(argv[1], [](const books::Transfer& state) {
        std::printf("%u %u\n", unsigned(state.port), state.saved);
        std::fflush(stdout);
    }, [] { return bool(cancel); });
}
