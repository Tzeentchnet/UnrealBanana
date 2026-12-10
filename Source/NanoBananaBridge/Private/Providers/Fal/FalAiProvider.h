// Provider: FAL.ai
// Text-to-image and edit are separate endpoints; the slug is chosen by the registry
// (edit slug whenever there are reference images). Tries sync POST https://fal.run/{slug}
// first and falls back to queue.fal.run/{slug} only when the sync call never reached
// FAL (connection error) or FAL returned 5xx, so one job is never billed twice.
#pragma once

#include "CoreMinimal.h"
#include "../IImageGenProvider.h"
#include "Interfaces/IHttpRequest.h"

namespace NanoBanana::Http { class FPollLoop; class FImageDownloadBatch; }

class FFalAiProvider : public IImageGenProvider
{
public:
    virtual void Submit(const FProviderRequest& Request, const FProviderCallbacks& Callbacks) override;
    virtual void Cancel() override;

    // ---- Static helpers (testable without HTTP or settings) ----

    static FString BuildSyncUrl(const FString& SyncBaseUrlOverride, const FString& Slug);
    static FString BuildQueueSubmitUrl(const FString& QueueBaseUrlOverride, const FString& Slug);
    /** Fallbacks used only if the queue submit response lacks status_url / response_url. */
    static FString BuildQueueStatusUrl(const FString& QueueBaseUrlOverride, const FString& Slug, const FString& RequestId);
    static FString BuildQueueResultUrl(const FString& QueueBaseUrlOverride, const FString& Slug, const FString& RequestId);

    /** Build the JSON body. ModelInfo may be null (Custom model). */
    static FString BuildRequestJson(const FNanoBananaRequest& Request, const FNanoBananaModelInfo* ModelInfo,
        const TArray<TArray<uint8>>& EncodedReferences, int32 NumImages);

    /** Extract image URLs from a FAL result payload (images[].url, or data.images[].url). */
    static bool ParseResultImageUrls(const FString& Body, TArray<FString>& OutUrls);

private:
    void SubmitSync(const FString& Slug, const FString& Body, const FString& ApiKey, const FProviderCallbacks& Callbacks);
    void SubmitQueue(const FString& Slug, const FString& Body, const FString& ApiKey, const FProviderCallbacks& Callbacks);
    void FetchResult(const FString& ResultUrl, const FString& ApiKey, const FProviderCallbacks& Callbacks);
    void HandleResultPayload(const FString& Body, const FProviderCallbacks& Callbacks);

    TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> InFlight;
    TSharedPtr<NanoBanana::Http::FPollLoop, ESPMode::ThreadSafe> Poll;
    TSharedPtr<NanoBanana::Http::FImageDownloadBatch, ESPMode::ThreadSafe> Downloads;
    bool bCanceled = false;
};
