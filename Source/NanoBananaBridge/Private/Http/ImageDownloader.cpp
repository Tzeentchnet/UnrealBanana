#include "ImageDownloader.h"
#include "Base64Image.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"

namespace NanoBanana::Http
{
    void FImageDownloadBatch::Start(const TArray<FString>& Urls, float TimeoutSeconds, const FString& VendorLabel)
    {
        Label = VendorLabel;
        bDone = false;
        Results.Reset();
        Results.SetNum(Urls.Num());
        Pending = Urls.Num();

        if (Urls.Num() == 0)
        {
            FailOnce(FString::Printf(TEXT("%s: no image URLs to download."), *Label));
            return;
        }

        TWeakPtr<FImageDownloadBatch, ESPMode::ThreadSafe> WeakThis = AsShared();
        for (int32 i = 0; i < Urls.Num() && !bDone; ++i)
        {
            const FString& Url = Urls[i];

            // FAL sync_mode and some proxies return data URIs instead of CDN links.
            TArray<uint8> Inline;
            if (NanoBanana::Image::DecodeDataUri(Url, Inline))
            {
                Finish(i, MoveTemp(Inline));
                continue;
            }

            TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Get = FHttpModule::Get().CreateRequest();
            Get->SetURL(Url);
            Get->SetVerb(TEXT("GET"));
            Get->SetTimeout(TimeoutSeconds);
            // Deliberately no Authorization header: result URLs are public CDN links.
            const int32 Index = i;
            Get->OnProcessRequestComplete().BindLambda(
                [WeakThis, Index](FHttpRequestPtr, FHttpResponsePtr Resp, bool bOK)
                {
                    TSharedPtr<FImageDownloadBatch, ESPMode::ThreadSafe> This = WeakThis.Pin();
                    if (!This.IsValid() || This->bDone) return;
                    if (!bOK || !Resp.IsValid())
                    {
                        This->FailOnce(FString::Printf(TEXT("%s: image download %d failed (network error or timeout)."), *This->Label, Index));
                        return;
                    }
                    const int32 Code = Resp->GetResponseCode();
                    if (Code < 200 || Code >= 300)
                    {
                        This->FailOnce(FString::Printf(TEXT("%s: image download %d failed (HTTP %d)."), *This->Label, Index, Code));
                        return;
                    }
                    This->Finish(Index, TArray<uint8>(Resp->GetContent()));
                });
            Requests.Add(Get);
            Get->ProcessRequest();
        }
    }

    void FImageDownloadBatch::Finish(int32 Index, TArray<uint8>&& Bytes)
    {
        if (bDone) return;
        if (Bytes.Num() == 0)
        {
            FailOnce(FString::Printf(TEXT("%s: image %d was empty."), *Label, Index));
            return;
        }
        Results[Index] = MoveTemp(Bytes);
        if (--Pending == 0)
        {
            bDone = true;
            Requests.Reset();
            if (OnSucceeded) OnSucceeded(MoveTemp(Results));
        }
    }

    void FImageDownloadBatch::FailOnce(const FString& Error)
    {
        if (bDone) return;
        bDone = true;
        for (const TSharedPtr<IHttpRequest, ESPMode::ThreadSafe>& R : Requests)
        {
            if (R.IsValid()) R->CancelRequest();
        }
        Requests.Reset();
        if (OnFailed) OnFailed(Error);
    }

    void FImageDownloadBatch::Cancel()
    {
        if (bDone) return;
        bDone = true;
        for (const TSharedPtr<IHttpRequest, ESPMode::ThreadSafe>& R : Requests)
        {
            if (R.IsValid()) R->CancelRequest();
        }
        Requests.Reset();
    }
}
