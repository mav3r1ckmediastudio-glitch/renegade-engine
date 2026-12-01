#pragma once

#include <WickedEngine.h>
#include <functional>
#include <string>

namespace renegade::studio
{
    void ChooseStockEnvironmentModel(const std::function<void(std::string)>& selected);
    void ChooseStockVehiclePrefab(const std::function<void(std::string)>& selected);
    void ChooseStockOrCustomUiGraphic(const wi::helper::FileDialogParams& params,
        const std::function<void(std::string)>& selected);
}
