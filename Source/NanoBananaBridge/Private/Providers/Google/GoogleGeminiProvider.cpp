#include "GoogleGeminiProvider.h"
#include "Http/Base64Image.h"
#include "Http/JsonResponseScanner.h"
#include "NanoBananaModelRegistry.h"
#include "NanoBananaSettings.h"
#include "NanoBananaLog.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "Dom/JsonObject.h"
#include "Misc/Base64.h"

FString FGoogleGeminiProvider::ResolveBaseUrl(const FString& BaseUrlOverride)
{
    FString Base = BaseUrlOverride.TrimStartAndEnd();
    if (Base.IsEmpty()) Base = TEXT("https://generativelanguage.googleapis.com/v1beta");
    while (Base.EndsWith(TEXT("/"))) Base.LeftChopInline(1);
    return Base;
}

FString FGoogleGeminiProvider::BuildEndpointUrl(const FString& BaseUrlOverride, const FString& ModelId)
{
    return FString::Printf(TEXT("%s/models/%s:generateContent"), *ResolveBaseUrl(BaseUrlOverride), *ModelId);
}

FString FGoogleGeminiProvider::BuildRequestJson(const FNanoBananaRequest& Request, const FNanoBananaModelInfo* ModelInfo,
    const TArray<TArray<uint8>>& EncodedReferences)
{
    TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();

    // contents: [ { role: "user", parts: [ {text}, {inlineData}*N ] } ]
    TArray<TSharedPtr<FJsonValue>> Parts;
    {
        TSharedPtr<FJsonObject> TextPart = MakeShared<FJsonObject>();
        TextPart->SetStringField(TEXT("text"), FNanoBananaTypeUtils::BuildEffectivePrompt(Request));
        Parts.Add(MakeShared<FJsonValueObject>(TextPart));
    }
    for (const TArray<uint8>& Img : EncodedReferences)
    {
        if (Img.Num() == 0) continue;
        TSharedPtr<FJsonObject> Inline = MakeShared<FJsonObject>();
        Inline->SetStringField(TEXT("mimeType"), NanoBanana::Image::SniffImageMimeType(Img));
        Inline->SetStringField(TEXT("data"), FBase64::Encode(Img));
        TSharedPtr<FJsonObject> Part = MakeShared<FJsonObject>();
        Part->SetObjectField(TEXT("inlineData"), Inline);
        Parts.Add(MakeShared<FJsonValueObject>(Part));
    }

    TSharedPtr<FJsonObject> UserContent = MakeShared<FJsonObject>();
    UserContent->SetStringField(TEXT("role"), TEXT("user"));
    UserContent->SetArrayField(TEXT("parts"), Parts);
    TArray<TSharedPtr<FJsonValue>> Contents;
    Contents.Add(MakeShared<FJsonValueObject>(UserContent));
    Root->SetArrayField(TEXT("contents"), Contents);

    // generationConfig (imageConfig and thinkingConfig live INSIDE it)
    TSharedPtr<FJsonObject> Gen = MakeShared<FJsonObject>();
    TArray<TSharedPtr<FJsonValue>> Modalities;
    Modalities.Add(MakeShared<FJsonValueString>(TEXT("TEXT")));
    Modalities.Add(MakeShared<FJsonValueString>(TEXT("IMAGE")));
    Gen->SetArrayField(TEXT("responseModalities"), Modalities);

    TSharedPtr<FJsonObject> ImgCfg = MakeShared<FJsonObject>();
    const FString Aspect = FNanoBananaTypeUtils::AspectToString(Request.Aspect); // empty for Auto / MatchInput
    if (!Aspect.IsEmpty())
    {
        ImgCfg->SetStringField(TEXT("aspectRatio"), Aspect);
    }
    const bool bAcceptsSize = !ModelInfo || ModelInfo->bAcceptsResolutionParam;
    const FString Size = FNanoBananaTypeUtils::ResolutionToString(Request.Resolution);
    if (bAcceptsSize && !Size.IsEmpty())
    {
        ImgCfg->SetStringField(TEXT("imageSize"), Size);
    }
    if (ImgCfg->Values.Num() > 0)
    {
        Gen->SetObjectField(TEXT("imageConfig"), ImgCfg);
    }

    const FString Thinking = FNanoBananaTypeUtils::ThinkingLevelToString(Request.ThinkingLevel);
    if (!Thinking.IsEmpty())
    {
        TSharedPtr<FJsonObject> ThinkCfg = MakeShared<FJsonObject>();
        ThinkCfg->SetStringField(TEXT("thinkingLevel"), Thinking);
        Gen->SetObjectField(TEXT("thinkingConfig"), ThinkCfg);
    }

    const bool bSeedAllowed = !ModelInfo || ModelInfo->bGoogleSeed;
    if (Request.Seed != 0 && bSeedAllowed)
    {
        Gen->SetNumberField(TEXT("seed"), Request.Seed);
    }

    Root->SetObjectField(TEXT("generationConfig"), Gen);
    return NanoBanana::Json::Serialize(Root);
}

FString FGoogleGeminiProvider::DescribeNoImageResponse(const FString& Body)
{
    using namespace NanoBanana::Json;
    const TSharedPtr<FJsonObject> Json = Parse(Body);
    if (!Json.IsValid())
    {
        return FString::Printf(TEXT("Gemini returned an unparseable response: %s"), *Body.Left(512));
    }

    FString BlockReason;
    if (TryGetStringPath(Json, TEXT("promptFeedback.blockReason"), BlockReason))
    {
        FString Msg;
        TryGetStringPath(Json, TEXT("promptFeedback.blockReasonMessage"), Msg);
        return FString::Printf(TEXT("Gemini blocked the prompt (%s). %s"), *BlockReason, *Msg).TrimEnd();
    }

    FString Finish;
    if (TryGetStringPath(Json, TEXT("candidates.0.finishReason"), Finish) && Finish != TEXT("STOP"))
    {
        FString Msg;
        TryGetStringPath(Json, TEXT("candidates.0.finishMessage"), Msg);
        return FString::Printf(TEXT("Gemini returned no image (finishReason %s). %s"), *Finish, *Msg).TrimEnd();
    }

    // Collect any non-thought text the model returned instead of an image.
    FString Text;
    const TArray<TSharedPtr<FJsonValue>>* Candidates = nullptr;
    if (Json->TryGetArrayField(TEXT("candidates"), Candidates) && Candidates && Candidates->Num() > 0)
    {
        const TSharedPtr<FJsonObject>* Content = nullptr;
        const TArray<TSharedPtr<FJsonValue>>* Parts = nullptr;
        if ((*Candidates)[0]->AsObject()->TryGetObjectField(TEXT("content"), Content)
            && (*Content)->TryGetArrayField(TEXT("parts"), Parts))
        {
            for (const TSharedPtr<FJsonValue>& P : *Parts)
            {
                const TSharedPtr<FJsonObject> PO = P->AsObject();
                bool bThought = false;
                FString T;
                if (PO.IsValid() && !(PO->TryGetBoolField(TEXT("thought"), bThought) && bThought) && PO->TryGetStringField(TEXT("text"), T))
                {
                    Text += T;
                }
            }
        }
    }
    if (!Text.IsEmpty())
    {
        return FString::Printf(TEXT("Gemini answered with text instead of an image: %s"), *Text.Left(512));
    }
    return FString::Printf(TEXT("Gemini returned no images. Body: %s"), *Body.Left(512));
}

void FGoogleGeminiProvider::Submit(const FProviderRequest& PR, const FProviderCallbacks& Callbacks)
{
    const UNanoBananaSettings& S = UNanoBananaSettings::Get();

    if (PR.Request.Seed != 0 && PR.ModelInfo && !PR.ModelInfo->bGoogleSeed)
    {
        UE_LOG(LogNanoBanana, Log, TEXT("Google: seed isn't documented for %s; not sent."), *PR.ModelInfo->DisplayName.ToString());
    }
    if (PR.Request.OutputFormat != ENanoBananaOutputFormat::PNG)
    {
        UE_LOG(LogNanoBanana, Log, TEXT("Google: generateContent has no output-format input; the vendor's native format is kept."));
    }

    const FString Url = BuildEndpointUrl(S.Google.BaseUrlOverride, PR.ModelId);
    const FString Body = BuildRequestJson(PR.Request, PR.ModelInfo, *PR.References);

    if (Callbacks.OnRequestBuilt) Callbacks.OnRequestBuilt(Body);
    if (Callbacks.OnProgress) Callbacks.OnProgress(0.2f, FString::Printf(TEXT("Calling Gemini %s"), *PR.ModelId));

    TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
    InFlight = Req;
    Req->SetURL(Url);
    Req->SetVerb(TEXT("POST"));
    Req->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
    Req->SetHeader(TEXT("x-goog-api-key"), PR.ApiKey);
    Req->SetTimeout((float)FMath::Max(5, S.RequestTimeoutSeconds));
    Req->SetContentAsString(Body);

    TWeakPtr<FGoogleGeminiProvider, ESPMode::ThreadSafe> WeakThis = StaticCastSharedRef<FGoogleGeminiProvider>(AsShared());
    Req->OnProcessRequestComplete().BindLambda(
        [WeakThis, Callbacks](FHttpRequestPtr, FHttpResponsePtr Resp, bool bSucceeded)
        {
            TSharedPtr<FGoogleGeminiProvider, ESPMode::ThreadSafe> Pinned = WeakThis.Pin();
            if (!Pinned.IsValid() || Pinned->bCanceled) return;
            Pinned->InFlight.Reset();

            if (!bSucceeded || !Resp.IsValid())
            {
                if (Callbacks.OnFailure) Callbacks.OnFailure(TEXT("Gemini request failed (network error or timeout)."));
                return;
            }
            const int32 Code = Resp->GetResponseCode();
            const FString RespStr = Resp->GetContentAsString();
            if (Code < 200 || Code >= 300)
            {
                FString Msg;
                NanoBanana::Json::TryGetStringPath(NanoBanana::Json::Parse(RespStr), TEXT("error.message"), Msg);
                if (Callbacks.OnFailure) Callbacks.OnFailure(FString::Printf(TEXT("Gemini HTTP %d: %s"), Code, Msg.IsEmpty() ? *RespStr.Left(512) : *Msg));
                return;
            }

            if (Callbacks.OnProgress) Callbacks.OnProgress(0.85f, TEXT("Decoding Gemini response"));

            TArray<TArray<uint8>> Images;
            NanoBanana::Json::CollectInlineImagesFromResponseBody(RespStr, Images);
            if (Images.Num() == 0)
            {
                if (Callbacks.OnFailure) Callbacks.OnFailure(DescribeNoImageResponse(RespStr));
                return;
            }
            if (Callbacks.OnSuccess) Callbacks.OnSuccess(MoveTemp(Images), RespStr);
        });
    Req->ProcessRequest();
}

void FGoogleGeminiProvider::Cancel()
{
    bCanceled = true;
    if (InFlight.IsValid())
    {
        InFlight->CancelRequest();
        InFlight.Reset();
    }
}
