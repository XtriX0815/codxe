#pragma once

#include "pch.h"

namespace iw5
{
namespace mp
{
// Clean transition after a match:
// - while the "Summary" window (popup_summary) is open, the System Link lobby behind it is not drawn
// - while a "nextmatch" is pending, the Summary window cannot be closed (A/B/Start/Back are ignored)
class SummaryScreen : public Module
{
  public:
    SummaryScreen();
};

// True while the summary window is open for this local client (used to hide the branding there)
bool SummaryScreen_IsOpen(int localClientNum);
} // namespace mp
} // namespace iw5
