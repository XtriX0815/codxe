#include "pch.h"
#include "custom_maps.h"

namespace iw5
{
namespace mp
{
namespace
{
// Map info for the map list and its preview box: (field "longname"/"description"/"mapimage", map name)
// Returns a localize key. For "more_maps" the game answers DLC_MAPSTORE / DLC_MAPS_DESC / loadscreen_mp_bonusmaps.
// .text:822ED2C0 (TU24)
typedef const char *(*UI_GetCategoryMapInfo_t)(const char *field, const char *mapName);
UI_GetCategoryMapInfo_t UI_GetCategoryMapInfo = reinterpret_cast<UI_GetCategoryMapInfo_t>(0x822ED2C0);

// "GET MORE MAPS" text of the row and of the preview title
const char *const ROW_KEY = "DLC_MAPSTORE";
const char *const ROW_TEXT = "CUSTOM MAPS";
// Description of the row: DLC_MAPS_DESC is shared with "Bonus Maps", so the row gets its own key.
// DLC_MAPS_DESC_LOCKED ("Download bonus multiplayer maps.") is only used for locked map packs on Xbox LIVE.
const char *const DESC_KEY = "DLC_MAPS_DESC_LOCKED";
const char *const DESC_TEXT = "Custom maps - coming soon.";

Detour UI_GetCategoryMapInfo_Detour;

bool IsInGame()
{
    const dvar_t *inGame = Dvar_FindMalleableVar("cl_ingame");
    return inGame && inGame->current.enabled;
}

void SetLocalizedText(const char *name, const char *value)
{
    LocalizeEntry *entry = reinterpret_cast<LocalizeEntry *>(DB_FindXAssetHeader(ASSET_TYPE_LOCALIZE_ENTRY, name, 0));
    if (entry && entry->value != value)
        entry->value = value;
}

const char *UI_GetCategoryMapInfo_Hook(const char *field, const char *mapName)
{
    if (field && mapName && _stricmp(mapName, "more_maps") == 0 && _stricmp(field, "description") == 0)
        return DESC_KEY;

    return UI_GetCategoryMapInfo_Detour.GetOriginal<UI_GetCategoryMapInfo_t>()(field, mapName);
}
} // namespace

void CustomMapsPlaceholder_Frame()
{
    if (IsInGame())
        return;

    SetLocalizedText(ROW_KEY, ROW_TEXT);
    SetLocalizedText(DESC_KEY, DESC_TEXT);
}

CustomMapsPlaceholder::CustomMapsPlaceholder()
{
    UI_GetCategoryMapInfo_Detour = Detour(UI_GetCategoryMapInfo, UI_GetCategoryMapInfo_Hook);
    UI_GetCategoryMapInfo_Detour.Install();
}
} // namespace mp
} // namespace iw5
