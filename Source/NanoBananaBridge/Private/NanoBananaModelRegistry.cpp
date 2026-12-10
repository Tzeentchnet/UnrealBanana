#include "NanoBananaModelRegistry.h"
#include "NanoBananaSettings.h"

#define LOCTEXT_NAMESPACE "NanoBananaModelRegistry"

namespace
{
    using EA = ENanoBananaAspect;
    using ER = ENanoBananaResolution;
    using ET = ENanoBananaThinkingLevel;

    TArray<EA> BaseAspects()
    {
        return { EA::R1x1, EA::R16x9, EA::R9x16, EA::R4x3, EA::R3x4, EA::R3x2, EA::R2x3, EA::R21x9, EA::R5x4, EA::R4x5 };
    }

    TArray<EA> ExtendedAspects()
    {
        TArray<EA> A = BaseAspects();
        A.Append({ EA::R4x1, EA::R1x4, EA::R8x1, EA::R1x8 });
        return A;
    }

    TArray<FNanoBananaModelInfo> BuildTable()
    {
        TArray<FNanoBananaModelInfo> T;

        // Sources: docs/roadmap.md, "Vendor landscape (2026-12-09)". Values
        // marked "unverified" are best guesses for the model family; correct
        // them here when the vendor documents them.
        {
            FNanoBananaModelInfo M;
            M.Model = ENanoBananaModel::NanoBanana3;
            M.DisplayName = LOCTEXT("NB3", "Nano Banana 3");
            M.GoogleModelId = TEXT("gemini-nano-banana-3");
            M.GoogleApi = ENanoBananaGoogleApi::Interactions; // Google documents NB3 on Interactions only.
            M.FalTextToImageSlug = TEXT("google/nano-banana-3");
            M.FalEditSlug = TEXT("google/nano-banana-3/edit");
            M.ReplicateModel = TEXT("google/nano-banana-3");
            M.Resolutions = { ER::Res1K, ER::Res2K, ER::Res4K, ER::Res8K };
            M.Aspects = ExtendedAspects();
            M.MaxReferenceImages = 14;
            M.ThinkingLevels = { ET::Minimal, ET::Medium, ET::High }; // Interactions docs; default medium
            M.bSupportsTransparency = true;
            M.bGoogleSeed = false; // NB3 docs mention neither seed nor candidateCount.
            M.bSupportsMask = true;
            T.Add(M);
        }
        {
            FNanoBananaModelInfo M;
            M.Model = ENanoBananaModel::NanoBanana2_1;
            M.DisplayName = LOCTEXT("NB21", "Nano Banana 2.1");
            M.GoogleModelId = TEXT("gemini-nano-banana-2.1");
            M.GoogleApi = ENanoBananaGoogleApi::Interactions;
            M.FalTextToImageSlug = TEXT("google/nano-banana-2.1");
            M.FalEditSlug = TEXT("google/nano-banana-2.1/edit");
            M.ReplicateModel = TEXT("google/nano-banana-2.1");
            M.Resolutions = { ER::Res1K, ER::Res2K, ER::Res4K };
            M.Aspects = ExtendedAspects();
            M.MaxReferenceImages = 14;                 // unverified
            M.ThinkingLevels = { ET::Minimal, ET::Medium, ET::High }; // Interactions docs; default medium
            M.bGoogleSeed = false; // Interactions doesn't document seed for image models.
            T.Add(M);
        }
        {
            FNanoBananaModelInfo M;
            M.Model = ENanoBananaModel::NanoBanana2Lite;
            M.DisplayName = LOCTEXT("NB2Lite", "Nano Banana 2 Lite");
            M.GoogleModelId = TEXT("gemini-3.1-flash-lite-image");
            // FAL: no NB 2 Lite endpoint confirmed yet.
            M.ReplicateModel = TEXT("google/nano-banana-2-lite");
            M.Resolutions = { ER::Res1K, ER::Res2K, ER::Res4K }; // unverified
            M.Aspects = ExtendedAspects();                      // unverified
            M.MaxReferenceImages = 14;                          // unverified; weak at multi-reference
            T.Add(M);
        }
        {
            FNanoBananaModelInfo M;
            M.Model = ENanoBananaModel::NanoBanana2;
            M.DisplayName = LOCTEXT("NB2", "Nano Banana 2");
            M.GoogleModelId = TEXT("gemini-3.1-flash-image");
            M.FalTextToImageSlug = TEXT("fal-ai/nano-banana-2");
            M.FalEditSlug = TEXT("fal-ai/nano-banana-2/edit");
            M.ReplicateModel = TEXT("google/nano-banana-2");
            M.Resolutions = { ER::Res512, ER::Res1K, ER::Res2K, ER::Res4K };
            M.Aspects = ExtendedAspects();
            M.MaxReferenceImages = 14;
            M.ThinkingLevels = { ET::Minimal, ET::High };
            T.Add(M);
        }
        {
            FNanoBananaModelInfo M;
            M.Model = ENanoBananaModel::NanoBananaPro;
            M.DisplayName = LOCTEXT("NBPro", "Nano Banana Pro");
            M.GoogleModelId = TEXT("gemini-3-pro-image");
            M.FalTextToImageSlug = TEXT("fal-ai/nano-banana-pro");
            M.FalEditSlug = TEXT("fal-ai/nano-banana-pro/edit");
            M.ReplicateModel = TEXT("google/nano-banana-pro");
            M.Resolutions = { ER::Res1K, ER::Res2K, ER::Res4K };
            M.Aspects = BaseAspects();
            M.MaxReferenceImages = 14;
            M.ThinkingLevels = { ET::High }; // Pro accepts HIGH only.
            T.Add(M);
        }
        {
            FNanoBananaModelInfo M;
            M.Model = ENanoBananaModel::NanoBanana;
            M.DisplayName = LOCTEXT("NBLegacy", "Nano Banana (legacy)");
            M.bDeprecated = true;
            M.GoogleModelId = TEXT("gemini-2.5-flash-image");
            M.FalTextToImageSlug = TEXT("fal-ai/nano-banana");
            M.FalEditSlug = TEXT("fal-ai/nano-banana/edit");
            M.ReplicateModel = TEXT("google/nano-banana");
            M.Resolutions = { ER::Res1K };      // fixed ~1K output
            M.bAcceptsResolutionParam = false;  // no imageSize / resolution input
            M.Aspects = BaseAspects();
            M.MaxReferenceImages = 3;
            T.Add(M);
        }
        return T;
    }

    FString VendorLabel(ENanoBananaVendor V)
    {
        switch (V)
        {
        case ENanoBananaVendor::Google:    return TEXT("Google");
        case ENanoBananaVendor::Fal:       return TEXT("FAL");
        case ENanoBananaVendor::Replicate: return TEXT("Replicate");
        default:                           return TEXT("Auto");
        }
    }

    FString EnumName(const UEnum* E, int64 V)
    {
        return E ? E->GetDisplayNameTextByValue(V).ToString() : FString::FromInt((int32)V);
    }
}

bool FNanoBananaModelInfo::IsAvailableOn(ENanoBananaVendor Vendor) const
{
    switch (Vendor)
    {
    case ENanoBananaVendor::Google:    return !GoogleModelId.IsEmpty();
    case ENanoBananaVendor::Fal:       return !FalTextToImageSlug.IsEmpty() || !FalEditSlug.IsEmpty();
    case ENanoBananaVendor::Replicate: return !ReplicateModel.IsEmpty();
    default:                           return false;
    }
}

const TArray<FNanoBananaModelInfo>& FNanoBananaModelRegistry::GetModels()
{
    static const TArray<FNanoBananaModelInfo> Table = BuildTable();
    return Table;
}

const FNanoBananaModelInfo* FNanoBananaModelRegistry::Find(ENanoBananaModel Model)
{
    return GetModels().FindByPredicate([Model](const FNanoBananaModelInfo& I) { return I.Model == Model; });
}

ENanoBananaGoogleApi FNanoBananaModelRegistry::GetGoogleApi(ENanoBananaModel Model)
{
    const FNanoBananaModelInfo* Info = Find(Model);
    return Info ? Info->GoogleApi : ENanoBananaGoogleApi::GenerateContent;
}

int32 FNanoBananaModelRegistry::GetMaxOutputsPerCall(ENanoBananaVendor Vendor)
{
    switch (Vendor)
    {
    case ENanoBananaVendor::Fal: return 4; // num_images 1-4
    case ENanoBananaVendor::Google:        // no candidateCount for image models
    case ENanoBananaVendor::Replicate:     // no num_outputs on NB models
    default:                     return 1;
    }
}

ENanoBananaVendor FNanoBananaModelRegistry::ResolveVendor(ENanoBananaVendor Requested, ENanoBananaVendor SettingsDefault,
    TFunctionRef<bool(ENanoBananaVendor)> HasKey)
{
    if (Requested != ENanoBananaVendor::Auto) return Requested;
    if (SettingsDefault != ENanoBananaVendor::Auto) return SettingsDefault;
    for (ENanoBananaVendor V : { ENanoBananaVendor::Google, ENanoBananaVendor::Fal, ENanoBananaVendor::Replicate })
    {
        if (HasKey(V)) return V;
    }
    return ENanoBananaVendor::Auto;
}

ENanoBananaModel FNanoBananaModelRegistry::ResolveModel(ENanoBananaModel Requested, ENanoBananaModel SettingsDefault)
{
    if (Requested != ENanoBananaModel::Default) return Requested;
    if (SettingsDefault != ENanoBananaModel::Default) return SettingsDefault;
    return GetFallbackModel();
}

FString FNanoBananaModelRegistry::ResolveVendorModelId(ENanoBananaVendor Vendor, ENanoBananaModel Model,
    const FString& CustomModelId, bool bHasReferences)
{
    if (Model == ENanoBananaModel::Custom)
    {
        return CustomModelId.TrimStartAndEnd();
    }
    const FNanoBananaModelInfo* Info = Find(Model);
    if (!Info) return FString();

    switch (Vendor)
    {
    case ENanoBananaVendor::Google:
        return Info->GoogleModelId;
    case ENanoBananaVendor::Fal:
        return bHasReferences ? Info->FalEditSlug : Info->FalTextToImageSlug;
    case ENanoBananaVendor::Replicate:
        return Info->ReplicateModel;
    default:
        return FString();
    }
}

bool FNanoBananaModelRegistry::ValidateRequest(const FNanoBananaRequest& R, FString& OutError, int32 NumReferences)
{
    OutError.Reset();
    const int32 NumRefs = NumReferences >= 0 ? NumReferences : R.ReferenceImages.Num();
    const FString Vendor = VendorLabel(R.Vendor);

    if (R.Vendor == ENanoBananaVendor::Auto)
    {
        OutError = TEXT("No vendor selected and no API key configured. Set a key in Project Settings > Plugins > Nano Banana - API Keys, or an env var (GEMINI_API_KEY, FAL_KEY, REPLICATE_API_TOKEN).");
        return false;
    }
    if (R.Model == ENanoBananaModel::Default)
    {
        OutError = TEXT("Internal: model must be resolved before validation.");
        return false;
    }
    if (R.Prompt.TrimStartAndEnd().IsEmpty())
    {
        OutError = TEXT("Prompt is empty.");
        return false;
    }
    if (R.NumImages < 1 || R.NumImages > 8)
    {
        OutError = FString::Printf(TEXT("NumImages must be 1-8 (got %d)."), R.NumImages);
        return false;
    }
    if (R.OptionalMask)
    {
        OutError = TEXT("Masks are not wired to any vendor yet (planned for v0.4). Clear OptionalMask.");
        return false;
    }
    if (R.Aspect == ENanoBananaAspect::MatchInput && NumRefs == 0)
    {
        OutError = TEXT("Aspect 'Match input image' needs at least one reference image.");
        return false;
    }

    // ---- Vendor-level schema checks (apply to Custom too) ----
    const bool bGoogleInteractions = R.Vendor == ENanoBananaVendor::Google
        && GetGoogleApi(R.Model) == ENanoBananaGoogleApi::Interactions;
    if (bGoogleInteractions && R.OutputFormat == ENanoBananaOutputFormat::WebP)
    {
        OutError = TEXT("The Gemini Interactions API outputs PNG or JPEG only; choose PNG or JPEG.");
        return false;
    }
    if (R.ThinkingLevel == ENanoBananaThinkingLevel::Medium && R.Vendor != ENanoBananaVendor::Google)
    {
        OutError = FString::Printf(TEXT("%s doesn't document a 'medium' thinking level. Use Minimal or High."), *Vendor);
        return false;
    }
    if (R.Vendor == ENanoBananaVendor::Replicate && R.OutputFormat == ENanoBananaOutputFormat::WebP)
    {
        OutError = TEXT("Replicate Nano Banana models output jpg or png only; choose PNG or JPEG.");
        return false;
    }
    if (R.bTransparentBackground)
    {
        if (R.OutputFormat != ENanoBananaOutputFormat::PNG)
        {
            OutError = TEXT("Transparent background needs PNG output.");
            return false;
        }
        if (R.Vendor == ENanoBananaVendor::Google && !bGoogleInteractions)
        {
            OutError = TEXT("Transparent background on Google needs a model served by the Interactions API (Nano Banana 3). Custom models use generateContent, which has no transparency input.");
            return false;
        }
        if (R.Vendor == ENanoBananaVendor::Fal)
        {
            OutError = TEXT("FAL doesn't document a transparent-background input for Nano Banana. Use Replicate.");
            return false;
        }
    }

    if (R.Model == ENanoBananaModel::Custom)
    {
        if (R.CustomModelId.TrimStartAndEnd().IsEmpty())
        {
            OutError = TEXT("Model is Custom but CustomModelId is empty.");
            return false;
        }
        return true; // Capabilities of custom models are unknown; the vendor validates the rest.
    }

    // ---- Model capability checks ----
    const FNanoBananaModelInfo* Info = Find(R.Model);
    if (!Info)
    {
        OutError = TEXT("Unknown model.");
        return false;
    }
    const FString Name = Info->DisplayName.ToString();

    if (!Info->IsAvailableOn(R.Vendor))
    {
        OutError = FString::Printf(TEXT("%s isn't available on %s."), *Name, *Vendor);
        return false;
    }
    if (R.Vendor == ENanoBananaVendor::Fal && NumRefs > 0 && Info->FalEditSlug.IsEmpty())
    {
        OutError = FString::Printf(TEXT("%s has no FAL edit endpoint, so reference images can't be sent."), *Name);
        return false;
    }
    if (R.Vendor == ENanoBananaVendor::Fal && NumRefs == 0 && Info->FalTextToImageSlug.IsEmpty())
    {
        OutError = FString::Printf(TEXT("%s on FAL needs at least one reference image."), *Name);
        return false;
    }
    if (R.Resolution != ENanoBananaResolution::Auto && !Info->Resolutions.Contains(R.Resolution))
    {
        OutError = FString::Printf(TEXT("%s doesn't support resolution %s."), *Name,
            *EnumName(StaticEnum<ENanoBananaResolution>(), (int64)R.Resolution));
        return false;
    }
    if (R.Aspect != ENanoBananaAspect::Auto && R.Aspect != ENanoBananaAspect::MatchInput && !Info->Aspects.Contains(R.Aspect))
    {
        OutError = FString::Printf(TEXT("%s doesn't support aspect ratio %s."), *Name, *FNanoBananaTypeUtils::AspectToString(R.Aspect));
        return false;
    }
    if (NumRefs > Info->MaxReferenceImages)
    {
        OutError = FString::Printf(TEXT("%s accepts at most %d reference images (got %d)."), *Name, Info->MaxReferenceImages, NumRefs);
        return false;
    }
    if (R.ThinkingLevel != ENanoBananaThinkingLevel::Default && !Info->ThinkingLevels.Contains(R.ThinkingLevel))
    {
        OutError = FString::Printf(TEXT("%s doesn't support thinking level %s."), *Name,
            *EnumName(StaticEnum<ENanoBananaThinkingLevel>(), (int64)R.ThinkingLevel));
        return false;
    }
    if (R.bTransparentBackground && !Info->bSupportsTransparency)
    {
        OutError = FString::Printf(TEXT("%s doesn't support a transparent background."), *Name);
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Blueprint library
// ---------------------------------------------------------------------------

TArray<FNanoBananaModelInfo> UNanoBananaModelLibrary::GetAvailableModels()
{
    return FNanoBananaModelRegistry::GetModels();
}

TArray<FNanoBananaModelInfo> UNanoBananaModelLibrary::GetModelsForVendor(ENanoBananaVendor Vendor)
{
    if (Vendor == ENanoBananaVendor::Auto)
    {
        return FNanoBananaModelRegistry::GetModels();
    }
    return FNanoBananaModelRegistry::GetModels().FilterByPredicate(
        [Vendor](const FNanoBananaModelInfo& I) { return I.IsAvailableOn(Vendor); });
}

bool UNanoBananaModelLibrary::GetModelInfo(ENanoBananaModel Model, FNanoBananaModelInfo& OutInfo)
{
    if (const FNanoBananaModelInfo* Info = FNanoBananaModelRegistry::Find(Model))
    {
        OutInfo = *Info;
        return true;
    }
    return false;
}

bool UNanoBananaModelLibrary::ValidateRequest(const FNanoBananaRequest& Request, FString& OutError)
{
    const UNanoBananaSettings& S = UNanoBananaSettings::Get();
    FNanoBananaRequest Resolved = Request;
    Resolved.Vendor = FNanoBananaModelRegistry::ResolveVendor(Request.Vendor, S.DefaultVendor,
        [&S](ENanoBananaVendor V) { return !S.GetEffectiveApiKey(V).IsEmpty(); });
    Resolved.Model = FNanoBananaModelRegistry::ResolveModel(Request.Model, S.DefaultModel);
    return FNanoBananaModelRegistry::ValidateRequest(Resolved, OutError);
}

#undef LOCTEXT_NAMESPACE
