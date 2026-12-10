#include "ReplicateProvider.h"
#include "Http/Base64Image.h"
#include "Http/ImageDownloader.h"
#include "Http/JsonResponseScanner.h"
#include "Http/PollLoop.h"
#include "NanoBananaModelRegistry.h"
#include "NanoBananaSettings.h"
#include "NanoBananaLog.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "Dom/JsonObject.h"

namespace
{
    FString ReplicateApiBase(const FString& Override)
    {
        FString Base = Override.TrimStartAndEnd();
        if (Base.IsEmpty()) Base = TEXT("https://api.replicate.com/v1");
        while (Base.EndsWith(TEXT("/"))) Base.LeftChopInline(1);
        return Base;
    }

    float ReplicateRequestTimeout()
    {
        return (float)FMath::Max(5, UNanoBananaSettings::Get().RequestTimeoutSeconds);
    }

    FString ReplicatePinnedVersionFor(ENanoBananaModel Model)
    {
        const UNanoBananaSettings& S = UNanoBananaSettings::Get();
        switch (Model)
        {
        case ENanoBananaModel::NanoBanana:    return S.Replicate.NanoBananaVersionHash.TrimStartAndEnd();
        case ENanoBananaModel::NanoBananaPro: return S.Replicate.NanoBananaProVersionHash.TrimStartAndEnd();
        default:                              return FString();
        }
    }

    FString ReplicateErrorDetail(const FString& Body)
    {
        FString Detail;
        const TSharedPtr<FJsonObject> J = NanoBanana::Json::Parse(Body);
        if (J.IsValid() && !J->TryGetStringField(TEXT("detail"), Detail))
        {
            J->TryGetStringField(TEXT("title"), Detail);
        }
        return Detail.IsEmpty() ? Body.Left(512) : Detail;
    }
}

FString FReplicateProvider::BuildPredictionUrl(const FString& BaseUrlOverride, const FString& ModelRef,
    const FString& VersionOverride, FString& OutVersion)
{
    const FString Base = ReplicateApiBase(BaseUrlOverride);
    OutVersion.Reset();

    if (!VersionOverride.IsEmpty())
    {
        OutVersion = VersionOverride;
        return Base + TEXT("/predictions");
    }

    FString Model = ModelRef, Version;
    if (ModelRef.Split(TEXT(":"), &Model, &Version) && !Version.IsEmpty())
    {
        OutVersion = Version;
        return Base + TEXT("/predictions");
    }
    return FString::Printf(TEXT("%s/models/%s/predictions"), *Base, *ModelRef);
}

FString FReplicateProvider::BuildRequestJson(const FNanoBananaRequest& Request, const FNanoBananaModelInfo* ModelInfo,
    const TArray<TArray<uint8>>& EncodedReferences, const FString& Version)
{
    TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
    if (!Version.IsEmpty())
    {
        Root->SetStringField(TEXT("version"), Version);
    }

    // Schema of google/nano-banana* models: prompt, image_input, aspect_ratio, resolution,
    // output_format, thinking_level, transparent_background. No width/height,
    // num_outputs, seed or negative_prompt.
    TSharedPtr<FJsonObject> Input = MakeShared<FJsonObject>();
    Input->SetStringField(TEXT("prompt"), FNanoBananaTypeUtils::BuildEffectivePrompt(Request));

    if (Request.Aspect == ENanoBananaAspect::MatchInput)
    {
        Input->SetStringField(TEXT("aspect_ratio"), TEXT("match_input_image"));
    }
    else if (Request.Aspect != ENanoBananaAspect::Auto)
    {
        Input->SetStringField(TEXT("aspect_ratio"), FNanoBananaTypeUtils::AspectToString(Request.Aspect));
    }

    const bool bAcceptsResolution = !ModelInfo || ModelInfo->bAcceptsResolutionParam;
    const FString Res = FNanoBananaTypeUtils::ResolutionToString(Request.Resolution);
    if (bAcceptsResolution && !Res.IsEmpty())
    {
        Input->SetStringField(TEXT("resolution"), Res);
    }

    Input->SetStringField(TEXT("output_format"), Request.OutputFormat == ENanoBananaOutputFormat::JPEG ? TEXT("jpg") : TEXT("png"));

    const FString Thinking = FNanoBananaTypeUtils::ThinkingLevelToString(Request.ThinkingLevel);
    if (!Thinking.IsEmpty())
    {
        Input->SetStringField(TEXT("thinking_level"), Thinking);
    }
    if (Request.bTransparentBackground)
    {
        Input->SetBoolField(TEXT("transparent_background"), true);
    }

    if (EncodedReferences.Num() > 0)
    {
        TArray<TSharedPtr<FJsonValue>> Imgs;
        for (const TArray<uint8>& Img : EncodedReferences)
        {
            if (Img.Num() == 0) continue;
            Imgs.Add(MakeShared<FJsonValueString>(
                NanoBanana::Image::BytesToDataUri(Img, NanoBanana::Image::SniffImageMimeType(Img))));
        }
        Input->SetArrayField(TEXT("image_input"), Imgs);
    }

    Root->SetObjectField(TEXT("input"), Input);
    return NanoBanana::Json::Serialize(Root);
}

bool FReplicateProvider::ParseOutputUrls(const FString& Body, TArray<FString>& OutUrls)
{
    OutUrls.Reset();
    const TSharedPtr<FJsonObject> Json = NanoBanana::Json::Parse(Body);
    if (!Json.IsValid()) return false;

    const TArray<TSharedPtr<FJsonValue>>* OutArr = nullptr;
    FString Single;
    if (Json->TryGetArrayField(TEXT("output"), OutArr) && OutArr)
    {
        for (const TSharedPtr<FJsonValue>& V : *OutArr)
        {
            FString U;
            if (V.IsValid() && V->TryGetString(U) && !U.IsEmpty()) OutUrls.Add(U);
        }
    }
    else if (Json->TryGetStringField(TEXT("output"), Single) && !Single.IsEmpty())
    {
        OutUrls.Add(Single);
    }
    return OutUrls.Num() > 0;
}

void FReplicateProvider::Submit(const FProviderRequest& PR, const FProviderCallbacks& Callbacks)
{
    const UNanoBananaSettings& S = UNanoBananaSettings::Get();

    if (PR.Request.Seed != 0)
    {
        UE_LOG(LogNanoBanana, Log, TEXT("Replicate: Nano Banana models have no seed input; not sent."));
    }

    FString Version;
    const FString Url = BuildPredictionUrl(S.Replicate.BaseUrlOverride, PR.ModelId, ReplicatePinnedVersionFor(PR.Request.Model), Version);
    const FString Body = BuildRequestJson(PR.Request, PR.ModelInfo, *PR.References, Version);
    if (Callbacks.OnRequestBuilt) Callbacks.OnRequestBuilt(Body);
    if (Callbacks.OnProgress) Callbacks.OnProgress(0.2f, FString::Printf(TEXT("Replicate %s"), *PR.ModelId));

    TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
    InFlight = Req;
    Req->SetURL(Url);
    Req->SetVerb(TEXT("POST"));
    Req->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
    Req->SetHeader(TEXT("Authorization"), FString::Printf(TEXT("Bearer %s"), *PR.ApiKey));
    if (S.Replicate.bPreferSyncWait)
    {
        Req->SetHeader(TEXT("Prefer"), TEXT("wait"));
    }
    Req->SetTimeout(ReplicateRequestTimeout() + 5.0f);
    Req->SetContentAsString(Body);

    const FString ApiKey = PR.ApiKey;
    TWeakPtr<FReplicateProvider, ESPMode::ThreadSafe> WeakThis = StaticCastSharedRef<FReplicateProvider>(AsShared());
    Req->OnProcessRequestComplete().BindLambda(
        [WeakThis, Callbacks, ApiKey](FHttpRequestPtr, FHttpResponsePtr Resp, bool bSucceeded)
        {
            TSharedPtr<FReplicateProvider, ESPMode::ThreadSafe> P = WeakThis.Pin();
            if (!P.IsValid() || P->bCanceled) return;
            P->InFlight.Reset();
            if (!bSucceeded || !Resp.IsValid())
            {
                if (Callbacks.OnFailure) Callbacks.OnFailure(TEXT("Replicate request failed (network error or timeout)."));
                return;
            }
            const int32 Code = Resp->GetResponseCode();
            const FString RespStr = Resp->GetContentAsString();
            if (Code < 200 || Code >= 300)
            {
                if (Callbacks.OnFailure) Callbacks.OnFailure(FString::Printf(TEXT("Replicate HTTP %d: %s"), Code, *ReplicateErrorDetail(RespStr)));
                return;
            }
            P->HandleInitialResponse(RespStr, ApiKey, Callbacks);
        });
    Req->ProcessRequest();
}

void FReplicateProvider::HandleInitialResponse(const FString& Body, const FString& ApiKey, const FProviderCallbacks& Callbacks)
{
    const TSharedPtr<FJsonObject> Json = NanoBanana::Json::Parse(Body);
    if (!Json.IsValid())
    {
        if (Callbacks.OnFailure) Callbacks.OnFailure(TEXT("Replicate: failed to parse response JSON."));
        return;
    }

    FString Status;
    Json->TryGetStringField(TEXT("status"), Status);
    if (Status.Equals(TEXT("succeeded"), ESearchCase::IgnoreCase))
    {
        HandleTerminalPrediction(Body, Callbacks);
        return;
    }
    if (Status.Equals(TEXT("failed"), ESearchCase::IgnoreCase) || Status.Equals(TEXT("canceled"), ESearchCase::IgnoreCase))
    {
        FString Err;
        Json->TryGetStringField(TEXT("error"), Err);
        if (Callbacks.OnFailure) Callbacks.OnFailure(FString::Printf(TEXT("Replicate prediction %s: %s"), *Status, *Err.Left(512)));
        return;
    }

    FString GetUrl;
    NanoBanana::Json::TryGetStringPath(Json, TEXT("urls.get"), GetUrl);
    if (GetUrl.IsEmpty())
    {
        FString Id;
        Json->TryGetStringField(TEXT("id"), Id);
        if (Id.IsEmpty())
        {
            if (Callbacks.OnFailure) Callbacks.OnFailure(TEXT("Replicate: response has neither urls.get nor id."));
            return;
        }
        GetUrl = FString::Printf(TEXT("%s/predictions/%s"), *ReplicateApiBase(UNanoBananaSettings::Get().Replicate.BaseUrlOverride), *Id);
    }

    PollPrediction(GetUrl, ApiKey, Callbacks);
}

void FReplicateProvider::PollPrediction(const FString& GetUrl, const FString& ApiKey, const FProviderCallbacks& Callbacks)
{
    using namespace NanoBanana::Http;
    const UNanoBananaSettings& S = UNanoBananaSettings::Get();

    TSharedPtr<FPollLoop, ESPMode::ThreadSafe> Loop = MakeShared<FPollLoop, ESPMode::ThreadSafe>();
    Poll = Loop;
    Loop->MaxTotalSeconds = (float)FMath::Max(10, S.MaxPollSeconds);
    Loop->RequestFactory = [GetUrl, ApiKey]()
    {
        TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Q = FHttpModule::Get().CreateRequest();
        Q->SetURL(GetUrl);
        Q->SetVerb(TEXT("GET"));
        Q->SetHeader(TEXT("Authorization"), FString::Printf(TEXT("Bearer %s"), *ApiKey));
        Q->SetTimeout(ReplicateRequestTimeout());
        return Q;
    };
    Loop->DecideFn = [](int32 Code, const FString& Body, FString& OutErr) -> EPollDecision
    {
        if (Code < 200 || Code >= 300)
        {
            OutErr = FString::Printf(TEXT("Replicate poll HTTP %d: %s"), Code, *ReplicateErrorDetail(Body));
            return EPollDecision::Failed;
        }
        const TSharedPtr<FJsonObject> J = NanoBanana::Json::Parse(Body);
        FString St;
        if (J.IsValid() && J->TryGetStringField(TEXT("status"), St))
        {
            if (St.Equals(TEXT("succeeded"), ESearchCase::IgnoreCase)) return EPollDecision::Succeeded;
            if (St.Equals(TEXT("failed"), ESearchCase::IgnoreCase) || St.Equals(TEXT("canceled"), ESearchCase::IgnoreCase))
            {
                FString Err;
                J->TryGetStringField(TEXT("error"), Err);
                OutErr = FString::Printf(TEXT("Replicate prediction %s: %s"), *St, *Err.Left(512));
                return EPollDecision::Failed;
            }
        }
        return EPollDecision::Continue;
    };
    Loop->OnProgress = [Callbacks](float F)
    {
        if (Callbacks.OnProgress) Callbacks.OnProgress(0.3f + 0.5f * F, TEXT("Replicate: waiting"));
    };
    Loop->OnFailed = [Callbacks](const FString& E)
    {
        if (Callbacks.OnFailure) Callbacks.OnFailure(E);
    };
    TWeakPtr<FReplicateProvider, ESPMode::ThreadSafe> WeakThis = StaticCastSharedRef<FReplicateProvider>(AsShared());
    Loop->OnSucceeded = [WeakThis, Callbacks](const FString& Body)
    {
        TSharedPtr<FReplicateProvider, ESPMode::ThreadSafe> P = WeakThis.Pin();
        if (!P.IsValid() || P->bCanceled) return;
        P->HandleTerminalPrediction(Body, Callbacks);
    };
    Loop->Start();
}

void FReplicateProvider::HandleTerminalPrediction(const FString& Body, const FProviderCallbacks& Callbacks)
{
    TArray<FString> Urls;
    if (!ParseOutputUrls(Body, Urls))
    {
        if (Callbacks.OnFailure) Callbacks.OnFailure(FString::Printf(TEXT("Replicate: prediction had no output URLs. Body: %s"), *Body.Left(512)));
        return;
    }

    if (Callbacks.OnProgress) Callbacks.OnProgress(0.85f, TEXT("Replicate downloading images"));
    using namespace NanoBanana::Http;
    Downloads = MakeShared<FImageDownloadBatch, ESPMode::ThreadSafe>();
    TWeakPtr<FReplicateProvider, ESPMode::ThreadSafe> WeakThis = StaticCastSharedRef<FReplicateProvider>(AsShared());
    Downloads->OnSucceeded = [WeakThis, Callbacks, Body](TArray<TArray<uint8>> Images)
    {
        TSharedPtr<FReplicateProvider, ESPMode::ThreadSafe> P = WeakThis.Pin();
        if (!P.IsValid() || P->bCanceled) return;
        if (Callbacks.OnSuccess) Callbacks.OnSuccess(MoveTemp(Images), Body);
    };
    Downloads->OnFailed = [WeakThis, Callbacks](const FString& Err)
    {
        TSharedPtr<FReplicateProvider, ESPMode::ThreadSafe> P = WeakThis.Pin();
        if (!P.IsValid() || P->bCanceled) return;
        if (Callbacks.OnFailure) Callbacks.OnFailure(Err);
    };
    Downloads->Start(Urls, ReplicateRequestTimeout(), TEXT("Replicate"));
}

void FReplicateProvider::Cancel()
{
    bCanceled = true;
    if (InFlight.IsValid()) { InFlight->CancelRequest(); InFlight.Reset(); }
    if (Poll.IsValid()) { Poll->Cancel(); Poll.Reset(); }
    if (Downloads.IsValid()) { Downloads->Cancel(); Downloads.Reset(); }
}
