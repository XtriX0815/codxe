#include "pch.h"
#include "join_control.h"

namespace iw5
{
namespace mp
{
namespace
{
const DWORD MAX_GRACE_MS = 15000;
const DWORD FORGET_MS = 60000; // a waiting player is forgotten after this time
const int MAX_PENDING = 8;
const char *const LOG_PATH = "codxe:\\logs\\join_log.txt";

Detour Party_HandleJoinRequest_Detour;
Detour Party_SendJoinFailed_Detour;
Detour SV_DirectConnect_Detour;
Detour NET_OutOfBandPrint_Detour;

struct PendingJoin
{
    bool used;
    netadr_t address;
    DWORD firstRejected;
};

PendingJoin g_pending[MAX_PENDING];
int g_fullCount = 0;

// SV_DirectConnect in progress (to recognise its "server is full" answer)
bool g_inDirectConnect = false;
netadr_t g_connectFrom;
char g_connectName[64];

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
void Log(const char *format, ...)
{
    char line[400];
    va_list args;
    va_start(args, format);
    _vsnprintf_s(line, sizeof(line), _TRUNCATE, format, args);
    va_end(args);

    DbgPrint("[codxe][IW5][Join] %s\n", line);

    static bool directoryReady = false;
    if (!directoryReady)
    {
        filesystem::CreateParentDirectories(LOG_PATH);
        directoryReady = true;
    }

    FILE *file = fopen(LOG_PATH, "at");
    if (!file)
        return;
    fprintf(file, "[%u] %s\n", GetTickCount(), line);
    fclose(file);
}

const char *AddressString(const netadr_t &address)
{
    static char text[64];
    _snprintf_s(text, sizeof(text), _TRUNCATE, "type%d %u.%u.%u.%u:%u", static_cast<int>(address.type), address.ip[0],
                address.ip[1], address.ip[2], address.ip[3], address.port);
    return text;
}

bool SameAddress(const netadr_t &a, const netadr_t &b)
{
    return a.type == b.type && memcmp(a.ip, b.ip, sizeof(a.ip)) == 0;
}

int DvarInt(const char *name, int fallback)
{
    const dvar_t *dvar = Dvar_FindMalleableVar(name);
    if (!dvar)
        return fallback;

    switch (dvar->type)
    {
    case 0: // bool
        return dvar->current.enabled ? 1 : 0;
    case 1: // float
        return static_cast<int>(dvar->current.value);
    case 5: // int
        return dvar->current.integer;
    case 7: // string (e.g. created by setdvar in a script)
        return dvar->current.string ? atoi(dvar->current.string) : fallback;
    default:
        return fallback;
    }
}

void SetDvarInt(const char *name, int value)
{
    char text[16];
    _snprintf_s(text, sizeof(text), _TRUNCATE, "%d", value);
    Dvar_SetStringByName(name, text);
}

DWORD GraceMs()
{
    int grace = DvarInt("codxe_join_grace_ms", 0);
    if (grace < 0)
        grace = 0;
    return static_cast<DWORD>(grace) > MAX_GRACE_MS ? MAX_GRACE_MS : static_cast<DWORD>(grace);
}

void ReadName(const char *userinfo, char *out, size_t outSize)
{
    out[0] = '\0';
    if (!userinfo)
        return;
    const char *key = strstr(userinfo, "\\name\\");
    if (!key)
        return;
    key += 6;
    size_t length = 0;
    while (key[length] && key[length] != '\\' && length + 1 < outSize)
    {
        out[length] = key[length];
        ++length;
    }
    out[length] = '\0';
}

// Called whenever a player is turned away because the game is full.
// Returns true if the rejection should be held back (grace time).
bool OnJoinFull(const netadr_t &from, const char *name, const char *where)
{
    const DWORD now = GetTickCount();

    PendingJoin *entry = nullptr;
    PendingJoin *freeEntry = nullptr;
    for (int i = 0; i < MAX_PENDING; ++i)
    {
        if (g_pending[i].used && now - g_pending[i].firstRejected > FORGET_MS)
            g_pending[i].used = false;

        if (g_pending[i].used && SameAddress(g_pending[i].address, from))
            entry = &g_pending[i];
        else if (!g_pending[i].used && !freeEntry)
            freeEntry = &g_pending[i];
    }

    if (!entry)
    {
        // New player who found the game full: tell the scripts
        entry = freeEntry ? freeEntry : &g_pending[0];
        entry->used = true;
        entry->address = from;
        entry->firstRejected = now;

        ++g_fullCount;
        Dvar_SetStringByName("codxe_join_full_name", name ? name : "");
        SetDvarInt("codxe_join_full_count", g_fullCount);
        Log("FULL (%s) from %s name='%s' -> count=%d", where, AddressString(from), name ? name : "", g_fullCount);
    }

    const DWORD grace = GraceMs();
    if (grace > 0 && now - entry->firstRejected < grace)
    {
        Log("  holding the rejection back (%u of %u ms)", now - entry->firstRejected, grace);
        return true;
    }

    Log("  rejection sent to %s", AddressString(from));
    entry->used = false;
    return false;
}

void ForgetPending(const netadr_t &from)
{
    for (int i = 0; i < MAX_PENDING; ++i)
    {
        if (g_pending[i].used && SameAddress(g_pending[i].address, from))
            g_pending[i].used = false;
    }
}

bool IsFullReason(int reason)
{
    return reason == 25 || reason == 26 || (reason >= 28 && reason <= 32);
}

// ---------------------------------------------------------------------------
// Party layer (host): join requests of other consoles
// ---------------------------------------------------------------------------
void Party_HandleJoinRequest_Hook(void *party, void *info, netadr_t from, void *msg)
{
    // Slot info for scripts
    void *gameParty = Party_GetGameParty();
    const int used = gameParty ? Party_GetMemberCount(gameParty) : -1;
    void *session = party ? *reinterpret_cast<void **>(party) : nullptr;
    const int maxSlots = session ? Session_GetTotalSlots(session) : -1;
    SetDvarInt("codxe_slots_used", used);
    SetDvarInt("codxe_slots_max", maxSlots);
    Log("join request from %s (slots used %d of %d)", AddressString(from), used, maxSlots);

    Party_HandleJoinRequest_Detour.GetOriginal<Party_HandleJoinRequest_t>()(party, info, from, msg);
}

void Party_SendJoinFailed_Hook(void *party, netadr_t from, int reason)
{
    if (IsFullReason(reason))
    {
        if (OnJoinFull(from, "", "party"))
            return; // say nothing yet, the console keeps waiting
    }
    else
    {
        Log("join refused, reason %d, for %s", reason, AddressString(from));
    }

    Party_SendJoinFailed_Detour.GetOriginal<Party_SendJoinFailed_t>()(party, from, reason);
}

// ---------------------------------------------------------------------------
// Server connect
// ---------------------------------------------------------------------------
void SV_DirectConnect_Hook(netadr_t from)
{
    if (from.type == NA_BOT)
    {
        SV_DirectConnect_Detour.GetOriginal<decltype(SV_DirectConnect)>()(from);
        return;
    }

    g_inDirectConnect = true;
    g_connectFrom = from;
    ReadName(SV_Cmd_Argv(1), g_connectName, sizeof(g_connectName));
    Log("connect from %s name='%s'", AddressString(from), g_connectName);

    SV_DirectConnect_Detour.GetOriginal<decltype(SV_DirectConnect)>()(from);

    g_inDirectConnect = false;
}

void NET_OutOfBandPrint_Hook(int sock, netadr_t adr, const char *data)
{
    if (g_inDirectConnect && data && SameAddress(adr, g_connectFrom))
    {
        if (strcmp(data, "error\nEXE_SERVERISFULL") == 0)
        {
            if (OnJoinFull(adr, g_connectName, "server"))
                return;
        }
        else if (strncmp(data, "error\n", 6) == 0)
        {
            Log("connect refused for %s: %s", AddressString(adr), data + 6);
        }
        else
        {
            // Connection accepted (connectResponse etc.)
            ForgetPending(adr);
        }
    }

    NET_OutOfBandPrint_Detour.GetOriginal<NET_OutOfBandPrint_t>()(sock, adr, data);
}
} // namespace

JoinControl::JoinControl()
{
    ZeroMemory(g_pending, sizeof(g_pending));
    ZeroMemory(&g_connectFrom, sizeof(g_connectFrom));
    g_connectName[0] = '\0';

    Party_HandleJoinRequest_Detour = Detour(Party_HandleJoinRequest, Party_HandleJoinRequest_Hook);
    Party_HandleJoinRequest_Detour.Install();

    Party_SendJoinFailed_Detour = Detour(Party_SendJoinFailed, Party_SendJoinFailed_Hook);
    Party_SendJoinFailed_Detour.Install();

    SV_DirectConnect_Detour = Detour(SV_DirectConnect, SV_DirectConnect_Hook);
    SV_DirectConnect_Detour.Install();

    NET_OutOfBandPrint_Detour = Detour(NET_OutOfBandPrint, NET_OutOfBandPrint_Hook);
    NET_OutOfBandPrint_Detour.Install();
}
} // namespace mp
} // namespace iw5
