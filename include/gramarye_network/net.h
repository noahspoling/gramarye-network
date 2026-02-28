#ifndef GRAMARYE_NETWORK_NET_H
#define GRAMARYE_NETWORK_NET_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stddef.h>
#include <stdint.h>

/**
 * Opaque context for the network layer. Created by Net_init(), passed to
 * Net_poll() and Net_shutdown().
 */
typedef struct Net_Context Net_Context;

/**
 * Opaque listen socket handle. Created by Net_listen().
 */
typedef struct Net_ListenSocket Net_ListenSocket;

/**
 * Connection handle. Used for send/close and reported in events.
 * Value is stable for the lifetime of the connection.
 */
typedef uintptr_t Net_Connection;

/**
 * Event types delivered by Net_poll().
 */
typedef enum Net_EventType {
    NET_EVENT_NONE = 0,
    NET_EVENT_CONNECTING,   /* Connection attempt in progress (server: incoming) */
    NET_EVENT_CONNECTED,   /* Connection established */
    NET_EVENT_DISCONNECTED,/* Connection closed or failed */
    NET_EVENT_MESSAGE      /* Data received on a connection */
} Net_EventType;

/**
 * Event delivered by Net_poll(). For NET_EVENT_MESSAGE, data and size
 * point to library-owned memory valid until the next Net_poll() call
 * (or Net_shutdown). Do not free; copy if you need to keep it.
 */
typedef struct Net_Event {
    Net_EventType type;
    Net_Connection connection;
    const void *data;  /* Only for NET_EVENT_MESSAGE */
    size_t size;       /* Only for NET_EVENT_MESSAGE */
} Net_Event;

/**
 * Initialize the network layer. Returns a new context or NULL on failure.
 * When using Steam (BUILD_STEAM), Steam API must be initialized by the
 * application before calling this if required by the Steamworks SDK.
 */
Net_Context *Net_init(void);

/**
 * Shut down the network layer and free the context. Closes all listen
 * sockets and connections. After this, ctx is invalid.
 */
void Net_shutdown(Net_Context *ctx);

/**
 * Create a listen socket on the given port (IPv4, all interfaces).
 * Returns a listen socket handle or NULL on failure.
 */
Net_ListenSocket *Net_listen(Net_Context *ctx, uint16_t port);

/**
 * Close a listen socket. All connections accepted on it are closed.
 */
void Net_close_listen(Net_Context *ctx, Net_ListenSocket *socket);

/**
 * Connect to a server at the given IPv4 address and port.
 * Address is in dotted-decimal form (e.g. "127.0.0.1").
 * Returns a connection handle (non-zero) or 0 on failure. Connection
 * completion is reported via Net_poll() (NET_EVENT_CONNECTED or
 * NET_EVENT_DISCONNECTED).
 */
Net_Connection Net_connect(Net_Context *ctx, const char *address, uint16_t port);

/**
 * Send data on a connection. reliable: 1 = reliable delivery, 0 = unreliable.
 * Returns 0 on success, non-zero on failure.
 */
int Net_send(Net_Context *ctx, Net_Connection conn, const void *data, size_t size, int reliable);

/**
 * Close a connection. The peer will see NET_EVENT_DISCONNECTED.
 */
void Net_close_connection(Net_Context *ctx, Net_Connection conn);

/**
 * Run the network pump and optionally retrieve the next queued event.
 * Call once per frame (or at a regular interval). Fills *out_event with
 * the next event and returns 1; returns 0 if no event is available.
 * out_event may be NULL to only pump without reading an event.
 */
int Net_poll(Net_Context *ctx, Net_Event *out_event);

#ifdef __cplusplus
}
#endif

#endif /* GRAMARYE_NETWORK_NET_H */
