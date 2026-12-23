#pragma once
#include "renegade/bridge/ScriptDocumentService.h"
#include <functional>

namespace renegade::studio
{
    bool OpenAttachedScript(const bridge::StableId& id, std::function<void()> refresh, std::string& error);
}
