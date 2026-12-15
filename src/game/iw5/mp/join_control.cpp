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
Detour Party_DispatchMessage_Detour;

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

    FILE *file = fopen(LOG_PATH, "at");
    if (!file)
    {
        // Folder missing (first write, or the drive was not mounted yet): create it and retry
        filesystem::CreateParentDirectories(LOG_PATH);
        file = fopen(LOG_PATH, "at");
        if (!file)
        {
            DbgPrint("[codxe][IW5][Join] could not open %s\n", LOG_PATH);
            return;
        }
    }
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
    // Userinfo looks like "\\key\\value\\key\\value..." (the leading backslash may be missing)
    const char *key = nullptr;
    if (strncmp(userinfo, "name\\", 5) == 0)
        key = userinfo + 5;
    else
    {
        key = strstr(userinfo, "\\name\\");
        if (!key)
            return;
        key += 6;
    }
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
// Diagnostics: state of every client slot as seen by SV_DirectConnect.
// SV_DirectConnect (0x822C8AB0) only accepts a slot whose state is 0 (free), searching from
// index max(1, dvar at 0x834C0434) for remote players.
const DWORD SVS_ADDRESS = 0x834C0480;
const DWORD SVS_MAX_CLIENTS = 0x205E8C;
const DWORD SVS_CLIENTS = 0x205E90;
const DWORD CLIENT_SIZE = 0x68B80;
const DWORD START_SLOT_DVAR = 0x834C0434;

void LogClientSlots()
{
    const int maxClients = *reinterpret_cast<int *>(SVS_ADDRESS + SVS_MAX_CLIENTS);
    const BYTE *clients = *reinterpret_cast<BYTE **>(SVS_ADDRESS + SVS_CLIENTS);

    char states[80];
    int length = 0;
    if (clients && maxClients > 0 && maxClients < 64)
    {
        for (int i = 0; i < maxClients && length < 70; ++i)
        {
            const int state = *reinterpret_cast<const int *>(clients + i * CLIENT_SIZE);
            states[length++] = state >= 0 && state <= 9 ? static_cast<char>('0' + state) : '?';
        }
    }
    states[length] = '\0';

    const dvar_t *startDvar = *reinterpret_cast<dvar_t **>(START_SLOT_DVAR);
    const char *startName = startDvar && startDvar->name ? startDvar->name : "?";
    const int startValue = startDvar ? startDvar->current.integer : -1;

    Log("  slots: max=%d states=[%s] start dvar %s=%d (time %u)", maxClients, states, startName, startValue,
        GetTickCount());
}

// A kicked bot stays a "zombie" (state 1) and SV_CheckTimeouts (0x822CE878) never frees it,
// because it skips clients flagged at 0x836D33D0 + i * 24. So a joining player keeps getting
// "server is full". When a join is waiting (grace time active) we free one zombie slot the same
// way SV_CheckTimeouts does: state = 0 and SV_FreeClientSession (0x822CC858).
typedef void (*SV_FreeClientSession_t)(int clientNum, const char *reason, int a3, int a4);
SV_FreeClientSession_t SV_FreeClientSession = reinterpret_cast<SV_FreeClientSession_t>(0x822CC858);
const DWORD CLIENT_FLAGS = 0x836D33D0; // byte per client, stride 24
const DWORD CLIENT_ADDRESS_TYPE = 40;   // netchan remote address type (2 = loopback = host)
const DWORD CLIENT_LAST_PACKET_TIME = 0x21494;

void FreeZombieSlotIfFull()
{
    if (GraceMs() == 0)
        return; // LAN join mode off: keep the game's normal behaviour

    const int maxClients = *reinterpret_cast<int *>(SVS_ADDRESS + SVS_MAX_CLIENTS);
    BYTE *clients = *reinterpret_cast<BYTE **>(SVS_ADDRESS + SVS_CLIENTS);
    if (!clients || maxClients <= 0 || maxClients > 64)
        return;

    const dvar_t *startDvar = *reinterpret_cast<dvar_t **>(START_SLOT_DVAR);
    int start = startDvar ? startDvar->current.integer : 0;
    if (start < 1)
        start = 1;

    int zombie = -1;
    for (int i = start; i < maxClients; ++i)
    {
        BYTE *client = clients + i * CLIENT_SIZE;
        const int state = *reinterpret_cast<int *>(client);
        if (state == 0)
            return; // there is a free slot, nothing to do
        if (state == 1 && zombie < 0 && *reinterpret_cast<int *>(client + CLIENT_ADDRESS_TYPE) != 2)
            zombie = i;
    }

    if (zombie < 0)
        return;

    const BYTE flag = *reinterpret_cast<BYTE *>(CLIENT_FLAGS + zombie * 24);
    Log("  freeing zombie slot %d (flag %u) for the waiting player", zombie, static_cast<unsigned>(flag));
    *reinterpret_cast<int *>(clients + zombie * CLIENT_SIZE) = 0;
    *reinterpret_cast<int *>(clients + zombie * CLIENT_SIZE + CLIENT_LAST_PACKET_TIME) = 0;
    SV_FreeClientSession(zombie, "PLATFORM_DISCONNECTED_FROM_SERVER", 1, 1);
}

void SV_DirectConnect_Hook(netadr_t from)
{
    if (from.type == NA_BOT)
    {
        SV_DirectConnect_Detour.GetOriginal<decltype(SV_DirectConnect)>()(from);
        return;
    }

    g_inDirectConnect = true;
    g_connectFrom = from;
    // "connect <protocol> <userinfo>": SV_DirectConnect copies argument 2 as the userinfo
    const char *userinfo = SV_Cmd_Argv(2);
    ReadName(userinfo, g_connectName, sizeof(g_connectName));
    Log("connect from %s name='%s'", AddressString(from), g_connectName);
    if (!g_connectName[0] && from.type != NA_LOOPBACK)
        Log("  userinfo: %.300s", userinfo ? userinfo : "(null)");
    LogClientSlots();
    FreeZombieSlotIfFull();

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
// ---------------------------------------------------------------------------
// Diagnostics: every party message the host receives (System Link lobby)
// ---------------------------------------------------------------------------
bool IsNoisyMessage(const char *name)
{
    return strcmp(name, "ihear") == 0 || strcmp(name, "canthear") == 0 || strcmp(name, "qosres") == 0 ||
           strcmp(name, "pha") == 0 || strcmp(name, "psack") == 0;
}

int Party_DispatchMessage_Hook(void *party, const char *msg, void *a5, unsigned __int64 a6, unsigned __int64 a7,
                               void *a8)
{
    const int handled = Party_DispatchMessage_Detour.GetOriginal<Party_DispatchMessage_t>()(party, msg, a5, a6, a7, a8);

    const char *name = msg ? msg + 1 : "";
    if (msg && !IsNoisyMessage(name))
    {
        static char lastName[32];
        static DWORD lastTime = 0;
        const DWORD now = GetTickCount();
        if (strncmp(lastName, name, sizeof(lastName) - 1) != 0 || now - lastTime > 2000)
        {
            Log("party message '%.31s' (type %d) handled=%d party=%p", name, static_cast<int>(msg[0]), handled,
                party);
            strncpy_s(lastName, sizeof(lastName), name, _TRUNCATE);
            lastTime = now;
        }
    }
    return handled;
}
// ---------------------------------------------------------------------------
// Red "<name> left the game"
// ---------------------------------------------------------------------------
// SV_DropClient (0x822C66A8) sends every client the line '%c "\x15%s^7 %s%s"' (name, ^7 = white,
// then EXE_LEFTGAME). For a normal leave it loads the format with
//   .text:822C67B8  lis  r7, 0x8203
//   .text:822C67C4  addi r5, r7, -0x4594   (0x8202BA6C)
// We point it to our own format with ^1 (red). Kicks use a different path and stay unchanged.
// The host sends the finished line, so every console shows it red, also without the plugin.
const char LEAVE_FORMAT_RED[] = "%c \"\x15^1%s^1 %s%s\"";
const uintptr_t LEAVE_FORMAT_LIS = 0x822C67B8;
const uintptr_t LEAVE_FORMAT_ADDI = 0x822C67C4;
const uint32_t LEAVE_FORMAT_LIS_ORIGINAL = 0x3CE08203;  // lis r7, 0x8203
const uint32_t LEAVE_FORMAT_ADDI_ORIGINAL = 0x38A7BA6C; // addi r5, r7, -0x4594

void PatchLeaveMessageColor()
{
    volatile uint32_t *lis = reinterpret_cast<volatile uint32_t *>(LEAVE_FORMAT_LIS);
    volatile uint32_t *addi = reinterpret_cast<volatile uint32_t *>(LEAVE_FORMAT_ADDI);
    if (*lis != LEAVE_FORMAT_LIS_ORIGINAL || *addi != LEAVE_FORMAT_ADDI_ORIGINAL)
    {
        Log("leave message: unexpected code, colour patch skipped");
        return;
    }

    const uint32_t address = reinterpret_cast<uint32_t>(LEAVE_FORMAT_RED);
    const uint32_t high = (address + 0x8000) >> 16; // addi adds a signed low half
    const uint32_t low = address & 0xFFFF;

    *lis = 0x3CE00000 | high;  // lis  r7, high
    *addi = 0x38A70000 | low;  // addi r5, r7, low
    KeFlushCacheRange(reinterpret_cast<void *>(LEAVE_FORMAT_LIS), LEAVE_FORMAT_ADDI - LEAVE_FORMAT_LIS + 4);
}
// ---------------------------------------------------------------------------
// Own kick message: setdvar("codxe_kick_reason", "Thanks for playing!"); kick(num);
// ---------------------------------------------------------------------------
// GScr_Kick (0x82263690) only accepts "EXE_PLAYERKICKED" as reason, so the reason from GSC
// never arrives. SV_KickClient (0x822C55A0) -> SV_DropClient (0x822C66A8), which
//  - tells all players "<name> <reason>" (for EXE_DISCONNECTED: "<name> left the game"),
//  - sends the reason to the dropped console (SV_SendDropReason 0x822C6620: reliable
//    command 'r' or "disconnect <reason>"), which shows it in the lobby notice.
// With codxe_kick_reason set, the others see the (red) "left the game" line and the
// dropped console gets our text. The dvar is cleared after one kick.
typedef void (*SV_KickClient_t)(int clientNum, const char *reason);
SV_KickClient_t SV_KickClient = reinterpret_cast<SV_KickClient_t>(0x822C55A0);
typedef void (*SV_SendDropReason_t)(void *client, int state, const char *reason, char *buffer);
SV_SendDropReason_t SV_SendDropReason = reinterpret_cast<SV_SendDropReason_t>(0x822C6620);

Detour SV_KickClient_Detour;
Detour SV_SendDropReason_Detour;

char g_kickReason[128];
bool g_kickReasonActive = false;

void SV_KickClient_Hook(int clientNum, const char *reason)
{
    const dvar_t *dvar = Dvar_FindMalleableVar("codxe_kick_reason");
    const char *text = dvar && dvar->type == 7 ? dvar->current.string : nullptr;
    if (!text || !text[0])
    {
        SV_KickClient_Detour.GetOriginal<SV_KickClient_t>()(clientNum, reason);
        return;
    }

    strncpy_s(g_kickReason, sizeof(g_kickReason), text, _TRUNCATE);
    Dvar_SetStringByName("codxe_kick_reason", ""); // one kick only (text was copied first)
    Log("kick client %d with own message '%s'", clientNum, g_kickReason);

    g_kickReasonActive = true;
    SV_KickClient_Detour.GetOriginal<SV_KickClient_t>()(clientNum, "EXE_DISCONNECTED");
    g_kickReasonActive = false;
}

void SV_SendDropReason_Hook(void *client, int state, const char *reason, char *buffer)
{
    if (g_kickReasonActive)
        reason = g_kickReason;
    SV_SendDropReason_Detour.GetOriginal<SV_SendDropReason_t>()(client, state, reason, buffer);
}
} // namespace

JoinControl::JoinControl()
{
    ZeroMemory(g_pending, sizeof(g_pending));
    ZeroMemory(&g_connectFrom, sizeof(g_connectFrom));
    g_connectName[0] = '\0';

    Log("---- JoinControl active (build %s) ----", __DATE__ " " __TIME__);

    PatchLeaveMessageColor();

    SV_KickClient_Detour = Detour(SV_KickClient, SV_KickClient_Hook);
    SV_KickClient_Detour.Install();

    SV_SendDropReason_Detour = Detour(SV_SendDropReason, SV_SendDropReason_Hook);
    SV_SendDropReason_Detour.Install();

    Party_DispatchMessage_Detour = Detour(Party_DispatchMessage, Party_DispatchMessage_Hook);
    Party_DispatchMessage_Detour.Install();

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
