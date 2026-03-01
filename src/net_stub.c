/**
 * Emscripten stub: implements net.h API with no-ops so the same API
 * is available on web. Net_init() returns NULL; callers treat that as
 * "no network" (single-player). Other functions safely no-op for NULL ctx.
 */

#include "gramarye_network/net.h"
#include <stddef.h>
#include <stdint.h>

Net_Context *Net_init(void)
{
    (void)0;
    return NULL;
}

void Net_shutdown(Net_Context *ctx)
{
    (void)ctx;
}

Net_ListenSocket *Net_listen(Net_Context *ctx, uint16_t port)
{
    (void)ctx;
    (void)port;
    return NULL;
}

void Net_close_listen(Net_Context *ctx, Net_ListenSocket *socket)
{
    (void)ctx;
    (void)socket;
}

Net_Connection Net_connect(Net_Context *ctx, const char *address, uint16_t port)
{
    (void)ctx;
    (void)address;
    (void)port;
    return 0;
}

int Net_send(Net_Context *ctx, Net_Connection conn, const void *data, size_t size, int reliable)
{
    (void)ctx;
    (void)conn;
    (void)data;
    (void)size;
    (void)reliable;
    return -1;
}

void Net_close_connection(Net_Context *ctx, Net_Connection conn)
{
    (void)ctx;
    (void)conn;
}

int Net_poll(Net_Context *ctx, Net_Event *out_event)
{
    (void)ctx;
    (void)out_event;
    return 0;
}
