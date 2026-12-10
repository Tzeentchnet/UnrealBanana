#include "GoogleInteractionsProvider.h"
#include "GoogleGeminiProvider.h"
#include "Http/Base64Image.h"
#include "Http/JsonResponseScanner.h"
#include "Http/PollLoop.h"
#include "NanoBananaModelRegistry.h"
#include "NanoBananaSettings.h"
#include "NanoBananaLog.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "Dom/JsonObject.h"
#include "Misc/Base64.h"

using namespace NanoBanana::Http;

const TCHAR* FGoogleInteractionsProvider::ApiRevision = TEXT("2026-05-20");

FString FGoogleInteractionsProvider::BuildCreateUrl(const FString& BaseUrlOverride)
{
    return FGoogleGeminiProvider::ResolveBaseUrl(BaseUrlOverride) + TEXT("/interactions");
}

FString FGoogleInteractionsProvider::BuildGetUrl(const FString& BaseUrlOverride, const FString& InteractionId)
{
    return FString::Printf(TEXT("%s/interactions/%s"), *FGoogleGeminiProvider::ResolveBaseUrl(BaseUrlOverride), *InteractionId);
}

FString FGoogleInteractionsProvider::BuildRequestJson(const FNanoBananaRequest& Request, const FNanoBananaModelInfo* ModelInfo,
    const FString& ModelId, const TArray<TArray<uint8>>& EncodedReferences)
{
    TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
    Root->SetStringField(TEXT("model"), ModelId);

    // input: [ {type: text}, {type: image, data, mime_type}*N ]
    TArray<TSharedPtr<FJsonValue>> Input;
    {
        TSharedPtr<FJsonObject> Text = MakeShared<FJsonObject>();
        Text->SetStringField(TEXT("type"), TEXT("text"));
        Text->SetStringField(TEXT("text"), FNanoBananaTypeUtils::BuildEffectivePrompt(Request));
        Input.Add(MakeShared<FJsonValueObject>(Text));
    }
    for (const TArray<uint8>& Img : EncodedReferences)
    {
        if (Img.Num() == 0) continue;
        TSharedPtr<FJsonObject> Part = MakeShared<FJsonObject>();
        Part->SetStringField(TEXT("type"), TEXT("image"));
        Part->SetStringField(TEXT("data"), FBase64::Encode(Img));
        Part->SetStringField(TEXT("mime_type"), NanoBanana::Image::SniffImageMimeType(Img));
        Input.Add(MakeShared<FJsonValueObject>(Part));
    }
    Root->SetArrayField(TEXT("input"), Input);

    // response_format: image output settings (replaced generationConfig.imageConfig).
    TSharedPtr<FJsonObject> Format = MakeShared<FJsonObject>();
    Format->SetStringField(TEXT("type"), TEXT("image"));
    // Without an explicit type the API picks JPEG for opaque images; honour the request.
    Format->SetStringField(TEXT("mime_type"),
        Request.OutputFormat == ENanoBananaOutputFormat::JPEG && !Request.bTransparentBackground ? TEXT("image/jpeg") : TEXT("image/png"));
    const FString Aspect = FNanoBananaTypeUtils::AspectToString(Request.Aspect); // empty for Auto / MatchInput
    if (!Aspect.IsEmpty())
    {
        Format->SetStringField(TEXT("aspect_ratio"), Aspect);
    }
    const bool bAcceptsSize = !ModelInfo || ModelInfo->bAcceptsResolutionParam;
    const FString Size = FNanoBananaTypeUtils::ResolutionToString(Request.Resolution); // uppercase "2K": "2k" is rejected
    if (bAcceptsSize && !Size.IsEmpty())
    {
        Format->SetStringField(TEXT("image_size"), Size);
    }
    if (Request.bTransparentBackground)
    {
        Format->SetStringField(TEXT("background"), TEXT("transparent"));
    }
    Root->SetObjectField(TEXT("response_format"), Format);

    // generation_config: thinking only. Seed and output count aren't documented for image models.
    const FString Thinking = FNanoBananaTypeUtils::ThinkingLevelToString(Request.ThinkingLevel);
    if (!Thinking.IsEmpty())
    {
        TSharedPtr<FJsonObject> Gen = MakeShared<FJsonObject>();
        Gen->SetStringField(TEXT("thinking_level"), Thinking);
        Root->SetObjectField(TEXT("generation_config"), Gen);
    }

    return NanoBanana::Json::Serialize(Root);
}

bool FGoogleInteractionsProvider::ParseInteraction(const FString& Body, FInteractionResult& Out)
{
    Out = FInteractionResult();
    const TSharedPtr<FJsonObject> Json = NanoBanana::Json::Parse(Body);
    if (!Json.IsValid()) return false;

    Json->TryGetStringField(TEXT("id"), Out.Id);
    Json->TryGetStringField(TEXT("status"), Out.Status);

    auto AppendError = [&Out](const FString& Msg)
    {
        if (Msg.IsEmpty()) return;
        if (!Out.Error.IsEmpty()) Out.Error += TEXT(" ");
        Out.Error += Msg;
    };
    FString Msg;
    if (NanoBanana::Json::TryGetStringPath(Json, TEXT("error.message"), Msg)) AppendError(Msg);
    const TArray<TSharedPtr<FJsonValue>>* Errors = nullptr;
    if (Json->TryGetArrayField(TEXT("errors"), Errors))
    {
        for (const TSharedPtr<FJsonValue>& E : *Errors)
        {
            const TSharedPtr<FJsonObject>* EO = nullptr;
            if (E.IsValid() && E->TryGetObject(EO) && (*EO)->TryGetStringField(TEXT("message"), Msg)) AppendError(Msg);
        }
    }

    // steps[type == model_output].content[type == image | text]. "thought" steps hold
    // interim draft images and are skipped.
    const TArray<TSharedPtr<FJsonValue>>* Steps = nullptr;
    if (!Json->TryGetArrayField(TEXT("steps"), Steps)) return true;
    for (const TSharedPtr<FJsonValue>& StepVal : *Steps)
    {
        const TSharedPtr<FJsonObject>* Step = nullptr;
        FString StepType;
        if (!StepVal.IsValid() || !StepVal->TryGetObject(Step) || !(*Step)->TryGetStringField(TEXT("type"), StepType)
            || StepType != TEXT("model_output"))
        {
            continue;
        }
        const TArray<TSharedPtr<FJsonValue>>* Content = nullptr;
        if (!(*Step)->TryGetArrayField(TEXT("content"), Content)) continue;
        for (const TSharedPtr<FJsonValue>& ItemVal : *Content)
        {
            const TSharedPtr<FJsonObject>* Item = nullptr;
            FString ItemType;
            if (!ItemVal.IsValid() || !ItemVal->TryGetObject(Item) || !(*Item)->TryGetStringField(TEXT("type"), ItemType)) continue;

            if (ItemType == TEXT("image"))
            {
                FString Mime, Data;
                (*Item)->TryGetStringField(TEXT("mime_type"), Mime);
                if (Mime.Equals(TEXT("image/svg+xml"), ESearchCase::IgnoreCase)) continue; // SVG layering: v0.4
                TArray<uint8> Img;
                if ((*Item)->TryGetStringField(TEXT("data"), Data) && FBase64::Decode(Data, Img) && Img.Num() > 0)
                {
                    Out.Images.Add(MoveTemp(Img));
                }
            }
            else if (ItemType == TEXT("text"))
            {
                FString T;
                if ((*Item)->TryGetStringField(TEXT("text"), T)) Out.Text += T;
            }
        }
    }
    return true;
}

FGoogleInteractionsProvider::EOutcome FGoogleInteractionsProvider::Classify(const FInteractionResult& R)
{
    if (R.Status == TEXT("in_progress")) return EOutcome::Pending;
    if (R.Images.Num() > 0 && (R.Status.IsEmpty() || R.Status == TEXT("completed") || R.Status == TEXT("incomplete")))
    {
        return EOutcome::Succeeded;
    }
    return EOutcome::Failed;
}

FString FGoogleInteractionsProvider::DescribeFailure(const FInteractionResult& R, const FString& Body)
{
    const FString Status = R.Status.IsEmpty() ? FString(TEXT("no status")) : R.Status;
    if (!R.Error.IsEmpty())
    {
        return FString::Printf(TEXT("Gemini interaction %s: %s"), *Status, *R.Error.Left(512));
    }
    if (!R.Text.IsEmpty())
    {
        return FString::Printf(TEXT("Gemini answered with text instead of an image (%s): %s"), *Status, *R.Text.Left(512));
    }
    if (R.Status == TEXT("requires_action") || R.Status == TEXT("requires_continuation"))
    {
        return FString::Printf(TEXT("Gemini interaction stopped with status %s, which the plugin doesn't handle (no tools are sent)."), *Status);
    }
    return FString::Printf(TEXT("Gemini interaction returned no images (%s). Body: %s"), *Status, *Body.Left(512));
}

TSharedRef<IHttpRequest, ESPMode::ThreadSafe> FGoogleInteractionsProvider::MakeHttpRequest(const FString& Url, const FString& Verb,
    const FString& ApiKey)
{
    TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
    Req->SetURL(Url);
    Req->SetVerb(Verb);
    Req->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
    Req->SetHeader(TEXT("x-goog-api-key"), ApiKey);
    Req->SetHeader(TEXT("Api-Revision"), ApiRevision);
    Req->SetTimeout((float)FMath::Max(5, UNanoBananaSettings::Get().RequestTimeoutSeconds));
    return Req;
}

void FGoogleInteractionsProvider::Finish(const FString& Body, const FProviderCallbacks& Callbacks)
{
    if (Callbacks.OnProgress) Callbacks.OnProgress(0.85f, TEXT("Decoding Gemini response"));
    FInteractionResult Result;
    if (!ParseInteraction(Body, Result))
    {
        if (Callbacks.OnFailure) Callbacks.OnFailure(FString::Printf(TEXT("Gemini returned an unparseable response: %s"), *Body.Left(512)));
        return;
    }
    if (Classify(Result) != EOutcome::Succeeded)
    {
        if (Callbacks.OnFailure) Callbacks.OnFailure(DescribeFailure(Result, Body));
        return;
    }
    if (Result.Status == TEXT("incomplete"))
    {
        UE_LOG(LogNanoBanana, Warning, TEXT("Google: interaction %s ended 'incomplete' but returned %d image(s); using them."),
            *Result.Id, Result.Images.Num());
    }
    if (Callbacks.OnSuccess) Callbacks.OnSuccess(MoveTemp(Result.Images), Body);
}

void FGoogleInteractionsProvider::Submit(const FProviderRequest& PR, const FProviderCallbacks& Callbacks)
{
    const UNanoBananaSettings& S = UNanoBananaSettings::Get();
    BaseUrl = S.Google.BaseUrlOverride;

    if (PR.Request.Seed != 0)
    {
        UE_LOG(LogNanoBanana, Log, TEXT("Google: the Interactions API doesn't document seed for image models; not sent."));
    }

    const FString Body = BuildRequestJson(PR.Request, PR.ModelInfo, PR.ModelId, *PR.References);
    if (Callbacks.OnRequestBuilt) Callbacks.OnRequestBuilt(Body);
    if (Callbacks.OnProgress) Callbacks.OnProgress(0.2f, FString::Printf(TEXT("Calling Gemini %s (Interactions)"), *PR.ModelId));

    TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = MakeHttpRequest(BuildCreateUrl(BaseUrl), TEXT("POST"), PR.ApiKey);
    Req->SetContentAsString(Body);
    InFlight = Req;

    const FString ApiKey = PR.ApiKey;
    TWeakPtr<FGoogleInteractionsProvider, ESPMode::ThreadSafe> WeakThis = StaticCastSharedRef<FGoogleInteractionsProvider>(AsShared());
    Req->OnProcessRequestComplete().BindLambda(
        [WeakThis, Callbacks, ApiKey](FHttpRequestPtr, FHttpResponsePtr Resp, bool bSucceeded)
        {
            TSharedPtr<FGoogleInteractionsProvider, ESPMode::ThreadSafe> Pinned = WeakThis.Pin();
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

            FInteractionResult Result;
            if (ParseInteraction(RespStr, Result) && Classify(Result) == EOutcome::Pending)
            {
                if (Result.Id.IsEmpty())
                {
                    if (Callbacks.OnFailure) Callbacks.OnFailure(TEXT("Gemini interaction is in progress but returned no id to poll."));
                    return;
                }
                Pinned->StartPolling(Result.Id, ApiKey, Callbacks);
                return;
            }
            Finish(RespStr, Callbacks);
        });
    Req->ProcessRequest();
}

void FGoogleInteractionsProvider::StartPolling(const FString& InteractionId, const FString& ApiKey, const FProviderCallbacks& Callbacks)
{
    UE_LOG(LogNanoBanana, Log, TEXT("Google: interaction %s in progress; polling."), *InteractionId);

    TSharedPtr<FPollLoop, ESPMode::ThreadSafe> Loop = MakeShared<FPollLoop, ESPMode::ThreadSafe>();
    Poll = Loop;
    Loop->MaxTotalSeconds = (float)FMath::Max(10, UNanoBananaSettings::Get().MaxPollSeconds);

    TWeakPtr<FGoogleInteractionsProvider, ESPMode::ThreadSafe> WeakThis = StaticCastSharedRef<FGoogleInteractionsProvider>(AsShared());
    const FString Url = BuildGetUrl(BaseUrl, InteractionId);
    Loop->RequestFactory = [Url, ApiKey]()
    {
        return MakeHttpRequest(Url, TEXT("GET"), ApiKey);
    };
    Loop->DecideFn = [](int32 HttpCode, const FString& Body, FString& OutErr) -> EPollDecision
    {
        if (HttpCode < 200 || HttpCode >= 300)
        {
            FString Msg;
            NanoBanana::Json::TryGetStringPath(NanoBanana::Json::Parse(Body), TEXT("error.message"), Msg);
            OutErr = FString::Printf(TEXT("Gemini poll HTTP %d: %s"), HttpCode, Msg.IsEmpty() ? *Body.Left(256) : *Msg);
            return EPollDecision::Failed;
        }
        FInteractionResult Result;
        if (ParseInteraction(Body, Result) && Classify(Result) == EOutcome::Pending)
        {
            return EPollDecision::Continue;
        }
        return EPollDecision::Succeeded; // finished; Finish() reports success or failure from the body
    };
    Loop->OnProgress = [Callbacks](float F)
    {
        if (Callbacks.OnProgress) Callbacks.OnProgress(0.3f + 0.5f * F, TEXT("Gemini: waiting for interaction"));
    };
    Loop->OnFailed = [Callbacks](const FString& E)
    {
        if (Callbacks.OnFailure) Callbacks.OnFailure(E);
    };
    Loop->OnSucceeded = [WeakThis, Callbacks](const FString& FinalBody)
    {
        TSharedPtr<FGoogleInteractionsProvider, ESPMode::ThreadSafe> P = WeakThis.Pin();
        if (P.IsValid() && !P->bCanceled) Finish(FinalBody, Callbacks);
    };
    Loop->Start();
}

void FGoogleInteractionsProvider::Cancel()
{
    bCanceled = true;
    if (InFlight.IsValid()) { InFlight->CancelRequest(); InFlight.Reset(); }
    if (Poll.IsValid()) { Poll->Cancel(); Poll.Reset(); }
}
