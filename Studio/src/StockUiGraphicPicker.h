#pragma once

#include <WickedEngine.h>
#include <functional>
#include <string>

namespace renegade::studio
{
    void ChooseStockOrCustomUiGraphic(const wi::helper::FileDialogParams& params,
        const std::function<void(std::string)>& selected);
}
