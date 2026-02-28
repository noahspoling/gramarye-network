/**
 * Minimal test runner for gramarye-network.
 * Build with BUILD_TESTS=ON. Without a real network or loopback, we only
 * test init/shutdown and that the API is linkable.
 */

#include "gramarye_network/net.h"
#include <stdio.h>
#include <stdlib.h>

static int test_init_shutdown(void) {
    Net_Context *ctx = Net_init();
    if (!ctx) {
        fprintf(stderr, "Net_init() failed (expected if no Steam/GNS runtime)\n");
        return 0;  /* Not necessarily a failure in CI */
    }
    Net_shutdown(ctx);
    return 1;
}

static int test_listen_fail_without_bind(void) {
    /* Listening on a privileged port may fail; we just check the API. */
    Net_Context *ctx = Net_init();
    if (!ctx) return 0;
    Net_ListenSocket *listen = Net_listen(ctx, 27777);
    if (listen) {
        Net_close_listen(ctx, listen);
    }
    Net_shutdown(ctx);
    return 1;
}

int main(void) {
    int ok = 1;
    ok = test_init_shutdown() && ok;
    ok = test_listen_fail_without_bind() && ok;
    printf("%s\n", ok ? "PASS" : "FAIL");
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
