#include "pch.h"
#include "branding.h"
#include "gsc.h"
#include "mods.h"
#include "summary.h"
#include "custom_maps.h"

void DrawBranding(int localClientNum)
{
    const iw5::mp::ScreenPlacement *placement =
        iw5::mp::ScrPlace_GetActivePlacement((iw5::mp::LocalClientNum_t)localClientNum);
    const char *text = branding::GetBrandingString();
    const float color_white_rgba[4] = {1.0f, 1.0f, 1.0f, 0.5f};

    const float x = -105.0f;
    const float y = 10.0f;

    iw5::mp::UI_DrawText(placement, text, 64, iw5::mp::sharedUiInfo->assets.consoleFont, x, y, 0, 0, 0.2,
                         color_white_rgba, 0);

    // Shows a pending "nextmatch" below the branding (test help)
    const char *status = iw5::mp::NextMatch_Status();
    if (status)
        iw5::mp::UI_DrawText(placement, status, 96, iw5::mp::sharedUiInfo->assets.consoleFont, x, y + 30.0f, 0, 0,
                             0.2, color_white_rgba, 0);
}

Detour UI_DrawBuildNumber_Detour;

void UI_DrawBuildNumber_Hook(iw5::mp::LocalClientNum_t localClientNum)
{
    // Summary window after a match: no version number and no branding, only the summary on black
    if (!iw5::mp::SummaryScreen_IsOpen(localClientNum))
    {
        UI_DrawBuildNumber_Detour.GetOriginal<iw5::mp::UI_DrawBuildNumber_t>()(localClientNum);
        DrawBranding(localClientNum);
    }

    // Runs every UI frame, also in the System Link lobby
    if (localClientNum == iw5::mp::LOCAL_CLIENT_0)
    {
        iw5::mp::NextMatch_Frame();
        iw5::mp::ModSwitcher_Frame();
        iw5::mp::CustomMapsPlaceholder_Frame();
    }
}

Branding::Branding()
{
    UI_DrawBuildNumber_Detour = Detour(iw5::mp::UI_DrawBuildNumber, UI_DrawBuildNumber_Hook);
    UI_DrawBuildNumber_Detour.Install();
}
