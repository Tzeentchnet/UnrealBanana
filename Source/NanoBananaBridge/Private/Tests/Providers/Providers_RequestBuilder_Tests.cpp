// Request-builder tests for the three providers, asserting the documented vendor
// schemas (docs/roadmap.md, "Vendor landscape"): where each field sits, and which fields must NOT
// be sent. Pure C++ helpers only: no HTTP, no settings.
#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#include "NanoBananaTypes.h"
#include "NanoBananaModelRegistry.h"
#include "Http/JsonResponseScanner.h"
#include "Providers/Google/GoogleGeminiProvider.h"
#include "Providers/Google/GoogleInteractionsProvider.h"
#include "Providers/Fal/FalAiProvider.h"
#include "Providers/Replicate/ReplicateProvider.h"
#include "Dom/JsonObject.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace NanoBananaProviderTests
{
    static FNanoBananaRequest MakeRequest(ENanoBananaModel Model)
    {
        FNanoBananaRequest R;
        R.Prompt = TEXT("a banana");
        R.Model = Model;
        R.NumImages = 2;
        R.Aspect = ENanoBananaAspect::R16x9;
        R.Resolution = ENanoBananaResolution::Res2K;
        R.Seed = 42;
        R.NegativePrompt = TEXT("blurry");
        R.OutputFormat = ENanoBananaOutputFormat::PNG;
        return R;
    }

    static TArray<TArray<uint8>> MakeFakePngs(int32 N)
    {
        TArray<TArray<uint8>> Out;
        for (int32 i = 0; i < N; ++i)
        {
            Out.Add({ 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, (uint8)(0x10 + i) });
        }
        return Out;
    }

    /** Walk a dotted path ("a.b.0.c"); returns null when any step is missing. */
    static TSharedPtr<FJsonValue> At(const TSharedPtr<FJsonObject>& Root, const FString& Path)
    {
        TArray<FString> Keys;
        Path.ParseIntoArray(Keys, TEXT("."));
        TSharedPtr<FJsonValue> Cur;
        if (Root.IsValid()) Cur = MakeShared<FJsonValueObject>(Root);
        for (const FString& K : Keys)
        {
            if (!Cur.IsValid()) return nullptr;
            if (Cur->Type == EJson::Object) Cur = Cur->AsObject()->TryGetField(K);
            else if (Cur->Type == EJson::Array && K.IsNumeric())
            {
                const TArray<TSharedPtr<FJsonValue>>& A = Cur->AsArray();
                const int32 I = FCString::Atoi(*K);
                Cur = A.IsValidIndex(I) ? A[I] : nullptr;
            }
            else return nullptr;
        }
        return Cur;
    }

    static FString Str(const TSharedPtr<FJsonObject>& Root, const FString& Path)
    {
        const TSharedPtr<FJsonValue> V = At(Root, Path);
        FString S;
        return (V.IsValid() && V->TryGetString(S)) ? S : FString(TEXT("<missing>"));
    }

    static double Num(const TSharedPtr<FJsonObject>& Root, const FString& Path)
    {
        const TSharedPtr<FJsonValue> V = At(Root, Path);
        double D = -1.0;
        return (V.IsValid() && V->TryGetNumber(D)) ? D : -1.0;
    }

    static bool Has(const TSharedPtr<FJsonObject>& Root, const FString& Path)
    {
        return At(Root, Path).IsValid();
    }
}

using namespace NanoBananaProviderTests;

// ============================================================
// Google Gemini
// ============================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNanoBananaBridge_GoogleEndpoint_Test,
    "UnrealBanana.Providers.Google.BuildEndpointUrl",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNanoBananaBridge_GoogleEndpoint_Test::RunTest(const FString&)
{
    TestEqual(TEXT("default base, model in path"),
        FGoogleGeminiProvider::BuildEndpointUrl(FString(), TEXT("gemini-nano-banana-3")),
        FString(TEXT("https://generativelanguage.googleapis.com/v1beta/models/gemini-nano-banana-3:generateContent")));
    TestEqual(TEXT("override + trailing slash trimmed"),
        FGoogleGeminiProvider::BuildEndpointUrl(TEXT("https://my-proxy.example.com/gemini/"), TEXT("m")),
        FString(TEXT("https://my-proxy.example.com/gemini/models/m:generateContent")));
    TestFalse(TEXT("key never in URL"), FGoogleGeminiProvider::BuildEndpointUrl(FString(), TEXT("m")).Contains(TEXT("key=")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNanoBananaBridge_GoogleRequestJson_Test,
    "UnrealBanana.Providers.Google.BuildRequestJson",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNanoBananaBridge_GoogleRequestJson_Test::RunTest(const FString&)
{
    FNanoBananaRequest R = MakeRequest(ENanoBananaModel::NanoBanana2);
    R.ThinkingLevel = ENanoBananaThinkingLevel::High;
    const FNanoBananaModelInfo* Info = FNanoBananaModelRegistry::Find(R.Model);
    const TSharedPtr<FJsonObject> J = NanoBanana::Json::Parse(FGoogleGeminiProvider::BuildRequestJson(R, Info, MakeFakePngs(2)));
    if (!TestTrue(TEXT("valid JSON"), J.IsValid())) return false;

    TestEqual(TEXT("role"), Str(J, TEXT("contents.0.role")), FString(TEXT("user")));
    TestEqual(TEXT("prompt with folded negative"), Str(J, TEXT("contents.0.parts.0.text")), FString(TEXT("a banana\n\nAvoid: blurry")));
    TestEqual(TEXT("image part mimeType"), Str(J, TEXT("contents.0.parts.1.inlineData.mimeType")), FString(TEXT("image/png")));
    TestTrue(TEXT("second image part"), Has(J, TEXT("contents.0.parts.2.inlineData.data")));
    TestFalse(TEXT("no duplicate inline_data (H4)"), Has(J, TEXT("contents.0.parts.1.inline_data")));
    TestFalse(TEXT("no duplicate mime_type (H4)"), Has(J, TEXT("contents.0.parts.1.inlineData.mime_type")));

    TestEqual(TEXT("aspect inside generationConfig.imageConfig (C2)"), Str(J, TEXT("generationConfig.imageConfig.aspectRatio")), FString(TEXT("16:9")));
    TestEqual(TEXT("imageSize inside generationConfig.imageConfig (C2)"), Str(J, TEXT("generationConfig.imageConfig.imageSize")), FString(TEXT("2K")));
    TestFalse(TEXT("no root imageConfig (C2)"), Has(J, TEXT("imageConfig")));
    TestFalse(TEXT("no candidateCount (H5)"), Has(J, TEXT("generationConfig.candidateCount")));
    TestEqual(TEXT("thinking level"), Str(J, TEXT("generationConfig.thinkingConfig.thinkingLevel")), FString(TEXT("high")));
    TestEqual(TEXT("seed sent for NB2"), Num(J, TEXT("generationConfig.seed")), 42.0);
    TestEqual(TEXT("modalities"), Str(J, TEXT("generationConfig.responseModalities.1")), FString(TEXT("IMAGE")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNanoBananaBridge_GoogleModelGating_Test,
    "UnrealBanana.Providers.Google.ModelGating",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNanoBananaBridge_GoogleModelGating_Test::RunTest(const FString&)
{
    // NB3: no documented seed -> not sent.
    {
        const FNanoBananaRequest R = MakeRequest(ENanoBananaModel::NanoBanana3);
        const TSharedPtr<FJsonObject> J = NanoBanana::Json::Parse(
            FGoogleGeminiProvider::BuildRequestJson(R, FNanoBananaModelRegistry::Find(R.Model), {}));
        TestFalse(TEXT("NB3: no seed"), Has(J, TEXT("generationConfig.seed")));
        TestFalse(TEXT("text-only: one part"), Has(J, TEXT("contents.0.parts.1")));
    }
    // Legacy: fixed size -> no imageSize, aspect still sent.
    {
        FNanoBananaRequest R = MakeRequest(ENanoBananaModel::NanoBanana);
        R.Resolution = ENanoBananaResolution::Res1K;
        const TSharedPtr<FJsonObject> J = NanoBanana::Json::Parse(
            FGoogleGeminiProvider::BuildRequestJson(R, FNanoBananaModelRegistry::Find(R.Model), {}));
        TestFalse(TEXT("legacy: no imageSize"), Has(J, TEXT("generationConfig.imageConfig.imageSize")));
        TestEqual(TEXT("legacy: aspect"), Str(J, TEXT("generationConfig.imageConfig.aspectRatio")), FString(TEXT("16:9")));
    }
    // Auto everything -> no imageConfig at all.
    {
        FNanoBananaRequest R = MakeRequest(ENanoBananaModel::NanoBanana3);
        R.Aspect = ENanoBananaAspect::Auto;
        R.Resolution = ENanoBananaResolution::Auto;
        const TSharedPtr<FJsonObject> J = NanoBanana::Json::Parse(
            FGoogleGeminiProvider::BuildRequestJson(R, FNanoBananaModelRegistry::Find(R.Model), {}));
        TestFalse(TEXT("auto: no imageConfig"), Has(J, TEXT("generationConfig.imageConfig")));
        TestFalse(TEXT("default thinking: no thinkingConfig"), Has(J, TEXT("generationConfig.thinkingConfig")));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNanoBananaBridge_GoogleResponseParsing_Test,
    "UnrealBanana.Providers.Google.ResponseParsing",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNanoBananaBridge_GoogleResponseParsing_Test::RunTest(const FString&)
{
    // "iVBORw0KGgo=" decodes to the 8-byte PNG signature.
    const FString Body = TEXT("{\"candidates\":[{\"content\":{\"parts\":["
        "{\"thought\":true,\"inlineData\":{\"mimeType\":\"image/png\",\"data\":\"iVBORw0KGgo=\"}},"
        "{\"text\":\"here you go\"},"
        "{\"inlineData\":{\"mimeType\":\"image/png\",\"data\":\"iVBORw0KGgo=\"}}"
        "]},\"finishReason\":\"STOP\"}]}");
    TArray<TArray<uint8>> Images;
    NanoBanana::Json::CollectInlineImagesFromResponseBody(Body, Images);
    TestEqual(TEXT("thought image skipped, final image kept (M1)"), Images.Num(), 1);

    const FString Blocked = TEXT("{\"promptFeedback\":{\"blockReason\":\"SAFETY\"}}");
    TestTrue(TEXT("block reason surfaced"), FGoogleGeminiProvider::DescribeNoImageResponse(Blocked).Contains(TEXT("SAFETY")));

    const FString TextOnly = TEXT("{\"candidates\":[{\"content\":{\"parts\":[{\"text\":\"I can't draw that\"}]},\"finishReason\":\"STOP\"}]}");
    TestTrue(TEXT("text answer surfaced"), FGoogleGeminiProvider::DescribeNoImageResponse(TextOnly).Contains(TEXT("I can't draw that")));

    const FString NoImage = TEXT("{\"candidates\":[{\"finishReason\":\"IMAGE_SAFETY\"}]}");
    TestTrue(TEXT("finish reason surfaced"), FGoogleGeminiProvider::DescribeNoImageResponse(NoImage).Contains(TEXT("IMAGE_SAFETY")));
    return true;
}

// ============================================================
// Google Gemini - Interactions API (NB3, NB 2.1)
// ============================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNanoBananaBridge_GoogleInteractionsUrls_Test,
    "UnrealBanana.Providers.GoogleInteractions.BuildUrls",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNanoBananaBridge_GoogleInteractionsUrls_Test::RunTest(const FString&)
{
    TestEqual(TEXT("default create URL"), FGoogleInteractionsProvider::BuildCreateUrl(FString()),
        FString(TEXT("https://generativelanguage.googleapis.com/v1beta/interactions")));
    TestEqual(TEXT("override, trailing slash trimmed"), FGoogleInteractionsProvider::BuildCreateUrl(TEXT("https://proxy.example.com/g/")),
        FString(TEXT("https://proxy.example.com/g/interactions")));
    TestEqual(TEXT("poll URL"), FGoogleInteractionsProvider::BuildGetUrl(FString(), TEXT("abc123")),
        FString(TEXT("https://generativelanguage.googleapis.com/v1beta/interactions/abc123")));
    TestFalse(TEXT("key never in URL"), FGoogleInteractionsProvider::BuildCreateUrl(FString()).Contains(TEXT("key=")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNanoBananaBridge_GoogleInteractionsRequestJson_Test,
    "UnrealBanana.Providers.GoogleInteractions.BuildRequestJson",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNanoBananaBridge_GoogleInteractionsRequestJson_Test::RunTest(const FString&)
{
    FNanoBananaRequest R = MakeRequest(ENanoBananaModel::NanoBanana3);
    R.Resolution = ENanoBananaResolution::Res8K;
    R.ThinkingLevel = ENanoBananaThinkingLevel::Medium;
    R.bTransparentBackground = true;
    const FNanoBananaModelInfo* Info = FNanoBananaModelRegistry::Find(R.Model);
    const TSharedPtr<FJsonObject> J = NanoBanana::Json::Parse(
        FGoogleInteractionsProvider::BuildRequestJson(R, Info, TEXT("gemini-nano-banana-3"), MakeFakePngs(2)));
    if (!TestTrue(TEXT("valid JSON"), J.IsValid())) return false;

    TestEqual(TEXT("model"), Str(J, TEXT("model")), FString(TEXT("gemini-nano-banana-3")));
    TestEqual(TEXT("text part type"), Str(J, TEXT("input.0.type")), FString(TEXT("text")));
    TestEqual(TEXT("prompt with folded negative"), Str(J, TEXT("input.0.text")), FString(TEXT("a banana\n\nAvoid: blurry")));
    TestEqual(TEXT("image part type"), Str(J, TEXT("input.1.type")), FString(TEXT("image")));
    TestEqual(TEXT("image part mime_type"), Str(J, TEXT("input.1.mime_type")), FString(TEXT("image/png")));
    TestTrue(TEXT("image part data"), Has(J, TEXT("input.1.data")));
    TestTrue(TEXT("second image part"), Has(J, TEXT("input.2.data")));
    TestFalse(TEXT("no generateContent inlineData"), Has(J, TEXT("input.1.inlineData")));

    TestEqual(TEXT("response_format.type"), Str(J, TEXT("response_format.type")), FString(TEXT("image")));
    TestEqual(TEXT("aspect_ratio"), Str(J, TEXT("response_format.aspect_ratio")), FString(TEXT("16:9")));
    TestEqual(TEXT("image_size uppercase"), Str(J, TEXT("response_format.image_size")), FString(TEXT("8K")));
    TestEqual(TEXT("transparent background"), Str(J, TEXT("response_format.background")), FString(TEXT("transparent")));
    TestEqual(TEXT("transparent forces PNG"), Str(J, TEXT("response_format.mime_type")), FString(TEXT("image/png")));
    TestEqual(TEXT("thinking level"), Str(J, TEXT("generation_config.thinking_level")), FString(TEXT("medium")));

    TestFalse(TEXT("no seed (undocumented)"), Has(J, TEXT("generation_config.seed")));
    TestFalse(TEXT("no root seed"), Has(J, TEXT("seed")));
    TestFalse(TEXT("no generateContent body"), Has(J, TEXT("contents")));
    TestFalse(TEXT("no generationConfig"), Has(J, TEXT("generationConfig")));
    TestFalse(TEXT("no response_modalities (removed May 2026)"), Has(J, TEXT("response_modalities")));
    TestFalse(TEXT("no image_config (moved to response_format)"), Has(J, TEXT("generation_config.image_config")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNanoBananaBridge_GoogleInteractionsDefaults_Test,
    "UnrealBanana.Providers.GoogleInteractions.Defaults",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNanoBananaBridge_GoogleInteractionsDefaults_Test::RunTest(const FString&)
{
    FNanoBananaRequest R = MakeRequest(ENanoBananaModel::NanoBanana3);
    R.Aspect = ENanoBananaAspect::Auto;
    R.Resolution = ENanoBananaResolution::Auto;
    R.OutputFormat = ENanoBananaOutputFormat::JPEG;
    const TSharedPtr<FJsonObject> J = NanoBanana::Json::Parse(
        FGoogleInteractionsProvider::BuildRequestJson(R, FNanoBananaModelRegistry::Find(R.Model), TEXT("m"), {}));
    if (!TestTrue(TEXT("valid JSON"), J.IsValid())) return false;

    TestEqual(TEXT("JPEG requested"), Str(J, TEXT("response_format.mime_type")), FString(TEXT("image/jpeg")));
    TestFalse(TEXT("auto: no aspect_ratio"), Has(J, TEXT("response_format.aspect_ratio")));
    TestFalse(TEXT("auto: no image_size"), Has(J, TEXT("response_format.image_size")));
    TestFalse(TEXT("opaque: no background"), Has(J, TEXT("response_format.background")));
    TestFalse(TEXT("default thinking: no generation_config"), Has(J, TEXT("generation_config")));
    TestFalse(TEXT("text-only: one input part"), Has(J, TEXT("input.1")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNanoBananaBridge_GoogleInteractionsParsing_Test,
    "UnrealBanana.Providers.GoogleInteractions.ResponseParsing",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNanoBananaBridge_GoogleInteractionsParsing_Test::RunTest(const FString&)
{
    using FResult = FGoogleInteractionsProvider::FInteractionResult;
    using EOutcome = FGoogleInteractionsProvider::EOutcome;

    // "iVBORw0KGgo=" decodes to the 8-byte PNG signature.
    const FString Completed = TEXT("{\"id\":\"int-1\",\"status\":\"completed\",\"object\":\"interaction\",\"steps\":["
        "{\"type\":\"thought\",\"summary\":[{\"type\":\"image\",\"data\":\"iVBORw0KGgo=\",\"mime_type\":\"image/png\"}]},"
        "{\"type\":\"model_output\",\"content\":["
            "{\"type\":\"text\",\"text\":\"here you go\"},"
            "{\"type\":\"image\",\"data\":\"iVBORw0KGgo=\",\"mime_type\":\"image/png\"},"
            "{\"type\":\"image\",\"data\":\"PHN2Zy8+\",\"mime_type\":\"image/svg+xml\"}"
        "]}]}");
    FResult R;
    TestTrue(TEXT("parses"), FGoogleInteractionsProvider::ParseInteraction(Completed, R));
    TestEqual(TEXT("id"), R.Id, FString(TEXT("int-1")));
    TestEqual(TEXT("thought draft and SVG skipped, final PNG kept"), R.Images.Num(), 1);
    TestEqual(TEXT("PNG bytes"), R.Images.Num() == 1 ? R.Images[0].Num() : 0, 8);
    TestEqual(TEXT("text collected"), R.Text, FString(TEXT("here you go")));
    TestTrue(TEXT("completed -> succeeded"), FGoogleInteractionsProvider::Classify(R) == EOutcome::Succeeded);

    FResult P;
    FGoogleInteractionsProvider::ParseInteraction(TEXT("{\"id\":\"int-2\",\"status\":\"in_progress\"}"), P);
    TestTrue(TEXT("in_progress -> pending"), FGoogleInteractionsProvider::Classify(P) == EOutcome::Pending);

    FResult F;
    FGoogleInteractionsProvider::ParseInteraction(
        TEXT("{\"id\":\"int-3\",\"status\":\"failed\",\"errors\":[{\"code\":\"x/safety\",\"message\":\"Blocked by safety filters.\"}]}"), F);
    TestTrue(TEXT("failed -> failed"), FGoogleInteractionsProvider::Classify(F) == EOutcome::Failed);
    TestTrue(TEXT("error message surfaced"), FGoogleInteractionsProvider::DescribeFailure(F, FString()).Contains(TEXT("Blocked by safety")));

    FResult T;
    FGoogleInteractionsProvider::ParseInteraction(
        TEXT("{\"status\":\"completed\",\"steps\":[{\"type\":\"model_output\",\"content\":[{\"type\":\"text\",\"text\":\"I can't draw that\"}]}]}"), T);
    TestTrue(TEXT("completed without image -> failed"), FGoogleInteractionsProvider::Classify(T) == EOutcome::Failed);
    TestTrue(TEXT("text answer surfaced"), FGoogleInteractionsProvider::DescribeFailure(T, FString()).Contains(TEXT("I can't draw that")));

    FResult Bad;
    TestFalse(TEXT("invalid JSON rejected"), FGoogleInteractionsProvider::ParseInteraction(TEXT("not json"), Bad));
    return true;
}

// ============================================================
// FAL.ai
// ============================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNanoBananaBridge_FalUrls_Test,
    "UnrealBanana.Providers.Fal.BuildUrls",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNanoBananaBridge_FalUrls_Test::RunTest(const FString&)
{
    TestEqual(TEXT("sync"),
        FFalAiProvider::BuildSyncUrl(FString(), TEXT("google/nano-banana-3/edit")),
        FString(TEXT("https://fal.run/google/nano-banana-3/edit")));
    TestEqual(TEXT("queue submit keeps sub-path"),
        FFalAiProvider::BuildQueueSubmitUrl(FString(), TEXT("google/nano-banana-3/edit")),
        FString(TEXT("https://queue.fal.run/google/nano-banana-3/edit")));
    TestEqual(TEXT("queue status uses app id (M3)"),
        FFalAiProvider::BuildQueueStatusUrl(FString(), TEXT("fal-ai/nano-banana-2/edit"), TEXT("REQ123")),
        FString(TEXT("https://queue.fal.run/fal-ai/nano-banana-2/requests/REQ123/status")));
    TestEqual(TEXT("queue result uses app id (M3)"),
        FFalAiProvider::BuildQueueResultUrl(FString(), TEXT("fal-ai/nano-banana-2/edit"), TEXT("REQ123")),
        FString(TEXT("https://queue.fal.run/fal-ai/nano-banana-2/requests/REQ123")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNanoBananaBridge_FalRequestJson_Test,
    "UnrealBanana.Providers.Fal.BuildRequestJson",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNanoBananaBridge_FalRequestJson_Test::RunTest(const FString&)
{
    FNanoBananaRequest R = MakeRequest(ENanoBananaModel::NanoBanana3);
    R.Seed = 0;
    const FNanoBananaModelInfo* Info = FNanoBananaModelRegistry::Find(R.Model);
    const TSharedPtr<FJsonObject> J = NanoBanana::Json::Parse(FFalAiProvider::BuildRequestJson(R, Info, MakeFakePngs(1), 2));
    if (!TestTrue(TEXT("valid JSON"), J.IsValid())) return false;

    TestEqual(TEXT("prompt with folded negative"), Str(J, TEXT("prompt")), FString(TEXT("a banana\n\nAvoid: blurry")));
    TestEqual(TEXT("num_images"), Num(J, TEXT("num_images")), 2.0);
    TestEqual(TEXT("aspect_ratio"), Str(J, TEXT("aspect_ratio")), FString(TEXT("16:9")));
    TestEqual(TEXT("resolution"), Str(J, TEXT("resolution")), FString(TEXT("2K")));
    TestEqual(TEXT("output_format"), Str(J, TEXT("output_format")), FString(TEXT("png")));
    TestTrue(TEXT("image_urls data URI"), Str(J, TEXT("image_urls.0")).StartsWith(TEXT("data:image/png;base64,")));
    TestFalse(TEXT("no negative_prompt (M13)"), Has(J, TEXT("negative_prompt")));
    TestFalse(TEXT("no singular image_url"), Has(J, TEXT("image_url")));
    TestFalse(TEXT("seed 0 not sent"), Has(J, TEXT("seed")));

    R.Aspect = ENanoBananaAspect::MatchInput;
    const TSharedPtr<FJsonObject> J2 = NanoBanana::Json::Parse(FFalAiProvider::BuildRequestJson(R, Info, MakeFakePngs(1), 1));
    TestEqual(TEXT("match input -> auto"), Str(J2, TEXT("aspect_ratio")), FString(TEXT("auto")));

    const TSharedPtr<FJsonObject> J3 = NanoBanana::Json::Parse(FFalAiProvider::BuildRequestJson(R, Info, {}, 9));
    TestEqual(TEXT("num_images clamped to 4"), Num(J3, TEXT("num_images")), 4.0);
    TestFalse(TEXT("text-only: no image_urls"), Has(J3, TEXT("image_urls")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNanoBananaBridge_FalResultParsing_Test,
    "UnrealBanana.Providers.Fal.ResultParsing",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNanoBananaBridge_FalResultParsing_Test::RunTest(const FString&)
{
    TArray<FString> Urls;
    TestTrue(TEXT("images[].url"), FFalAiProvider::ParseResultImageUrls(
        TEXT("{\"images\":[{\"url\":\"https://a/1.png\"},{\"url\":\"https://a/2.png\"}]}"), Urls));
    TestEqual(TEXT("two urls"), Urls.Num(), 2);
    TestTrue(TEXT("data.images[].url"), FFalAiProvider::ParseResultImageUrls(
        TEXT("{\"data\":{\"images\":[{\"url\":\"https://a/1.png\"}]}}"), Urls));
    TestFalse(TEXT("no images"), FFalAiProvider::ParseResultImageUrls(TEXT("{\"detail\":\"x\"}"), Urls));
    return true;
}

// ============================================================
// Replicate
// ============================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNanoBananaBridge_ReplicateUrl_Test,
    "UnrealBanana.Providers.Replicate.BuildPredictionUrl",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNanoBananaBridge_ReplicateUrl_Test::RunTest(const FString&)
{
    FString Version;
    TestEqual(TEXT("official model endpoint (C4)"),
        FReplicateProvider::BuildPredictionUrl(FString(), TEXT("google/nano-banana-3"), FString(), Version),
        FString(TEXT("https://api.replicate.com/v1/models/google/nano-banana-3/predictions")));
    TestTrue(TEXT("no version for model endpoint"), Version.IsEmpty());

    TestEqual(TEXT("owner/model:version -> /predictions"),
        FReplicateProvider::BuildPredictionUrl(TEXT("https://x.example.com/api/"), TEXT("me/custom:abc123"), FString(), Version),
        FString(TEXT("https://x.example.com/api/predictions")));
    TestEqual(TEXT("version parsed"), Version, FString(TEXT("abc123")));

    TestEqual(TEXT("pinned hash -> /predictions"),
        FReplicateProvider::BuildPredictionUrl(FString(), TEXT("google/nano-banana"), TEXT("deadbeef"), Version),
        FString(TEXT("https://api.replicate.com/v1/predictions")));
    TestEqual(TEXT("pinned hash used"), Version, FString(TEXT("deadbeef")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNanoBananaBridge_ReplicateRequestJson_Test,
    "UnrealBanana.Providers.Replicate.BuildRequestJson",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNanoBananaBridge_ReplicateRequestJson_Test::RunTest(const FString&)
{
    FNanoBananaRequest R = MakeRequest(ENanoBananaModel::NanoBanana3);
    R.bTransparentBackground = true;
    R.ThinkingLevel = ENanoBananaThinkingLevel::Minimal;
    const FNanoBananaModelInfo* Info = FNanoBananaModelRegistry::Find(R.Model);
    const TSharedPtr<FJsonObject> J = NanoBanana::Json::Parse(FReplicateProvider::BuildRequestJson(R, Info, MakeFakePngs(1), FString()));
    if (!TestTrue(TEXT("valid JSON"), J.IsValid())) return false;

    TestFalse(TEXT("no model field (C4)"), Has(J, TEXT("model")));
    TestFalse(TEXT("no version for model endpoint"), Has(J, TEXT("version")));
    TestEqual(TEXT("prompt"), Str(J, TEXT("input.prompt")), FString(TEXT("a banana\n\nAvoid: blurry")));
    TestEqual(TEXT("aspect_ratio"), Str(J, TEXT("input.aspect_ratio")), FString(TEXT("16:9")));
    TestEqual(TEXT("resolution (M2)"), Str(J, TEXT("input.resolution")), FString(TEXT("2K")));
    TestEqual(TEXT("output_format"), Str(J, TEXT("input.output_format")), FString(TEXT("png")));
    TestEqual(TEXT("thinking_level"), Str(J, TEXT("input.thinking_level")), FString(TEXT("minimal")));
    TestTrue(TEXT("transparent_background"), Has(J, TEXT("input.transparent_background")));
    TestTrue(TEXT("image_input data URI"), Str(J, TEXT("input.image_input.0")).StartsWith(TEXT("data:image/png;base64,")));
    for (const TCHAR* Absent : { TEXT("input.width"), TEXT("input.height"), TEXT("input.num_outputs"),
                                 TEXT("input.negative_prompt"), TEXT("input.image"), TEXT("input.seed") })
    {
        TestFalse(*FString::Printf(TEXT("no %s (M2)"), Absent), Has(J, Absent));
    }

    R.Aspect = ENanoBananaAspect::MatchInput;
    R.OutputFormat = ENanoBananaOutputFormat::JPEG;
    const TSharedPtr<FJsonObject> J2 = NanoBanana::Json::Parse(FReplicateProvider::BuildRequestJson(R, Info, MakeFakePngs(1), TEXT("abc")));
    TestEqual(TEXT("match input"), Str(J2, TEXT("input.aspect_ratio")), FString(TEXT("match_input_image")));
    TestEqual(TEXT("jpg"), Str(J2, TEXT("input.output_format")), FString(TEXT("jpg")));
    TestEqual(TEXT("version when pinned"), Str(J2, TEXT("version")), FString(TEXT("abc")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNanoBananaBridge_ReplicateOutputParsing_Test,
    "UnrealBanana.Providers.Replicate.OutputParsing",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNanoBananaBridge_ReplicateOutputParsing_Test::RunTest(const FString&)
{
    TArray<FString> Urls;
    TestTrue(TEXT("string output"), FReplicateProvider::ParseOutputUrls(TEXT("{\"status\":\"succeeded\",\"output\":\"https://r/1.png\"}"), Urls));
    TestEqual(TEXT("one url"), Urls.Num(), 1);
    TestTrue(TEXT("array output"), FReplicateProvider::ParseOutputUrls(TEXT("{\"output\":[\"https://r/1.png\",\"https://r/2.png\"]}"), Urls));
    TestEqual(TEXT("two urls"), Urls.Num(), 2);
    TestFalse(TEXT("null output"), FReplicateProvider::ParseOutputUrls(TEXT("{\"output\":null}"), Urls));
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
