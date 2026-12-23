#pragma once

#include "renegade/bridge/VegetationService.h"

namespace renegade::bridge
{
    // The tile is a crop of the bundled sheet. Browsing the picker does not
    // import textures or write to an open project.
    struct StockGrassPreview
    {
        std::string path;
        XMFLOAT4 crop = {};
    };

    StockGrassPreview GetStockGrassPreview(StockGrassPreset preset);

    // Supply the same set of reviewed atlases for an entire gesture. Each
    // layer keeps its own mask, profile and history entry in the shared state.
    VegetationPaintResult PaintWickedVegetationMix(
        wi::scene::Scene& scene, wi::terrain::Terrain& terrain,
        const XMFLOAT3& center, float radius, VegetationStrokeState& stroke,
        const std::vector<GrassAtlas>& plants);
}
