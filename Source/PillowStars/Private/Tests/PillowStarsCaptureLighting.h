#pragma once

#if WITH_EDITOR
#include "MaterialShared.h"
#include "Materials/Material.h"
#endif

// A capture records hundreds of frames in a single automation tick. A cold
// editor cache would otherwise draw the unlit fallback for the entire clip.
inline bool PreparePillowCaptureLighting(UPillowStarsCompanionRig* Rig)
{
#if WITH_EDITOR
    const auto Prepare = [&](UMaterialInterface* Surface)
    {
        UMaterial* Material = Surface ? Surface->GetMaterial() : nullptr;
        if (!Material) { return false; }
        Material->CacheShaders(EMaterialShaderPrecompileMode::Synchronous);
        auto* Resource = Material->GetMaterialResource(Rig->GetWorld()->GetFeatureLevel());
        if (!Resource) { return false; }
        Resource->FinishCompilation();
        return Resource->IsGameThreadShaderMapComplete();
    };
    if (!Prepare(Rig->GetMaterial(0))) { return false; }
    for (USceneComponent* Child : Rig->GetAttachChildren())
    {
        if (auto* Patch = Cast<UStaticMeshComponent>(Child)) { return Prepare(Patch->GetMaterial(0)); }
    }
    return false;
#else
    return true;
#endif
}
