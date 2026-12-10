// Model registry: vendor id resolution, Auto / Default resolution, and validation.
#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "NanoBananaModelRegistry.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace NanoBananaRegistryTests
{
    static FNanoBananaRequest Valid(ENanoBananaVendor Vendor, ENanoBananaModel Model)
    {
        FNanoBananaRequest R;
        R.Prompt = TEXT("a banana");
        R.Vendor = Vendor;
        R.Model = Model;
        R.Resolution = ENanoBananaResolution::Res1K;
        return R;
    }
}

using namespace NanoBananaRegistryTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNanoBananaBridge_RegistryIds_Test,
    "UnrealBanana.Registry.VendorModelIds",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNanoBananaBridge_RegistryIds_Test::RunTest(const FString&)
{
    using M = ENanoBananaModel;
    using V = ENanoBananaVendor;
    auto Id = [](V Vendor, M Model, bool bRefs) { return FNanoBananaModelRegistry::ResolveVendorModelId(Vendor, Model, FString(), bRefs); };

    // Google (C5: no -preview ids)
    TestEqual(TEXT("G NB3"),   Id(V::Google, M::NanoBanana3, false),     FString(TEXT("gemini-nano-banana-3")));
    TestEqual(TEXT("G NB2.1"), Id(V::Google, M::NanoBanana2_1, false),   FString(TEXT("gemini-nano-banana-2.1")));
    TestEqual(TEXT("G Lite"),  Id(V::Google, M::NanoBanana2Lite, false), FString(TEXT("gemini-3.1-flash-lite-image")));
    TestEqual(TEXT("G NB2"),   Id(V::Google, M::NanoBanana2, false),     FString(TEXT("gemini-3.1-flash-image")));
    TestEqual(TEXT("G Pro"),   Id(V::Google, M::NanoBananaPro, false),   FString(TEXT("gemini-3-pro-image")));
    TestEqual(TEXT("G legacy"),Id(V::Google, M::NanoBanana, false),      FString(TEXT("gemini-2.5-flash-image")));

    // Google transport per model
    TestTrue(TEXT("G NB3 on Interactions"), FNanoBananaModelRegistry::GetGoogleApi(M::NanoBanana3) == ENanoBananaGoogleApi::Interactions);
    TestTrue(TEXT("G NB2.1 on Interactions"), FNanoBananaModelRegistry::GetGoogleApi(M::NanoBanana2_1) == ENanoBananaGoogleApi::Interactions);
    TestTrue(TEXT("G NB2 on generateContent"), FNanoBananaModelRegistry::GetGoogleApi(M::NanoBanana2) == ENanoBananaGoogleApi::GenerateContent);
    TestTrue(TEXT("G Custom on generateContent"), FNanoBananaModelRegistry::GetGoogleApi(M::Custom) == ENanoBananaGoogleApi::GenerateContent);

    // FAL: text-to-image vs edit (C3)
    TestEqual(TEXT("F NB3 t2i"),  Id(V::Fal, M::NanoBanana3, false), FString(TEXT("google/nano-banana-3")));
    TestEqual(TEXT("F NB3 edit"), Id(V::Fal, M::NanoBanana3, true),  FString(TEXT("google/nano-banana-3/edit")));
    TestEqual(TEXT("F NB2 edit"), Id(V::Fal, M::NanoBanana2, true),  FString(TEXT("fal-ai/nano-banana-2/edit")));
    TestEqual(TEXT("F Pro t2i"),  Id(V::Fal, M::NanoBananaPro, false), FString(TEXT("fal-ai/nano-banana-pro")));
    TestTrue(TEXT("F Lite unavailable"), Id(V::Fal, M::NanoBanana2Lite, false).IsEmpty());

    // Replicate (C5: NB2 is no longer mapped to nano-banana)
    TestEqual(TEXT("R NB3"),  Id(V::Replicate, M::NanoBanana3, true),  FString(TEXT("google/nano-banana-3")));
    TestEqual(TEXT("R NB2"),  Id(V::Replicate, M::NanoBanana2, false), FString(TEXT("google/nano-banana-2")));
    TestEqual(TEXT("R Lite"), Id(V::Replicate, M::NanoBanana2Lite, false), FString(TEXT("google/nano-banana-2-lite")));

    TestEqual(TEXT("Custom verbatim"),
        FNanoBananaModelRegistry::ResolveVendorModelId(V::Fal, M::Custom, TEXT(" me/my-model "), true), FString(TEXT("me/my-model")));
    TestNull(TEXT("no row for Custom"), FNanoBananaModelRegistry::Find(M::Custom));
    TestNull(TEXT("no row for Default"), FNanoBananaModelRegistry::Find(M::Default));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNanoBananaBridge_RegistryResolve_Test,
    "UnrealBanana.Registry.ResolveDefaults",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNanoBananaBridge_RegistryResolve_Test::RunTest(const FString&)
{
    using V = ENanoBananaVendor;
    auto None = [](V) { return false; };
    auto OnlyReplicate = [](V X) { return X == V::Replicate; };
    auto All = [](V) { return true; };

    TestEqual(TEXT("explicit wins"), (int32)FNanoBananaModelRegistry::ResolveVendor(V::Fal, V::Google, None), (int32)V::Fal);
    TestEqual(TEXT("settings default next"), (int32)FNanoBananaModelRegistry::ResolveVendor(V::Auto, V::Google, None), (int32)V::Google);
    TestEqual(TEXT("first keyed vendor (M4)"), (int32)FNanoBananaModelRegistry::ResolveVendor(V::Auto, V::Auto, OnlyReplicate), (int32)V::Replicate);
    TestEqual(TEXT("Google preferred"), (int32)FNanoBananaModelRegistry::ResolveVendor(V::Auto, V::Auto, All), (int32)V::Google);
    TestEqual(TEXT("no key -> Auto"), (int32)FNanoBananaModelRegistry::ResolveVendor(V::Auto, V::Auto, None), (int32)V::Auto);

    using M = ENanoBananaModel;
    TestEqual(TEXT("explicit model"), (int32)FNanoBananaModelRegistry::ResolveModel(M::NanoBananaPro, M::NanoBanana3), (int32)M::NanoBananaPro);
    TestEqual(TEXT("settings model"), (int32)FNanoBananaModelRegistry::ResolveModel(M::Default, M::NanoBanana2), (int32)M::NanoBanana2);
    TestEqual(TEXT("fallback NB3"), (int32)FNanoBananaModelRegistry::ResolveModel(M::Default, M::Default), (int32)M::NanoBanana3);

    TestEqual(TEXT("Google 1/call (H5)"), FNanoBananaModelRegistry::GetMaxOutputsPerCall(V::Google), 1);
    TestEqual(TEXT("FAL 4/call"), FNanoBananaModelRegistry::GetMaxOutputsPerCall(V::Fal), 4);
    TestEqual(TEXT("Replicate 1/call"), FNanoBananaModelRegistry::GetMaxOutputsPerCall(V::Replicate), 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNanoBananaBridge_RegistryValidation_Test,
    "UnrealBanana.Registry.Validation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNanoBananaBridge_RegistryValidation_Test::RunTest(const FString&)
{
    using M = ENanoBananaModel;
    using V = ENanoBananaVendor;
    FString Err;

    auto Expect = [this, &Err](const TCHAR* What, const FNanoBananaRequest& R, bool bValid, int32 Refs = -1)
    {
        const bool bOk = FNanoBananaModelRegistry::ValidateRequest(R, Err, Refs);
        if (bOk != bValid)
        {
            AddError(FString::Printf(TEXT("%s: expected %s, got %s (%s)"), What,
                bValid ? TEXT("valid") : TEXT("invalid"), bOk ? TEXT("valid") : TEXT("invalid"), *Err));
        }
    };

    Expect(TEXT("baseline NB3 Google"), Valid(V::Google, M::NanoBanana3), true);
    Expect(TEXT("baseline legacy Replicate"), Valid(V::Replicate, M::NanoBanana), true);

    FNanoBananaRequest R = Valid(V::Google, M::NanoBanana3);
    R.Prompt = TEXT("   ");
    Expect(TEXT("empty prompt"), R, false);

    R = Valid(V::Google, M::NanoBananaPro);
    R.Resolution = ENanoBananaResolution::Res8K;
    Expect(TEXT("8K on Pro"), R, false);

    R = Valid(V::Fal, M::NanoBanana3);
    R.Resolution = ENanoBananaResolution::Res8K;
    Expect(TEXT("8K on NB3"), R, true);

    R = Valid(V::Google, M::NanoBanana3);
    R.Resolution = ENanoBananaResolution::Res512;
    Expect(TEXT("0.5K on NB3 (M12)"), R, false);

    R = Valid(V::Google, M::NanoBanana2);
    R.Resolution = ENanoBananaResolution::Res512;
    Expect(TEXT("0.5K on NB2"), R, true);

    R = Valid(V::Google, M::NanoBananaPro);
    R.Aspect = ENanoBananaAspect::R8x1;
    Expect(TEXT("8:1 on Pro"), R, false);

    R = Valid(V::Google, M::NanoBanana3);
    R.Aspect = ENanoBananaAspect::R8x1;
    Expect(TEXT("8:1 on NB3"), R, true);

    R = Valid(V::Google, M::NanoBanana3);
    R.Aspect = ENanoBananaAspect::MatchInput;
    Expect(TEXT("match input without refs"), R, false, 0);
    Expect(TEXT("match input with a ref"), R, true, 1);

    R = Valid(V::Google, M::NanoBanana3);
    Expect(TEXT("14 refs on NB3"), R, true, 14);
    Expect(TEXT("15 refs on NB3"), R, false, 15);

    R = Valid(V::Google, M::NanoBananaPro);
    R.ThinkingLevel = ENanoBananaThinkingLevel::Minimal;
    Expect(TEXT("Minimal thinking on Pro"), R, false);
    R.ThinkingLevel = ENanoBananaThinkingLevel::High;
    Expect(TEXT("High thinking on Pro"), R, true);

    R = Valid(V::Fal, M::NanoBanana2Lite);
    Expect(TEXT("Lite on FAL"), R, false);

    R = Valid(V::Replicate, M::NanoBanana3);
    R.bTransparentBackground = true;
    Expect(TEXT("transparent NB3 Replicate"), R, true);
    R.OutputFormat = ENanoBananaOutputFormat::JPEG;
    Expect(TEXT("transparent JPEG"), R, false);

    R = Valid(V::Google, M::NanoBanana3);
    R.bTransparentBackground = true;
    Expect(TEXT("transparent NB3 Google (Interactions)"), R, true);

    R = Valid(V::Google, M::Custom);
    R.CustomModelId = TEXT("gemini-something-image");
    R.bTransparentBackground = true;
    Expect(TEXT("transparent Custom Google (generateContent)"), R, false);

    R = Valid(V::Google, M::NanoBanana3);
    R.OutputFormat = ENanoBananaOutputFormat::WebP;
    Expect(TEXT("WebP on Google Interactions"), R, false);
    R.OutputFormat = ENanoBananaOutputFormat::JPEG;
    Expect(TEXT("JPEG on Google Interactions"), R, true);

    R = Valid(V::Google, M::NanoBanana3);
    R.ThinkingLevel = ENanoBananaThinkingLevel::Medium;
    Expect(TEXT("Medium thinking NB3 Google"), R, true);
    R.Vendor = V::Fal;
    Expect(TEXT("Medium thinking NB3 FAL"), R, false);

    R = Valid(V::Google, M::NanoBanana2);
    R.ThinkingLevel = ENanoBananaThinkingLevel::Medium;
    Expect(TEXT("Medium thinking NB2"), R, false);

    R = Valid(V::Replicate, M::NanoBananaPro);
    R.bTransparentBackground = true;
    Expect(TEXT("transparent on Pro"), R, false);

    R = Valid(V::Replicate, M::NanoBanana3);
    R.OutputFormat = ENanoBananaOutputFormat::WebP;
    Expect(TEXT("WebP on Replicate"), R, false);

    R = Valid(V::Google, M::NanoBanana3);
    R.NumImages = 9;
    Expect(TEXT("9 images"), R, false);

    R = Valid(V::Fal, M::Custom);
    Expect(TEXT("Custom without id"), R, false);
    R.CustomModelId = TEXT("me/model");
    R.Resolution = ENanoBananaResolution::Res8K;
    Expect(TEXT("Custom skips model caps"), R, true);

    R = Valid(V::Auto, M::NanoBanana3);
    Expect(TEXT("unresolved vendor"), R, false);
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
