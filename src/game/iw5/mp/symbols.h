#pragma once
#include "structs.h"

namespace iw5
{
namespace mp
{
const int IW5_MAX_CLIENTS = 18;

// Global variables

static auto cm = reinterpret_cast<clipMap_t *>(0x82FFBE00);

static auto g_assetNames = reinterpret_cast<const char **>(0x825A36A8);
static auto g_zones_0 = reinterpret_cast<XZone *>(0x82C23E24);

static auto g_clients = reinterpret_cast<gclient_s *>(0x82F99580);
static auto g_entities = reinterpret_cast<gentity_s *>(0x82DCCC80);

static auto level = reinterpret_cast<level_locals_t *>(0x82FDA080);

static auto sharedUiInfo = reinterpret_cast<sharedUiInfo_t *>(0x836EE5B0);

static auto svs_numclients = reinterpret_cast<int *>(0x836C630C);
static auto svs_clients = reinterpret_cast<client_t **>(0x836C6310);

// Function pointers

static auto Cbuf_AddText = reinterpret_cast<void (*)(int localClientNum, const char *text)>(0x82287F68);

static auto CG_GameMessage = reinterpret_cast<CG_GameMessage_t>(0x82127BF8);

static auto CL_ConsolePrint = reinterpret_cast<CL_ConsolePrint_t>(0x82168BB8);
static auto CL_RegisterFont = reinterpret_cast<CL_RegisterFont_t>(0x82174F88);

static auto Com_InitDvars = reinterpret_cast<Com_InitDvars_t>(0x8229FD90);

static auto DB_FindXAssetEntry = reinterpret_cast<DB_FindXAssetEntry_t>(0x821EE920);
static auto DB_FindXAssetHeader = reinterpret_cast<DB_FindXAssetHeader_t>(0x821EEBF0);
static auto DB_GetXAssetName = reinterpret_cast<DB_GetXAssetName_t>(0x821AB560);
static auto DB_LinkXAssetEntry = reinterpret_cast<DB_LinkXAssetEntry_t>(0x821EF3F0);
static auto DB_IsXAssetDefault = reinterpret_cast<DB_IsXAssetDefault_t>(0x821EEEB0);

static auto Dvar_FindMalleableVar = reinterpret_cast<Dvar_FindMalleableVar_t>(0x8232E100);
static auto Dvar_RegisterBool = reinterpret_cast<Dvar_RegisterBool_t>(0x8232F4B8);
static auto Dvar_RegisterFloat = reinterpret_cast<Dvar_RegisterFloat_t>(0x8232F540);

static auto G_ShutdownGame = reinterpret_cast<G_ShutdownGame_t>(0x82244378);

static auto Jump_Start = reinterpret_cast<Jump_Start_t>(0x820DAF00);

static auto PMem_AllocFromSource_NoDebug = reinterpret_cast<PMem_AllocFromSource_NoDebug_t>(0x823335F0);

static auto Scr_AddInt = reinterpret_cast<Scr_AddInt_t>(0x822BFAB8);
static auto Scr_AddUndefined = reinterpret_cast<Scr_AddUndefined_t>(0x822BFB60);
static auto GetEntity = reinterpret_cast<GetEntity_t>(0x82251470);
static auto Scr_ErrorInternal = reinterpret_cast<Scr_ErrorInternal_t>(0x822BD368);
static auto Scr_GetInt = reinterpret_cast<Scr_GetInt_t>(0x822BEB30);
static auto Scr_GetFloat = reinterpret_cast<float (*)(unsigned int index)>(0x822BEDD8);
static auto Scr_AddEntityNum = reinterpret_cast<void (*)(int entnum, unsigned int classnum)>(0x822BFBD0);
static auto Scr_RegisterFunction = reinterpret_cast<void (*)(int func, int type, unsigned int name)>(0x822B13E8);
static auto Scr_GetFunction = reinterpret_cast<unsigned int (*)(const char **pName, int *type)>(0x822660E8);
static auto Scr_GetMethod = reinterpret_cast<Scr_GetMethod_t>(0x822661A0);
static auto Scr_GetString = reinterpret_cast<Scr_GetString_t>(0x822BF108);
static auto SL_GetString = reinterpret_cast<Sl_GetString_t>(0x822B5CC8);
static auto Scr_GetNumParam = reinterpret_cast<Scr_GetNumParam_t>(0x822BFA70);
static auto Scr_AddString = reinterpret_cast<void (*)(char *value)>(0x822BFC68);
static auto Scr_NotifyNum =
    reinterpret_cast<void (*)(int entnum, unsigned int classnum, unsigned int stringValue, unsigned int paramcount)>(
        0x822BE548);

static auto ScrPlace_GetActivePlacement = reinterpret_cast<ScrPlace_GetActivePlacement_t>(0x821A69E8);

static auto PlayerCmd_GetViewmodel = reinterpret_cast<PlayerCmd_GetViewmodel_t>(0x82233538);
static auto PlayerCmd_UFO = reinterpret_cast<PlayerCmd_UFO_t>(0x82236588);

static auto va = reinterpret_cast<char *(*)(const char *format, ...)>(0x823365F0);

static auto UI_DrawBuildNumber = reinterpret_cast<UI_DrawBuildNumber_t>(0x822ECA88);
static auto UI_DrawText = reinterpret_cast<UI_DrawText_t>(0x822EC490);

static auto Weapon_RocketLauncher_Fire = reinterpret_cast<Weapon_RocketLauncher_Fire_t>(0x82271710);

static auto G_IRand = reinterpret_cast<int (*)(int min, int max)>(0x8226FC80);
static auto GetProtocolVersion = reinterpret_cast<int (*)()>(0x8232A320);
static auto BG_NetDataChecksum = reinterpret_cast<int (*)()>(0x820E0B50);
static auto SV_Cmd_TokenizeString = reinterpret_cast<void (*)(const char *text)>(0x822889F0);
static auto SV_DirectConnect = reinterpret_cast<void (*)(netadr_t from)>(0x822C8AB0);
static auto SV_Cmd_EndTokenizedString = reinterpret_cast<void (*)()>(0x82288A10);
static auto SV_SendClientGameState = reinterpret_cast<void (*)(client_t *cl)>(0x822C6DD0);
static auto SV_ClientEnterWorld = reinterpret_cast<void (*)(client_t *cl, usercmd_s *cmd)>(0x822C6F50);
static auto SV_ClientThink = reinterpret_cast<void (*)(client_t *cl, usercmd_s *cmd)>(0x822C7D60);
static auto SV_CalcPings = reinterpret_cast<void (*)()>(0x822CE380);
static auto G_SelectWeapon = reinterpret_cast<G_SelectWeapon_t>(0x82272800);

// Console commands (addresses taken from the developer's r437-dirty build)
struct cmd_function_s
{
    cmd_function_s *next;
    const char *name;
    void (*function)();
    unsigned int pad[2]; // safety padding, real struct is at most 12 bytes
};
static auto Cmd_AddCommandInternal =
    reinterpret_cast<void (*)(const char *cmdName, void (*function)(), cmd_function_s *allocedCmd)>(0x82288AC0);
static auto Cmd_AddServerCommandInternal =
    reinterpret_cast<void (*)(const char *cmdName, void (*function)(), cmd_function_s *allocedCmd)>(0x822881D0);
static auto Cbuf_AddServerText_f = reinterpret_cast<void (*)()>(0x822881C8);
static auto SV_Cmd_Argv = reinterpret_cast<const char *(*)(int arg)>(0x82287DC8);
// Starts the given map on the server: called as (0, mapName, 0)
static auto SV_SpawnServer = reinterpret_cast<void (*)(int unk0, const char *mapName, int unk1)>(0x822C4E20);

// Dvars
static auto Dvar_SetStringByName = reinterpret_cast<void (*)(const char *dvarName, const char *value)>(0x823303E8);

// Private match rules (recipe). While they are in use, the lobby takes the game type from
// them; when they are off, it takes ui_gametype. Same function as the menu script
// "setUsingMatchRulesData", but without the menu argument parser.
// Do NOT call the menu script handlers (e.g. setMatchRulesData 0x8230C3F0) from outside a
// menu: on bad arguments they call Com_Error, which freezes the console during drawing.
static auto MatchRules_SetUsing = reinterpret_cast<void (*)(bool useMatchRules)>(0x824967A0);

struct MatchRulesState
{
    int initialized;
    int usingMatchRules; // 1 = private match rules (recipe) in use
    char *buffer;        // 3072 bytes, DDL "mp/recipes.def"
};
static auto MatchRules_Get = reinterpret_cast<MatchRulesState *(*)()>(0x82496418);
// Copies the default rules of the game type into the buffer (also sets its "gametype"). Returns 0 if unknown.
static auto MatchRules_LoadDefaults = reinterpret_cast<int (*)(char *buffer, const char *gametype)>(0x82498E10);
// Applies the buffer: sets ui_gametype and g_gametype from it and sends it to the other consoles
static auto MatchRules_Commit = reinterpret_cast<void (*)(char *buffer)>(0x82499B68);

// Runs a function later from the command buffer (safe place, not during drawing)
static auto Cbuf_AddCall = reinterpret_cast<void (*)(int localClientNum, void (*function)(int localClientNum))>(0x82288080);
// What the menu script "StartServer" (System Link "START GAME") queues: starts ui_mapname
static auto UI_StartServer_Callback = reinterpret_cast<void (*)(int localClientNum)>(0x822EE0C8);

// Menus (TU24, found in the menu RAM dump)
// Menu script command "open <menu>": (UiContext *dc, itemDef_s *item, const char **args)
typedef void (*Script_Open_t)(void *dc, void *item, const char **args);
static auto Script_Open = reinterpret_cast<Script_Open_t>(0x8230F700);
// Reads the next token of a menu script and moves *p past it; returns 0 at the end
static auto String_Parse = reinterpret_cast<int (*)(const char **p, char *out, int len)>(0x822FEBA8);

// Draws one open menu: (UiContext *dc, menuDef_t *menu), returns true if it was drawn.
// Called by Menu_PaintAll (0x82311760) for the open menus from the topmost full screen menu upwards.
typedef bool (*Menu_Paint_t)(void *dc, void *menu);
static auto Menu_Paint = reinterpret_cast<Menu_Paint_t>(0x8230F138);
// Key press for the top menu: (UiContext *dc, menuDef_t *menu, int key, int down). Runs onKey / onESC.
// Keys seen in the menus: 1 = A, 2 = B, 27 = ESC; the summary pages switch with 6/19/23/31.
typedef void (*Menu_HandleKey_t)(void *dc, void *menu, int key, int down);
static auto Menu_HandleKey = reinterpret_cast<Menu_HandleKey_t>(0x82310AF0);
// UiContext layout (TU24): menuStack[16] at +0xA38, openMenuCount at +0xA78; menuDef_t: name at +4
const unsigned int UI_CONTEXT_MENU_STACK = 0xA38;
const unsigned int UI_CONTEXT_OPEN_MENU_COUNT = 0xA78;
// uiInfoArray: one UiContext per local client
const uintptr_t UI_INFO_ARRAY = 0x836E5AF8;
const unsigned int UI_CONTEXT_SIZE = 0x22A4;

// Localized text (asset type ASSET_TYPE_LOCALIZE_ENTRY), e.g. "MENU_STORE_CAPS" -> "Store"
struct LocalizeEntry
{
    const char *value;
    const char *name;
};

// Joining (System Link): party layer and server connect (TU24)
// Host: handler of the party message "pa_joinrequest" (party, info, from, msg)
typedef void (*Party_HandleJoinRequest_t)(void *party, void *info, netadr_t from, void *msg);
static auto Party_HandleJoinRequest = reinterpret_cast<Party_HandleJoinRequest_t>(0x8219AD88);
// Host: sends "pa_joinfailed" with a reason byte. 25/26/28-32 = "server is full" on the joining console
typedef void (*Party_SendJoinFailed_t)(void *party, netadr_t from, int reason);
static auto Party_SendJoinFailed = reinterpret_cast<Party_SendJoinFailed_t>(0x821986D8);
// Party of the running game, number of its members, total slots of a session
static auto Party_GetGameParty = reinterpret_cast<void *(*)()>(0x82186A30);
static auto Party_GetMemberCount = reinterpret_cast<int (*)(void *party)>(0x82187E98);
static auto Session_GetTotalSlots = reinterpret_cast<int (*)(void *session)>(0x823BB360);
// Out-of-band text packet, e.g. "error\nEXE_SERVERISFULL" from SV_DirectConnect
typedef void (*NET_OutOfBandPrint_t)(int sock, netadr_t adr, const char *data);
static auto NET_OutOfBandPrint = reinterpret_cast<NET_OutOfBandPrint_t>(0x822A9AF0);
// Party message dispatcher: looks the message name (msg + 1) up in the table at 0x8201A6B8
// ("pa_joinrequest", "pa_memberjoin", ...) and calls the handler. Returns 1 if handled.
// a6/a7 carry the sender's netadr_t as two 64-bit register halves, so they must stay 64-bit.
typedef int (*Party_DispatchMessage_t)(void *party, const char *msg, void *a5, unsigned __int64 a6, unsigned __int64 a7,
                                       void *a8);
static auto Party_DispatchMessage = reinterpret_cast<Party_DispatchMessage_t>(0x82198F40);

static auto SV_DropClient = reinterpret_cast<SV_DropClient_t>(0x822C66A8);

} // namespace mp
} // namespace iw5
