#pragma once

#include "pch.h"

namespace iw5
{
namespace mp
{
class GSC : public Module
{
  public:
    GSC();
};

// Next match over the lobby (command "nextmatch <map> <gametype>"), called every UI frame
void NextMatch_Frame();
// Status text for the screen while a next match is pending, otherwise nullptr
const char *NextMatch_Status();
// True while a "nextmatch" is waiting to start (the summary window may not be closed then)
bool NextMatch_IsPending();
} // namespace mp
} // namespace iw5
