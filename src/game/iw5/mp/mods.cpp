#include "pch.h"
#include "mods.h"

namespace iw5
{
namespace mp
{
namespace
{
const char *const MODS_DIRECTORY = "codxe:\\mods";

// The STORE entry is only enabled when the UI expression "isManifestDownloaded()" is true
// (Live store data). Offline it is false, so the entry is grey and does nothing.
// Make the expression always true (only the menu expression, not the game function itself):
// .text:822E8E0C                 bl        0x823CFE88        ->  li r3, 1
const uintptr_t IS_MANIFEST_DOWNLOADED_CALL = 0x822E8E0C;
const uint32_t IS_MANIFEST_DOWNLOADED_CALL_ORIGINAL = 0x480E707D;
const uint32_t LI_R3_1 = 0x38600001;

char g_storeText[96] = {};
const char *const STORE_DESC_TEXT = "Switch the active mod. It is used from the next match on.";

Detour Script_Open_Detour;

bool IsInGame()
{
    const dvar_t *inGame = Dvar_FindMalleableVar("cl_ingame");
    return inGame && inGame->current.enabled;
}

bool IsSafeModName(const char *name)
{
    if (!name || !*name || strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
        return false;
    for (const char *c = name; *c; ++c)
        if (static_cast<unsigned char>(*c) < ' ' || *c == '/' || *c == '\\' || *c == ':' || *c == '"')
            return false;
    return true;
}

bool LessNoCase(const std::string &left, const std::string &right)
{
    return _stricmp(left.c_str(), right.c_str()) < 0;
}

std::vector<std::string> ListMods()
{
    std::vector<std::string> mods;
    const std::string pattern = filesystem::JoinPath(MODS_DIRECTORY, "*");
    WIN32_FIND_DATAA data;
    HANDLE search = FindFirstFileA(pattern.c_str(), &data);
    if (search != INVALID_HANDLE_VALUE)
    {
        do
        {
            if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && IsSafeModName(data.cFileName))
                mods.push_back(data.cFileName);
        } while (FindNextFileA(search, &data));
        FindClose(search);
    }
    std::sort(mods.begin(), mods.end(), LessNoCase);
    return mods;
}

// Next entry of: "" (no mod), mod 1, mod 2, ... , back to ""
std::string NextMod(const char *current)
{
    const std::vector<std::string> mods = ListMods();
    if (mods.empty())
        return std::string();

    if (!current || !*current)
        return mods[0];

    for (size_t i = 0; i < mods.size(); ++i)
    {
        if (_stricmp(mods[i].c_str(), current) == 0)
            return i + 1 < mods.size() ? mods[i + 1] : std::string();
    }

    // Active mod folder no longer exists: start at the first one
    return mods[0];
}

void UpdateStoreText()
{
    const char *active = Config::GetActiveMod();
    char upper[64];
    strncpy_s(upper, sizeof(upper), (active && *active) ? active : "none", _TRUNCATE);
    _strupr_s(upper, sizeof(upper));
    _snprintf_s(g_storeText, sizeof(g_storeText), _TRUNCATE, "MOD: %s", upper);
}

void SetLocalizedText(const char *name, const char *value)
{
    LocalizeEntry *entry = reinterpret_cast<LocalizeEntry *>(DB_FindXAssetHeader(ASSET_TYPE_LOCALIZE_ENTRY, name, 0));
    if (entry && entry->value != value)
        entry->value = value;
}

bool IsStoreMenu(const char *menuName)
{
    return _stricmp(menuName, "mw3_ingame_store") == 0 || _strnicmp(menuName, "popup_xbox_store_option", 23) == 0;
}

void OnStorePressed(const char *menuName)
{
    // In a match the entry must not change anything
    if (IsInGame())
        return;

    const std::string next = NextMod(Config::GetActiveMod());
    Config::SetActiveMod(next.c_str());
    UpdateStoreText();

    // The store entry ran "forcenosplitscreencontrol main_STORE" before opening this menu; undo it
    if (_stricmp(menuName, "mw3_ingame_store") == 0)
        Cbuf_AddText(0, "forcesplitscreencontrol main_STORE\n");
}

void Script_Open_Hook(void *dc, void *item, const char **args)
{
    // Peek at the menu name without consuming it
    const char *peek = args ? *args : nullptr;
    char menuName[1024];
    if (peek && String_Parse(&peek, menuName, sizeof(menuName)) && IsStoreMenu(menuName))
    {
        *args = peek; // swallow the store menu
        OnStorePressed(menuName);
        return;
    }

    Script_Open_Detour.GetOriginal<Script_Open_t>()(dc, item, args);
}

void EnableStoreEntry()
{
    volatile uint32_t *instruction = reinterpret_cast<volatile uint32_t *>(IS_MANIFEST_DOWNLOADED_CALL);
    if (*instruction != IS_MANIFEST_DOWNLOADED_CALL_ORIGINAL)
    {
        DbgPrint("[codxe][IW5][Mods] unexpected code at %08X, store entry stays disabled\n",
                 IS_MANIFEST_DOWNLOADED_CALL);
        return;
    }
    *instruction = LI_R3_1;
    KeFlushCacheRange(reinterpret_cast<void *>(IS_MANIFEST_DOWNLOADED_CALL), sizeof(uint32_t));
}
} // namespace

void ModSwitcher_Frame()
{
    // Only needed in the menus; in a match nothing is changed
    if (IsInGame())
        return;

    if (!g_storeText[0])
        UpdateStoreText();

    SetLocalizedText("MENU_STORE_CAPS", g_storeText);
    SetLocalizedText("MENU_STORE_DESC", STORE_DESC_TEXT);
}

ModSwitcher::ModSwitcher()
{
    EnableStoreEntry();

    Script_Open_Detour = Detour(Script_Open, Script_Open_Hook);
    Script_Open_Detour.Install();
}
} // namespace mp
} // namespace iw5
