#include "transfer.h"
#include "hub.h"
#include <cassert>
#include <cstdio>
#include <csignal>
#include <sodium.h>

volatile sig_atomic_t cancel = 0;
int main(int argc, char** argv) {
    assert(sodium_init() >= 0);
#if FREEINK_DEVICE_EEGO_A4
    if (argc == 3) {
        auto text = evener::consumeInvitation(argv[1]);
        if (std::string(argv[2]) == "invalid") assert(text.empty());
        else {
            evener::Pairing pair;
            assert(pair.begin(text, {}));
            assert(pair.destination().authority() == "100.64.1.2:9180");
            assert(evener::consumeInvitation(argv[1]).empty());
        }
        return 0;
    }
#endif
    assert(argc == 2);
    std::signal(SIGUSR1, [](int) { cancel = 1; });
    std::signal(SIGPIPE, SIG_IGN);
    books::taildrop(argv[1], [](const books::Transfer& state) {
        std::printf("%u %u\n", unsigned(state.port), state.saved);
        std::fflush(stdout);
    }, [] { return bool(cancel); });
}
