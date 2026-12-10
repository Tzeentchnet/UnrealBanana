#include "FalAiProvider.h"
#include "Http/Base64Image.h"
#include "Http/ImageDownloader.h"
#include "Http/JsonResponseScanner.h"
#include "Http/PollLoop.h"
#include "NanoBananaModelRegistry.h"
#include "NanoBananaSettings.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "Dom/JsonObject.h"

namespace
{
    FString FalTrimSlash(FString S)
    {
        S.TrimStartAndEndInline();
        while (S.EndsWith(TEXT("/"))) S.LeftChopInline(1);
        return S;
    }

    FString FalQueueBase(const FString& Override)
    {
        return Override.TrimStartAndEnd().IsEmpty() ? TEXT("https://queue.fal.run") : FalTrimSlash(Override);
    }

    // FAL queue status/result paths use the app id ("owner/app"), not sub-paths like "/edit".
    FString FalAppIdFromSlug(const FString& Slug)
    {
        TArray<FString> Segs;
        Slug.ParseIntoArray(Segs, TEXT("/"));
        return Segs.Num() >= 2 ? Segs[0] + TEXT("/") + Segs[1] : Slug;
    }

    float FalRequestTimeout()
    {
        return (float)FMath::Max(5, UNanoBananaSettings::Get().RequestTimeoutSeconds);
    }

    FString FalErrorDetail(const FString& Body)
    {
        FString Detail;
        const TSharedPtr<FJsonObject> J = NanoBanana::Json::Parse(Body);
        if (J.IsValid() && !J->TryGetStringField(TEXT("detail"), Detail))
        {
            NanoBanana::Json::TryGetStringPath(J, TEXT("detail.0.msg"), Detail);
        }
        return Detail.IsEmpty() ? Body.Left(512) : Detail;
    }
}

FString FFalAiProvider::BuildSyncUrl(const FString& Override, const FString& Slug)
{
    const FString Base = Override.TrimStartAndEnd().IsEmpty() ? TEXT("https://fal.run") : FalTrimSlash(Override);
    return FString::Printf(TEXT("%s/%s"), *Base, *Slug);
}

FString FFalAiProvider::BuildQueueSubmitUrl(const FString& Override, const FString& Slug)
{
    return FString::Printf(TEXT("%s/%s"), *FalQueueBase(Override), *Slug);
}

FString FFalAiProvider::BuildQueueStatusUrl(const FString& Override, const FString& Slug, const FString& RequestId)
{
    return FString::Printf(TEXT("%s/%s/requests/%s/status"), *FalQueueBase(Override), *FalAppIdFromSlug(Slug), *RequestId);
}

FString FFalAiProvider::BuildQueueResultUrl(const FString& Override, const FString& Slug, const FString& RequestId)
{
    return FString::Printf(TEXT("%s/%s/requests/%s"), *FalQueueBase(Override), *FalAppIdFromSlug(Slug), *RequestId);
}

FString FFalAiProvider::BuildRequestJson(const FNanoBananaRequest& Request, const FNanoBananaModelInfo* ModelInfo,
    const TArray<TArray<uint8>>& EncodedReferences, int32 NumImages)
{
    TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();

    // No negative_prompt: FAL's Nano Banana schemas don't have one. It's folded into the prompt.
    Root->SetStringField(TEXT("prompt"), FNanoBananaTypeUtils::BuildEffectivePrompt(Request));
    Root->SetNumberField(TEXT("num_images"), FMath::Clamp(NumImages, 1, 4));
    Root->SetStringField(TEXT("output_format"),
        Request.OutputFormat == ENanoBananaOutputFormat::JPEG ? TEXT("jpeg") :
        Request.OutputFormat == ENanoBananaOutputFormat::WebP ? TEXT("webp") : TEXT("png"));

    if (Request.Aspect == ENanoBananaAspect::MatchInput)
    {
        Root->SetStringField(TEXT("aspect_ratio"), TEXT("auto"));
    }
    else if (Request.Aspect != ENanoBananaAspect::Auto)
    {
        Root->SetStringField(TEXT("aspect_ratio"), FNanoBananaTypeUtils::AspectToString(Request.Aspect));
    }

    const bool bAcceptsResolution = !ModelInfo || ModelInfo->bAcceptsResolutionParam;
    const FString Res = FNanoBananaTypeUtils::ResolutionToString(Request.Resolution);
    if (bAcceptsResolution && !Res.IsEmpty())
    {
        Root->SetStringField(TEXT("resolution"), Res);
    }

    const FString Thinking = FNanoBananaTypeUtils::ThinkingLevelToString(Request.ThinkingLevel);
    if (!Thinking.IsEmpty())
    {
        Root->SetStringField(TEXT("thinking_level"), Thinking);
    }

    if (Request.Seed != 0)
    {
        Root->SetNumberField(TEXT("seed"), Request.Seed);
    }

    // Only edit endpoints take image_urls; the registry routes requests with references there.
    if (EncodedReferences.Num() > 0)
    {
        TArray<TSharedPtr<FJsonValue>> Urls;
        for (const TArray<uint8>& Img : EncodedReferences)
        {
            if (Img.Num() == 0) continue;
            Urls.Add(MakeShared<FJsonValueString>(
                NanoBanana::Image::BytesToDataUri(Img, NanoBanana::Image::SniffImageMimeType(Img))));
        }
        Root->SetArrayField(TEXT("image_urls"), Urls);
    }

    return NanoBanana::Json::Serialize(Root);
}

bool FFalAiProvider::ParseResultImageUrls(const FString& Body, TArray<FString>& OutUrls)
{
    OutUrls.Reset();
    const TSharedPtr<FJsonObject> Json = NanoBanana::Json::Parse(Body);
    if (!Json.IsValid()) return false;

    auto ReadImages = [&OutUrls](const TSharedPtr<FJsonObject>& Obj)
    {
        const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
        if (Obj.IsValid() && Obj->TryGetArrayField(TEXT("images"), Arr) && Arr)
        {
            for (const TSharedPtr<FJsonValue>& V : *Arr)
            {
                FString Url;
                if (V.IsValid() && V->Type == EJson::Object && V->AsObject()->TryGetStringField(TEXT("url"), Url) && !Url.IsEmpty())
                {
                    OutUrls.Add(Url);
                }
            }
        }
    };

    ReadImages(Json);
    if (OutUrls.Num() == 0)
    {
        const TSharedPtr<FJsonObject>* Data = nullptr;
        if (Json->TryGetObjectField(TEXT("data"), Data))
        {
            ReadImages(*Data);
        }
    }
    return OutUrls.Num() > 0;
}

void FFalAiProvider::Submit(const FProviderRequest& PR, const FProviderCallbacks& Callbacks)
{
    const UNanoBananaSettings& S = UNanoBananaSettings::Get();
    const FString Body = BuildRequestJson(PR.Request, PR.ModelInfo, *PR.References, PR.NumImages);

    if (Callbacks.OnRequestBuilt) Callbacks.OnRequestBuilt(Body);

    if (S.Fal.bAlwaysUseQueue)
    {
        SubmitQueue(PR.ModelId, Body, PR.ApiKey, Callbacks);
    }
    else
    {
        SubmitSync(PR.ModelId, Body, PR.ApiKey, Callbacks);
    }
}

void FFalAiProvider::SubmitSync(const FString& Slug, const FString& Body, const FString& ApiKey, const FProviderCallbacks& Callbacks)
{
    if (Callbacks.OnProgress) Callbacks.OnProgress(0.2f, FString::Printf(TEXT("FAL %s"), *Slug));
    const UNanoBananaSettings& S = UNanoBananaSettings::Get();

    TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
    InFlight = Req;
    Req->SetURL(BuildSyncUrl(S.Fal.SyncBaseUrlOverride, Slug));
    Req->SetVerb(TEXT("POST"));
    Req->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
    Req->SetHeader(TEXT("Authorization"), FString::Printf(TEXT("Key %s"), *ApiKey));
    Req->SetTimeout(FalRequestTimeout());
    Req->SetContentAsString(Body);

    TWeakPtr<FFalAiProvider, ESPMode::ThreadSafe> WeakThis = StaticCastSharedRef<FFalAiProvider>(AsShared());
    Req->OnProcessRequestComplete().BindLambda(
        [WeakThis, Callbacks, Slug, Body, ApiKey](FHttpRequestPtr ReqPtr, FHttpResponsePtr Resp, bool bSucceeded)
        {
            TSharedPtr<FFalAiProvider, ESPMode::ThreadSafe> Pinned = WeakThis.Pin();
            if (!Pinned.IsValid() || Pinned->bCanceled) return;
            Pinned->InFlight.Reset();

            if (bSucceeded && Resp.IsValid())
            {
                const int32 Code = Resp->GetResponseCode();
                const FString RespStr = Resp->GetContentAsString();
                if (Code >= 200 && Code < 300)
                {
                    Pinned->HandleResultPayload(RespStr, Callbacks);
                    return;
                }
                if (Code < 500)
                {
                    if (Callbacks.OnFailure) Callbacks.OnFailure(FString::Printf(TEXT("FAL HTTP %d (%s): %s"), Code, *Slug, *FalErrorDetail(RespStr)));
                    return;
                }
                // 5xx: FAL didn't produce a result; the queue is a safe retry.
            }
            else
            {
                const EHttpFailureReason Reason = ReqPtr.IsValid() ? ReqPtr->GetFailureReason() : EHttpFailureReason::Other;
                if (Reason != EHttpFailureReason::ConnectionError)
                {
                    // Read timeout: the job may still be running (and billed). Don't submit it again.
                    if (Callbacks.OnFailure) Callbacks.OnFailure(FString::Printf(
                        TEXT("FAL sync request didn't finish within %d s. Raise RequestTimeoutSeconds or enable 'Always Use Queue' for slow models and high resolutions."),
                        UNanoBananaSettings::Get().RequestTimeoutSeconds));
                    return;
                }
            }

            if (Callbacks.OnProgress) Callbacks.OnProgress(0.25f, TEXT("FAL sync unavailable, using the queue"));
            Pinned->SubmitQueue(Slug, Body, ApiKey, Callbacks);
        });
    Req->ProcessRequest();
}

void FFalAiProvider::SubmitQueue(const FString& Slug, const FString& Body, const FString& ApiKey, const FProviderCallbacks& Callbacks)
{
    const UNanoBananaSettings& S = UNanoBananaSettings::Get();
    if (Callbacks.OnProgress) Callbacks.OnProgress(0.3f, TEXT("FAL queue submit"));

    TSharedRef<IHttpRequest, ESPMode::ThreadSafe> SubmitReq = FHttpModule::Get().CreateRequest();
    InFlight = SubmitReq;
    SubmitReq->SetURL(BuildQueueSubmitUrl(S.Fal.QueueBaseUrlOverride, Slug));
    SubmitReq->SetVerb(TEXT("POST"));
    SubmitReq->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
    SubmitReq->SetHeader(TEXT("Authorization"), FString::Printf(TEXT("Key %s"), *ApiKey));
    SubmitReq->SetTimeout(FalRequestTimeout());
    SubmitReq->SetContentAsString(Body);

    TWeakPtr<FFalAiProvider, ESPMode::ThreadSafe> WeakThis = StaticCastSharedRef<FFalAiProvider>(AsShared());
    SubmitReq->OnProcessRequestComplete().BindLambda(
        [WeakThis, Callbacks, Slug, ApiKey](FHttpRequestPtr, FHttpResponsePtr Resp, bool bSucceeded)
        {
            TSharedPtr<FFalAiProvider, ESPMode::ThreadSafe> Pinned = WeakThis.Pin();
            if (!Pinned.IsValid() || Pinned->bCanceled) return;
            Pinned->InFlight.Reset();
            if (!bSucceeded || !Resp.IsValid())
            {
                if (Callbacks.OnFailure) Callbacks.OnFailure(TEXT("FAL queue submit failed (network error or timeout)."));
                return;
            }
            const int32 Code = Resp->GetResponseCode();
            const FString RespStr = Resp->GetContentAsString();
            if (Code < 200 || Code >= 300)
            {
                if (Callbacks.OnFailure) Callbacks.OnFailure(FString::Printf(TEXT("FAL queue HTTP %d (%s): %s"), Code, *Slug, *FalErrorDetail(RespStr)));
                return;
            }

            const TSharedPtr<FJsonObject> Json = NanoBanana::Json::Parse(RespStr);
            FString RequestId, StatusUrl, ResultUrl;
            if (Json.IsValid())
            {
                Json->TryGetStringField(TEXT("request_id"), RequestId);
                Json->TryGetStringField(TEXT("status_url"), StatusUrl);
                Json->TryGetStringField(TEXT("response_url"), ResultUrl);
            }
            if (RequestId.IsEmpty() && (StatusUrl.IsEmpty() || ResultUrl.IsEmpty()))
            {
                if (Callbacks.OnFailure) Callbacks.OnFailure(TEXT("FAL queue: response has no request_id."));
                return;
            }
            const UNanoBananaSettings& S2 = UNanoBananaSettings::Get();
            if (StatusUrl.IsEmpty()) StatusUrl = BuildQueueStatusUrl(S2.Fal.QueueBaseUrlOverride, Slug, RequestId);
            if (ResultUrl.IsEmpty()) ResultUrl = BuildQueueResultUrl(S2.Fal.QueueBaseUrlOverride, Slug, RequestId);

            using namespace NanoBanana::Http;
            TSharedPtr<FPollLoop, ESPMode::ThreadSafe> Loop = MakeShared<FPollLoop, ESPMode::ThreadSafe>();
            Pinned->Poll = Loop;
            Loop->MaxTotalSeconds = (float)FMath::Max(10, S2.MaxPollSeconds);
            Loop->RequestFactory = [StatusUrl, ApiKey]()
            {
                TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Q = FHttpModule::Get().CreateRequest();
                Q->SetURL(StatusUrl);
                Q->SetVerb(TEXT("GET"));
                Q->SetHeader(TEXT("Authorization"), FString::Printf(TEXT("Key %s"), *ApiKey));
                Q->SetTimeout(FalRequestTimeout());
                return Q;
            };
            Loop->DecideFn = [](int32 HttpCode, const FString& StatusBody, FString& OutErr) -> EPollDecision
            {
                if (HttpCode < 200 || HttpCode >= 300)
                {
                    OutErr = FString::Printf(TEXT("FAL status HTTP %d: %s"), HttpCode, *StatusBody.Left(256));
                    return EPollDecision::Failed;
                }
                const TSharedPtr<FJsonObject> J = NanoBanana::Json::Parse(StatusBody);
                FString St;
                if (J.IsValid() && J->TryGetStringField(TEXT("status"), St))
                {
                    if (St.Equals(TEXT("COMPLETED"), ESearchCase::IgnoreCase))
                    {
                        FString Err;
                        if (J->TryGetStringField(TEXT("error"), Err) && !Err.IsEmpty())
                        {
                            OutErr = FString::Printf(TEXT("FAL job failed: %s"), *Err.Left(512));
                            return EPollDecision::Failed;
                        }
                        return EPollDecision::Succeeded;
                    }
                    if (St.Equals(TEXT("FAILED"), ESearchCase::IgnoreCase) || St.Equals(TEXT("ERROR"), ESearchCase::IgnoreCase))
                    {
                        OutErr = FString::Printf(TEXT("FAL job failed: %s"), *StatusBody.Left(512));
                        return EPollDecision::Failed;
                    }
                }
                return EPollDecision::Continue;
            };
            Loop->OnProgress = [Callbacks](float F)
            {
                if (Callbacks.OnProgress) Callbacks.OnProgress(0.3f + 0.5f * F, TEXT("FAL queue: waiting"));
            };
            Loop->OnFailed = [Callbacks](const FString& E)
            {
                if (Callbacks.OnFailure) Callbacks.OnFailure(E);
            };
            Loop->OnSucceeded = [WeakThis, Callbacks, ResultUrl, ApiKey](const FString& /*StatusBody*/)
            {
                if (TSharedPtr<FFalAiProvider, ESPMode::ThreadSafe> P = WeakThis.Pin())
                {
                    if (!P->bCanceled) P->FetchResult(ResultUrl, ApiKey, Callbacks);
                }
            };
            Loop->Start();
        });
    SubmitReq->ProcessRequest();
}

void FFalAiProvider::FetchResult(const FString& ResultUrl, const FString& ApiKey, const FProviderCallbacks& Callbacks)
{
    if (Callbacks.OnProgress) Callbacks.OnProgress(0.85f, TEXT("FAL fetching result"));
    TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Get = FHttpModule::Get().CreateRequest();
    InFlight = Get;
    Get->SetURL(ResultUrl);
    Get->SetVerb(TEXT("GET"));
    Get->SetHeader(TEXT("Authorization"), FString::Printf(TEXT("Key %s"), *ApiKey));
    Get->SetTimeout(FalRequestTimeout());
    TWeakPtr<FFalAiProvider, ESPMode::ThreadSafe> WeakThis = StaticCastSharedRef<FFalAiProvider>(AsShared());
    Get->OnProcessRequestComplete().BindLambda(
        [WeakThis, Callbacks](FHttpRequestPtr, FHttpResponsePtr Resp, bool bOK)
        {
            TSharedPtr<FFalAiProvider, ESPMode::ThreadSafe> P = WeakThis.Pin();
            if (!P.IsValid() || P->bCanceled) return;
            P->InFlight.Reset();
            if (!bOK || !Resp.IsValid())
            {
                if (Callbacks.OnFailure) Callbacks.OnFailure(TEXT("FAL result fetch failed (network error or timeout)."));
                return;
            }
            const int32 Code = Resp->GetResponseCode();
            if (Code < 200 || Code >= 300)
            {
                if (Callbacks.OnFailure) Callbacks.OnFailure(FString::Printf(TEXT("FAL result HTTP %d: %s"), Code, *FalErrorDetail(Resp->GetContentAsString())));
                return;
            }
            P->HandleResultPayload(Resp->GetContentAsString(), Callbacks);
        });
    Get->ProcessRequest();
}

void FFalAiProvider::HandleResultPayload(const FString& Body, const FProviderCallbacks& Callbacks)
{
    TArray<FString> Urls;
    if (!ParseResultImageUrls(Body, Urls))
    {
        if (Callbacks.OnFailure) Callbacks.OnFailure(FString::Printf(TEXT("FAL: result had no image URLs. Body: %s"), *Body.Left(512)));
        return;
    }

    if (Callbacks.OnProgress) Callbacks.OnProgress(0.9f, TEXT("FAL downloading images"));
    using namespace NanoBanana::Http;
    Downloads = MakeShared<FImageDownloadBatch, ESPMode::ThreadSafe>();
    TWeakPtr<FFalAiProvider, ESPMode::ThreadSafe> WeakThis = StaticCastSharedRef<FFalAiProvider>(AsShared());
    Downloads->OnSucceeded = [WeakThis, Callbacks, Body](TArray<TArray<uint8>> Images)
    {
        TSharedPtr<FFalAiProvider, ESPMode::ThreadSafe> P = WeakThis.Pin();
        if (!P.IsValid() || P->bCanceled) return;
        if (Callbacks.OnSuccess) Callbacks.OnSuccess(MoveTemp(Images), Body);
    };
    Downloads->OnFailed = [WeakThis, Callbacks](const FString& Err)
    {
        TSharedPtr<FFalAiProvider, ESPMode::ThreadSafe> P = WeakThis.Pin();
        if (!P.IsValid() || P->bCanceled) return;
        if (Callbacks.OnFailure) Callbacks.OnFailure(Err);
    };
    Downloads->Start(Urls, FalRequestTimeout(), TEXT("FAL"));
}

void FFalAiProvider::Cancel()
{
    bCanceled = true;
    if (InFlight.IsValid()) { InFlight->CancelRequest(); InFlight.Reset(); }
    if (Poll.IsValid()) { Poll->Cancel(); Poll.Reset(); }
    if (Downloads.IsValid()) { Downloads->Cancel(); Downloads.Reset(); }
}
