#pragma once

#include <WickedEngine.h>
#include <string>

namespace renegade::bridge
{
    class DiagnosticService;
    struct ImportedSceneSummary;
    void CaptureCharacterReviewFrame(const wi::graphics::Texture& frame);
    void RecordCharacterTextureEvidence(DiagnosticService& diagnostics, const wi::scene::Scene& scene);

    // Opt-in cold-process diagnostics for material, slot, decoded GPU state and input digest.
    std::string CharacterTextureEvidence(const wi::scene::Scene& scene, bool fittedTemplate, bool checkPortableNames = false);

    // Reserved embedded image keys are validated against actual retained bytes.
    size_t EmbeddedCharacterImageSize(const wi::scene::MaterialComponent::TextureMap& slot);

    // Fitted templates contain only the character and its attached equipment.
    // In authored levels, select materials by actual NPC mesh usage instead.
    bool SerializeCharacterTextures(wi::scene::Scene& scene, wi::Archive& archive,
        bool fittedTemplate, std::string& error, ImportedSceneSummary* serializedSummary = nullptr);
}
