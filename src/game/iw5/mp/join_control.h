#pragma once

#include "pch.h"

namespace iw5
{
namespace mp
{
// LAN party helper: tells scripts when a player could not join because all slots are taken,
// and can hold the rejection back for a short time so a script can free a slot (e.g. kick a bot).
//
// Dvars for scripts:
//   codxe_join_full_count  (set by the plugin)  +1 for every player who found the game full
//   codxe_join_full_name   (set by the plugin)  name of that player, if known
//   codxe_slots_max        (set by the plugin)  slots of the session (updated on every join request)
//   codxe_slots_used       (set by the plugin)  occupied slots (updated on every join request)
//   codxe_join_grace_ms    (set by the script) hold time in ms (0 = off = normal game behaviour, max 15000)
// Diagnostics: codxe:\logs\join_log.txt
class JoinControl : public Module
{
  public:
    JoinControl();
};
} // namespace mp
} // namespace iw5
