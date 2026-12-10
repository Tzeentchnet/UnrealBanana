// Shared parallel downloader for vendor result URLs (FAL, Replicate). Every
// request is tracked so Cancel() aborts them, each has a timeout, and no auth
// header is ever sent to the CDN host. "data:" URIs are decoded inline.
#pragma once

#include "CoreMinimal.h"
#include "Templates/SharedPointer.h"
#include "Templates/Function.h"
#include "Interfaces/IHttpRequest.h"

namespace NanoBanana::Http
{
    class FImageDownloadBatch : public TSharedFromThis<FImageDownloadBatch, ESPMode::ThreadSafe>
    {
    public:
        /** Images in the same order as the URLs. */
        TFunction<void(TArray<TArray<uint8>> /*Images*/)> OnSucceeded;
        TFunction<void(const FString& /*Error*/)> OnFailed;

        /** VendorLabel prefixes error messages ("FAL", "Replicate"). Fires exactly one callback unless canceled. */
        void Start(const TArray<FString>& Urls, float TimeoutSeconds, const FString& VendorLabel);
        void Cancel();

    private:
        void Finish(int32 Index, TArray<uint8>&& Bytes);
        void FailOnce(const FString& Error);

        TArray<TSharedPtr<IHttpRequest, ESPMode::ThreadSafe>> Requests;
        TArray<TArray<uint8>> Results;
        int32 Pending = 0;
        bool bDone = false;
        FString Label;
    };
}
