/**
 * gramarye-network: C++ implementation and thin wrapper over GNS/Steamworks.
 * Exposes a C API in net.h; uses an internal event queue to decouple
 * callbacks from the game loop.
 */

#include "gramarye_network/net.h"
#include <algorithm>
#include <deque>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include <mutex>

#if GRAMARYE_NETWORK_STEAM
#include "steam_api.h"
#include "steam/steamnetworkingsockets.h"
#include "steam/isteamnetworkingutils.h"
#else
#include "steam/steamnetworkingsockets_flat.h"
#include "steam/steamnetworkingtypes.h"
#endif

namespace {

struct PendingEvent {
    int type;  /* Net_EventType */
    uintptr_t connection;
    std::vector<char> payload;  /* for MESSAGE only */
};

struct Net_Context {
#if GRAMARYE_NETWORK_STEAM
    bool steam_ok;
#else
    ISteamNetworkingSockets *sockets;
    ISteamNetworkingUtils *utils;
#endif
    HSteamNetPollGroup poll_group;
    std::deque<PendingEvent> event_queue;
    std::mutex queue_mutex;
    std::vector<char> last_message;  /* payload for last NET_EVENT_MESSAGE; valid until next Net_poll */
    std::vector<HSteamListenSocket> listen_sockets;
};

static void OnSteamNetConnectionStatusChanged(SteamNetConnectionStatusChangedCallback_t *pInfo);
static ISteamNetworkingSockets *GetSockets(Net_Context *ctx);
static ISteamNetworkingUtils *GetUtils(Net_Context *ctx);
static void RunCallbacks(Net_Context *ctx);
static void PushEvent(Net_Context *ctx, int type, uintptr_t conn, const void *data, size_t size);

#if GRAMARYE_NETWORK_STEAM
static void OnSteamNetConnectionStatusChanged(SteamNetConnectionStatusChangedCallback_t *pInfo) {
    /* Callback is global; we need to route to our context. We use a single
     * global context for the callback (limitation: one context per process). */
    extern Net_Context *g_net_callback_ctx;
    if (!g_net_callback_ctx) return;
    Net_Context *ctx = g_net_callback_ctx;

    int type = NET_EVENT_NONE;
    switch (pInfo->m_info.m_eState) {
        case k_ESteamNetworkingConnectionState_Connecting:
            type = NET_EVENT_CONNECTING;
            break;
        case k_ESteamNetworkingConnectionState_Connected:
        case k_ESteamNetworkingConnectionState_FindingRoute:
            type = NET_EVENT_CONNECTED;
            break;
        case k_ESteamNetworkingConnectionState_ClosedByPeer:
        case k_ESteamNetworkingConnectionState_ProblemDetectedLocally:
            type = NET_EVENT_DISCONNECTED;
            break;
        default:
            return;
    }
    if (type == NET_EVENT_CONNECTING && pInfo->m_info.m_hListenSocket != k_HSteamListenSocket_Invalid) {
        /* Server: accept incoming */
        SteamNetworkingSockets()->AcceptConnection(pInfo->m_hConn);
    }
    PushEvent(ctx, type, static_cast<uintptr_t>(pInfo->m_hConn), nullptr, 0);
}
#else
static void OnSteamNetConnectionStatusChanged(SteamNetConnectionStatusChangedCallback_t *pInfo) {
    extern Net_Context *g_net_callback_ctx;
    if (!g_net_callback_ctx) return;
    Net_Context *ctx = g_net_callback_ctx;
    ISteamNetworkingSockets *s = ctx->sockets;

    int type = NET_EVENT_NONE;
    switch (pInfo->m_info.m_eState) {
        case k_ESteamNetworkingConnectionState_Connecting:
            type = NET_EVENT_CONNECTING;
            if (pInfo->m_info.m_hListenSocket != k_HSteamListenSocket_Invalid)
                SteamAPI_ISteamNetworkingSockets_AcceptConnection(s, pInfo->m_hConn);
            break;
        case k_ESteamNetworkingConnectionState_Connected:
        case k_ESteamNetworkingConnectionState_FindingRoute:
            type = NET_EVENT_CONNECTED;
            break;
        case k_ESteamNetworkingConnectionState_ClosedByPeer:
        case k_ESteamNetworkingConnectionState_ProblemDetectedLocally:
            type = NET_EVENT_DISCONNECTED;
            break;
        default:
            return;
    }
    PushEvent(ctx, type, static_cast<uintptr_t>(pInfo->m_hConn), nullptr, 0);
}
#endif

Net_Context *g_net_callback_ctx = nullptr;

static ISteamNetworkingSockets *GetSockets(Net_Context *ctx) {
#if GRAMARYE_NETWORK_STEAM
    return SteamNetworkingSockets();
#else
    return ctx->sockets;
#endif
}

static ISteamNetworkingUtils *GetUtils(Net_Context *ctx) {
#if GRAMARYE_NETWORK_STEAM
    return SteamNetworkingUtils();
#else
    return ctx->utils;
#endif
}

static void RunCallbacks(Net_Context *ctx) {
#if GRAMARYE_NETWORK_STEAM
    SteamAPI_RunCallbacks();
#else
    if (ctx->sockets)
        SteamAPI_ISteamNetworkingSockets_RunCallbacks(ctx->sockets);
#endif
}

static void PushEvent(Net_Context *ctx, int type, uintptr_t conn, const void *data, size_t size) {
    PendingEvent e;
    e.type = type;
    e.connection = conn;
    if (data && size > 0) {
        e.payload.assign(static_cast<const char *>(data), static_cast<const char *>(data) + size);
    }
    std::lock_guard<std::mutex> lock(ctx->queue_mutex);
    ctx->event_queue.push_back(std::move(e));
}

/* Parse "a.b.c.d" IPv4 to host order uint32. Returns false on parse error. */
static bool ParseIPv4(const char *address, uint32_t *out_ip) {
    unsigned int a, b, c, d;
    if (sscanf(address, "%u.%u.%u.%u", &a, &b, &c, &d) != 4)
        return false;
    if (a > 255 || b > 255 || c > 255 || d > 255)
        return false;
    *out_ip = (a << 24) | (b << 16) | (c << 8) | d;
    return true;
}

} // anonymous namespace

extern "C" {

Net_Context *Net_init(void) {
    Net_Context *ctx = new (std::nothrow) Net_Context();
    if (!ctx) return nullptr;
    ctx->poll_group = k_HSteamNetPollGroup_Invalid;
#if GRAMARYE_NETWORK_STEAM
    ctx->steam_ok = SteamAPI_Init();
    if (!ctx->steam_ok) {
        delete ctx;
        return nullptr;
    }
    g_net_callback_ctx = ctx;
    SteamNetworkingUtils()->SetGlobalCallback_SteamNetConnectionStatusChanged(OnSteamNetConnectionStatusChanged);
#else
    ctx->sockets = SteamAPI_SteamNetworkingSockets_v009();
    ctx->utils = SteamAPI_SteamNetworkingUtils_v003();
    if (!ctx->sockets || !ctx->utils) {
        delete ctx;
        return nullptr;
    }
    g_net_callback_ctx = ctx;
    SteamAPI_ISteamNetworkingUtils_SetGlobalCallback_SteamNetConnectionStatusChanged(ctx->utils, OnSteamNetConnectionStatusChanged);
#endif

    HSteamNetPollGroup pg = GetSockets(ctx)->CreatePollGroup();
    if (pg == k_HSteamNetPollGroup_Invalid) {
        g_net_callback_ctx = nullptr;
#if GRAMARYE_NETWORK_STEAM
        SteamAPI_Shutdown();
#endif
        delete ctx;
        return nullptr;
    }
    ctx->poll_group = pg;
    return ctx;
}

void Net_shutdown(Net_Context *ctx) {
    if (!ctx) return;
    if (g_net_callback_ctx == ctx)
        g_net_callback_ctx = nullptr;

    ISteamNetworkingSockets *s = GetSockets(ctx);
    if (s && ctx->poll_group != k_HSteamNetPollGroup_Invalid)
        s->DestroyPollGroup(ctx->poll_group);
    for (HSteamListenSocket ls : ctx->listen_sockets)
        s->CloseListenSocket(ls);
    ctx->listen_sockets.clear();

#if GRAMARYE_NETWORK_STEAM
    if (ctx->steam_ok)
        SteamAPI_Shutdown();
#endif
    delete ctx;
}

Net_ListenSocket *Net_listen(Net_Context *ctx, uint16_t port) {
    if (!ctx) return nullptr;
    SteamNetworkingIPAddr addr;
    SteamNetworkingIPAddr_Clear(&addr);
    SteamAPI_SteamNetworkingIPAddr_SetIPv4(&addr, 0, port);

    HSteamListenSocket h = GetSockets(ctx)->CreateListenSocketIP(addr, 0, nullptr);
    if (h == k_HSteamListenSocket_Invalid)
        return nullptr;
    ctx->listen_sockets.push_back(h);
    return reinterpret_cast<Net_ListenSocket *>(static_cast<uintptr_t>(h));
}

void Net_close_listen(Net_Context *ctx, Net_ListenSocket *socket) {
    if (!ctx || !socket) return;
    HSteamListenSocket h = static_cast<HSteamListenSocket>(reinterpret_cast<uintptr_t>(socket));
    GetSockets(ctx)->CloseListenSocket(h);
    auto &v = ctx->listen_sockets;
    auto it = std::find(v.begin(), v.end(), h);
    if (it != v.end()) v.erase(it);
}

Net_Connection Net_connect(Net_Context *ctx, const char *address, uint16_t port) {
    if (!ctx || !address) return 0;
    uint32_t ip;
    if (!ParseIPv4(address, &ip)) return 0;
    SteamNetworkingIPAddr addr;
    SteamNetworkingIPAddr_Clear(&addr);
    SteamAPI_SteamNetworkingIPAddr_SetIPv4(&addr, ip, port);

    HSteamNetConnection h = GetSockets(ctx)->ConnectByIPAddress(addr, 0, nullptr);
    if (h == k_HSteamNetConnection_Invalid) return 0;
    GetSockets(ctx)->SetConnectionPollGroup(h, ctx->poll_group);
    return static_cast<Net_Connection>(h);
}

int Net_send(Net_Context *ctx, Net_Connection conn, const void *data, size_t size, int reliable) {
    if (!ctx || !data) return -1;
    if (size > 512 * 1024) return -1;  /* GNS limit */
    int flags = reliable ? k_nSteamNetworkingSend_Reliable : k_nSteamNetworkingSend_Unreliable;
    EResult r = GetSockets(ctx)->SendMessageToConnection(
        static_cast<HSteamNetConnection>(conn), data, static_cast<uint32_t>(size), flags, nullptr);
    return (r == k_EResultOK) ? 0 : -1;
}

void Net_close_connection(Net_Context *ctx, Net_Connection conn) {
    if (!ctx) return;
    GetSockets(ctx)->CloseConnection(static_cast<HSteamNetConnection>(conn), 0, nullptr, false);
}

int Net_poll(Net_Context *ctx, Net_Event *out_event) {
    if (!ctx) return 0;
    RunCallbacks(ctx);

    ISteamNetworkingSockets *s = GetSockets(ctx);
    SteamNetworkingMessage_t *msgs[64];
    int n = s->ReceiveMessagesOnPollGroup(ctx->poll_group, msgs, 64);
    for (int i = 0; i < n; i++) {
        SteamNetworkingMessage_t *m = msgs[i];
        PushEvent(ctx, NET_EVENT_MESSAGE, static_cast<uintptr_t>(m->m_conn), m->m_pData, m->m_cbSize);
        m->Release();
    }

    if (!out_event) return 0;
    PendingEvent e;
    {
        std::lock_guard<std::mutex> lock(ctx->queue_mutex);
        if (ctx->event_queue.empty()) return 0;
        e = std::move(ctx->event_queue.front());
        ctx->event_queue.pop_front();
    }
    out_event->type = static_cast<Net_EventType>(e.type);
    out_event->connection = e.connection;
    if (e.type == NET_EVENT_MESSAGE && !e.payload.empty()) {
        ctx->last_message = std::move(e.payload);
        out_event->data = ctx->last_message.data();
        out_event->size = ctx->last_message.size();
    } else {
        ctx->last_message.clear();
        out_event->data = nullptr;
        out_event->size = 0;
    }
    return 1;
}

} // extern "C"
