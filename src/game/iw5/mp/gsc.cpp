#include "pch.h"
#include "gsc.h"
#include "bots.h"
#include "common/gsc_registry.h"
#include "common/script_files.h"

namespace iw5
{
namespace mp
{

namespace
{
const int CONTENTS_PLAYERCLIP = 0x10000;
static const unsigned int GSC_TOKEN_OPENFILE = 0x99;
static const unsigned int GSC_TOKEN_CLOSEFILE = 0x9A;
static const unsigned int GSC_TOKEN_FPRINTLN = 0x9B;
static const unsigned int GSC_TOKEN_FREADLN = 0x9D;

void CloseAllScriptFiles()
{
    script_files::CloseAll();
}

// Log/file safety (XtriX): files written by scripts are limited in size and written out regularly
const long SCRIPT_FILE_MAX_BYTES = 1024 * 1024; // 1 MB per file, further lines are ignored
const DWORD SCRIPT_FILE_FLUSH_MS = 5000;        // write the buffer to disk at least every 5 s
const size_t SCRIPT_FILE_MAX_LINE = 1024;       // longer lines are cut
long g_scriptFileBytes[script_files::MAX_HANDLES];
DWORD g_scriptFileLastFlush[script_files::MAX_HANDLES];

// Only plain names or sub folders inside the mod folder: no drive, no absolute path, no ".."
bool IsSafeScriptFileName(const char *name)
{
    if (!name || !*name || *name == '/' || *name == '\\')
        return false;
    if (strchr(name, ':') || strstr(name, ".."))
        return false;
    for (const char *c = name; *c; ++c)
    {
        const unsigned char ch = static_cast<unsigned char>(*c);
        if (ch < ' ' || ch == '*' || ch == '?' || ch == '"' || ch == '<' || ch == '>' || ch == '|')
            return false;
    }
    return true;
}

void GScr_OpenFile()
{
    if (Scr_GetNumParam() != 2)
    {
        DbgPrint("[codxe][IW5][GSC] openfile expects 2 parameters\n");
        Scr_ErrorInternal();
        return;
    }

    const char *mode = Scr_GetString(1);
    const char *file_mode = nullptr;
    if (!_stricmp(mode, "read"))
        file_mode = "rt";
    else if (!_stricmp(mode, "write"))
        file_mode = "wt";
    else if (!_stricmp(mode, "append"))
        file_mode = "at";
    else
    {
        DbgPrint("[codxe][IW5][GSC] openfile received invalid mode '%s'\n", mode);
        Scr_AddInt(0);
        return;
    }

    const char *filename = Scr_GetString(0);
    if (!IsSafeScriptFileName(filename))
    {
        DbgPrint("[codxe][IW5][GSC] openfile rejected file name '%s'\n", filename ? filename : "");
        Scr_AddInt(script_files::OPEN_FAILED);
        return;
    }

    const std::string path = Config::ResolveModPath(filename);
    if (path.empty())
    {
        DbgPrint("[codxe][IW5][GSC] openfile needs an active mod\n");
        Scr_AddInt(script_files::OPEN_FAILED);
        return;
    }
    if (file_mode[0] == 'w' || file_mode[0] == 'a')
        filesystem::CreateParentDirectories(path.c_str());

    int handle = script_files::Open(path.c_str(), file_mode);
    if (handle == script_files::NO_FREE_HANDLES)
    {
        DbgPrint("[codxe][IW5][GSC] openfile exhausted its file handles\n");
        handle = script_files::OPEN_FAILED;
    }

    FILE *file = script_files::Get(handle);
    if (file)
    {
        long size = 0;
        if (file_mode[0] != 'r')
        {
            // Bigger buffer: lines are collected in memory and written in blocks
            setvbuf(file, nullptr, _IOFBF, 16 * 1024);
            if (file_mode[0] == 'a' && fseek(file, 0, SEEK_END) == 0)
                size = ftell(file);
        }
        g_scriptFileBytes[handle - 1] = size > 0 ? size : 0;
        g_scriptFileLastFlush[handle - 1] = GetTickCount();
    }

    Scr_AddInt(handle);
}

void GScr_CloseFile()
{
    if (Scr_GetNumParam() != 1)
    {
        DbgPrint("[codxe][IW5][GSC] closefile expects 1 parameter\n");
        Scr_ErrorInternal();
        return;
    }

    const int handle = Scr_GetInt(0);
    if (!script_files::IsValidHandle(handle))
    {
        DbgPrint("[codxe][IW5][GSC] closefile received invalid handle %d\n", handle);
        Scr_AddInt(0);
        return;
    }

    if (!script_files::Get(handle))
    {
        Scr_AddInt(0);
        return;
    }

    const int result = script_files::Close(handle);
    Scr_AddInt(result == 0);
}

void GScr_ReadLine()
{
    if (Scr_GetNumParam() != 1)
    {
        DbgPrint("[codxe][IW5][GSC] freadln expects 1 parameter\n");
        Scr_ErrorInternal();
        return;
    }

    const int handle = Scr_GetInt(0);
    FILE *file = script_files::Get(handle);
    if (!file)
    {
        DbgPrint("[codxe][IW5][GSC] freadln received invalid handle %d\n", handle);
        Scr_AddUndefined();
        return;
    }

    char line[4096];
    if (!fgets(line, sizeof(line), file))
    {
        Scr_AddUndefined();
        return;
    }

    size_t length = strlen(line);
    while (length && (line[length - 1] == '\n' || line[length - 1] == '\r'))
        line[--length] = '\0';

    Scr_AddString(line);
}

void GScr_WriteLine()
{
    if (Scr_GetNumParam() != 2)
    {
        DbgPrint("[codxe][IW5][GSC] fprintln expects 2 parameters\n");
        Scr_ErrorInternal();
        return;
    }

    const int handle = Scr_GetInt(0);
    FILE *file = script_files::Get(handle);
    if (!file)
    {
        DbgPrint("[codxe][IW5][GSC] fprintln received invalid handle %d\n", handle);
        Scr_AddInt(0);
        return;
    }

    const char *contents = Scr_GetString(1);
    if (!contents)
        contents = "";
    size_t length = strlen(contents);
    if (length > SCRIPT_FILE_MAX_LINE)
        length = SCRIPT_FILE_MAX_LINE;

    // Size limit reached: ignore further lines
    long &bytes = g_scriptFileBytes[handle - 1];
    if (bytes + static_cast<long>(length) + 1 > SCRIPT_FILE_MAX_BYTES)
    {
        Scr_AddInt(0);
        return;
    }

    const bool ok = fwrite(contents, 1, length, file) == length && fputc('\n', file) != EOF;
    if (ok)
        bytes += static_cast<long>(length) + 1;

    // Write out regularly so little is lost if the match ends unexpectedly
    const DWORD now = GetTickCount();
    if (now - g_scriptFileLastFlush[handle - 1] >= SCRIPT_FILE_FLUSH_MS)
    {
        fflush(file);
        g_scriptFileLastFlush[handle - 1] = now;
    }

    Scr_AddInt(ok ? 1 : 0);
}
} // namespace

void PlayerCmd_SetClientFlags(scr_entref_t entref)
{
    gentity_s *ent = GetEntity(entref);
    if (!ent->client)
        Scr_ErrorInternal();

    ent->client->flags = Scr_GetInt(1);
}

void PlayerCmd_GetClientFlags(scr_entref_t entref)
{
    const gentity_s *ent = GetEntity(entref);
    if (!ent->client)
        Scr_ErrorInternal();

    Scr_AddInt(ent->client->flags);
}

void PlayerCmd_SetEntityFlags(scr_entref_t entref)
{
    gentity_s *ent = GetEntity(entref);
    ent->flags = Scr_GetInt(1);
}

void PlayerCmd_GetEntityFlags(scr_entref_t entref)
{
    const gentity_s *ent = GetEntity(entref);
    Scr_AddInt(ent->flags);
}

void GScr_CbufAddText(scr_entref_t)
{
    if (Scr_GetNumParam() != 2)
    {
        DbgPrint("[codxe][IW5][GSC] exec expects 1 parameter\n");
        Scr_ErrorInternal();
        return;
    }

    Cbuf_AddText(0, Scr_GetString(1));
}

void DisableBrushCollisionAtOrigin(scr_entref_t entref)
{
    if (!cm->isInUse)
    {
        DbgPrint("ERROR cm not in use\n");
        return;
    }

    const gentity_s *ent = GetEntity(entref);

    // Make a local copy of the origin
    float origin[3];
    origin[0] = ent->r.currentOrigin[0];
    origin[1] = ent->r.currentOrigin[1];
    origin[2] = ent->r.currentOrigin[2] - 1.0f; // Slightly lower to ensure we're within the brush

    std::vector<unsigned short> brush_indices;

    for (unsigned short i = 0; i < cm->info.numBrushes; i++)
    {
        const Bounds &bounds = cm->info.brushBounds[i];
        // Check if the point is inside the AABB
        if (
            // Check if the brush is a playerclip
            cm->info.brushContents[i] & CONTENTS_PLAYERCLIP &&
            // Check if the origin is within the bounds
            (origin[0] >= bounds.midPoint[0] - bounds.halfSize[0] &&
             origin[0] <= bounds.midPoint[0] + bounds.halfSize[0]) &&
            (origin[1] >= bounds.midPoint[1] - bounds.halfSize[1] &&
             origin[1] <= bounds.midPoint[1] + bounds.halfSize[1]) &&
            (origin[2] >= bounds.midPoint[2] - bounds.halfSize[2] &&
             origin[2] <= bounds.midPoint[2] + bounds.halfSize[2]))
        {
            brush_indices.push_back(i);
        }
    }

    if (brush_indices.empty())
    {
        CG_GameMessage(LOCAL_CLIENT_0, "^1No Brushes found at origin!");
        return;
    }

    std::string brush_indices_str = "^2Disabled playerclip on brushes ";
    for (unsigned short i = 0; i < brush_indices.size(); i++) // Fixed: initialize i to 0
    {
        cm->info.brushContents[brush_indices[i]] &= ~CONTENTS_PLAYERCLIP; // Fixed: use brush_indices[i] as index
        brush_indices_str += std::to_string(static_cast<unsigned long long>(brush_indices[i])) +
                             (i < brush_indices.size() - 1 ? ", " : "");
    }
    CG_GameMessage(LOCAL_CLIENT_0, brush_indices_str.c_str());
}

cmd_function_s SV_Map_f_VAR;
cmd_function_s SV_Map_f_VAR_SERVER;

// Server side of the 'map' console command: map <mapname>
// The game type is set beforehand, e.g. exec("set g_gametype dom").
void SV_Map_f()
{
    const char *mapName = SV_Cmd_Argv(1);
    if (mapName && mapName[0])
        SV_SpawnServer(0, mapName, 0);
}

// ---------------------------------------------------------------------------
// nextmatch <map> <gametype>
// Remembers map and game type. After the level has ended and the host is back
// in the System Link lobby, map and game type are applied like in the lobby
// menu and the match is started like "START GAME" in the System Link menu.
// This way every console in the party loads the new map the normal way.
// ---------------------------------------------------------------------------
cmd_function_s NextMatch_f_VAR;
cmd_function_s NextMatch_f_VAR_SERVER;

char g_nextMap[64];
char g_nextGametype[32];
// 0 = nothing, 1 = waiting for lobby, 2..7 = steps in the lobby (see NextMatch_Frame)
int g_nextState = 0;
int g_nextFrames = 0;
// Set when the start was queued; stays set until the new match runs (summary stays clean meanwhile)
bool g_nextStarting = false;

// Delays in UI frames (about 60 per second). After the match the "Summary"
// window is open in the lobby; it stays visible for about 5 seconds
// (lobby hidden behind it, see summary.cpp).
const int NEXTMATCH_WAIT_LOBBY = 300;  // ~5 s in the lobby (summary window open) before the first step
const int NEXTMATCH_WAIT_STEP = 15;    // ~0.25 s between the steps

void NextMatch_f()
{
    const char *mapName = SV_Cmd_Argv(1);
    const char *gametype = SV_Cmd_Argv(2);
    if (!mapName || !mapName[0] || !gametype || !gametype[0])
    {
        DbgPrint("[codxe][IW5] nextmatch expects <map> <gametype>\n");
        return;
    }

    strncpy_s(g_nextMap, sizeof(g_nextMap), mapName, _TRUNCATE);
    strncpy_s(g_nextGametype, sizeof(g_nextGametype), gametype, _TRUNCATE);
    g_nextState = 1;
    g_nextFrames = 0;
    DbgPrint("[codxe][IW5] nextmatch: %s %s\n", g_nextMap, g_nextGametype);
}

bool NextMatch_IsPending()
{
    return g_nextState != 0 || g_nextStarting;
}

const char *NextMatch_Status()
{
    static char status[160];
    static const char *names[] = {"",
                                  "waiting for lobby",
                                  "next: set map",
                                  "SETTING MAP...",
                                  "map set, next: match rules",
                                  "SETTING MATCH RULES...",
                                  "rules set, next: start",
                                  "STARTING (START GAME)..."};
    if (g_nextState <= 0 || g_nextState > 7)
        return nullptr;

    _snprintf_s(status, sizeof(status), _TRUNCATE, "^3Next match: %s %s - step %d: %s", g_nextMap, g_nextGametype,
                g_nextState, names[g_nextState]);
    return status;
}

// Each risky step is announced on screen one step BEFORE it runs. If the console
// freezes, the photo of the last visible line shows which step it was.
void NextMatch_Frame()
{
    if (g_nextState == 0)
        return;

    // Still in the match (or loading): wait
    const dvar_t *inGame = Dvar_FindMalleableVar("cl_ingame");
    if (inGame && inGame->current.enabled)
    {
        g_nextFrames = 0;
        return;
    }

    g_nextFrames++;

    switch (g_nextState)
    {
    case 1: // in the lobby, wait
        if (g_nextFrames >= NEXTMATCH_WAIT_LOBBY)
        {
            g_nextState = 2;
            g_nextFrames = 0;
        }
        break;

    case 2: // announce
    case 4:
    case 6:
        if (g_nextFrames >= NEXTMATCH_WAIT_STEP)
        {
            g_nextState++;
            g_nextFrames = 0;
        }
        break;

    case 3: // map (+ ui_gametype)
        if (g_nextFrames >= 10)
        {
            Dvar_SetStringByName("ui_mapname", g_nextMap);
            Dvar_SetStringByName("ui_gametype", g_nextGametype);
            g_nextState = 4;
            g_nextFrames = 0;
        }
        break;

    case 5: // match rules: load the default rules of the new game type and apply them
        if (g_nextFrames >= 10)
        {
            MatchRulesState *rules = MatchRules_Get();
            if (rules && rules->usingMatchRules && rules->buffer)
            {
                if (MatchRules_LoadDefaults(rules->buffer, g_nextGametype))
                    MatchRules_Commit(rules->buffer);
            }
            g_nextState = 6;
            g_nextFrames = 0;
        }
        break;

    case 7: // start, exactly like "START GAME" in the System Link menu (menu script StartServer)
        if (g_nextFrames >= 10)
        {
            g_nextState = 0;
            g_nextStarting = true;
            Dvar_SetStringByName("ui_mapname", g_nextMap);
            Dvar_SetStringByName("ui_gametype", g_nextGametype);
            Dvar_SetStringByName("g_gametype", g_nextGametype);
            Cbuf_AddCall(0, UI_StartServer_Callback);
        }
        break;
    }
}

Detour PlayerCmd_GetViewmodel_Detour;
Detour Scr_GetFunction_Detour;

unsigned int Scr_GetFunction_Hook(const char **pName, int *type)
{
    const unsigned int result = Scr_GetFunction_Detour.GetOriginal<decltype(Scr_GetFunction)>()(pName, type);

    if (!pName)
    {
        // A new level is starting: the started next match has arrived
        g_nextStarting = false;
        CloseAllScriptFiles();
        ResetBotState();
        // Retail registers addtestclient (0xEE), but its implementation is empty.
        Scr_RegisterFunction(reinterpret_cast<int>(GScr_AddTestClient), 0, 0xEE);
        Scr_RegisterFunction(reinterpret_cast<int>(GScr_OpenFile), 0, GSC_TOKEN_OPENFILE);
        Scr_RegisterFunction(reinterpret_cast<int>(GScr_CloseFile), 0, GSC_TOKEN_CLOSEFILE);
        Scr_RegisterFunction(reinterpret_cast<int>(GScr_WriteLine), 0, GSC_TOKEN_FPRINTLN);
        Scr_RegisterFunction(reinterpret_cast<int>(GScr_ReadLine), 0, GSC_TOKEN_FREADLN);
    }

    return result;
}

namespace
{
static const gsc::Entry<BuiltinMethod> methods[] = {
    {"setclientflags", PlayerCmd_SetClientFlags, BUILTIN_ANY},
    {"getclientflags", PlayerCmd_GetClientFlags, BUILTIN_ANY},
    {"setentityflags", PlayerCmd_SetEntityFlags, BUILTIN_ANY},
    {"getentityflags", PlayerCmd_GetEntityFlags, BUILTIN_ANY},
    {"disablebrushcollisionatorigin", DisableBrushCollisionAtOrigin, BUILTIN_ANY},
    {"exec", GScr_CbufAddText, BUILTIN_ANY},
    {"botaction", PlayerCmd_BotAction, BUILTIN_ANY},
    {"botstop", PlayerCmd_BotStop, BUILTIN_ANY},
    {"botmovement", PlayerCmd_BotMovement, BUILTIN_ANY},
    {"botmeleeparams", PlayerCmd_BotMeleeParams, BUILTIN_ANY},
    {"botremoteangles", PlayerCmd_BotRemoteAngles, BUILTIN_ANY},
    {"botangles", PlayerCmd_BotAngles, BUILTIN_ANY},
};
} // namespace

void PlayerCmd_GetViewmodel_Hook(scr_entref_t entref)
{
    if (Scr_GetNumParam() > 0)
    {
        const char *selector = Scr_GetString(0);
        const gsc::Entry<BuiltinMethod> *method = gsc::Find(selector, methods);
        if (method)
        {
            method->actionFunc(entref);
            return;
        }
    }

    PlayerCmd_GetViewmodel_Detour.GetOriginal<PlayerCmd_GetViewmodel_t>()(entref);
}

GSC::GSC()
{
    Scr_GetFunction_Detour = Detour(Scr_GetFunction, Scr_GetFunction_Hook);
    Scr_GetFunction_Detour.Install();

    PlayerCmd_GetViewmodel_Detour = Detour(PlayerCmd_GetViewmodel, PlayerCmd_GetViewmodel_Hook);
    PlayerCmd_GetViewmodel_Detour.Install();

    Cmd_AddCommandInternal("map", Cbuf_AddServerText_f, &SV_Map_f_VAR);
    Cmd_AddServerCommandInternal("map", SV_Map_f, &SV_Map_f_VAR_SERVER);

    Cmd_AddCommandInternal("nextmatch", Cbuf_AddServerText_f, &NextMatch_f_VAR);
    Cmd_AddServerCommandInternal("nextmatch", NextMatch_f, &NextMatch_f_VAR_SERVER);
}
} // namespace mp
} // namespace iw5
