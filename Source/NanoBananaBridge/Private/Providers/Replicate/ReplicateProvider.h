// Provider: Replicate
// Official models: POST /v1/models/{owner}/{name}/predictions (no version needed).
// Pinned versions ("owner/name:hash" or a settings hash): POST /v1/predictions with "version".
// Sends "Prefer: wait" for a synchronous attempt; if the prediction isn't terminal,
// polls urls.get, then downloads the output URLs (without the API token).
#pragma once

#include "CoreMinimal.h"
#include "../IImageGenProvider.h"
#include "Interfaces/IHttpRequest.h"

namespace NanoBanana::Http { class FPollLoop; class FImageDownloadBatch; }

class FReplicateProvider : public IImageGenProvider
{
public:
    virtual void Submit(const FProviderRequest& Request, const FProviderCallbacks& Callbacks) override;
    virtual void Cancel() override;

    // ---- Static helpers (testable without HTTP or settings) ----

    /**
     * Endpoint for a model reference. "owner/name" -> {base}/models/owner/name/predictions.
     * "owner/name:hash" or a non-empty VersionOverride -> {base}/predictions, with OutVersion set.
     */
    static FString BuildPredictionUrl(const FString& BaseUrlOverride, const FString& ModelRef,
        const FString& VersionOverride, FString& OutVersion);

    /** Build the JSON body: { "version"? , "input": {...} }. Version empty = model endpoint. ModelInfo may be null. */
    static FString BuildRequestJson(const FNanoBananaRequest& Request, const FNanoBananaModelInfo* ModelInfo,
        const TArray<TArray<uint8>>& EncodedReferences, const FString& Version);

    /** Output URLs from a terminal prediction ("output" as string or array of strings). */
    static bool ParseOutputUrls(const FString& Body, TArray<FString>& OutUrls);

private:
    void HandleInitialResponse(const FString& Body, const FString& ApiKey, const FProviderCallbacks& Callbacks);
    void PollPrediction(const FString& GetUrl, const FString& ApiKey, const FProviderCallbacks& Callbacks);
    void HandleTerminalPrediction(const FString& Body, const FProviderCallbacks& Callbacks);

    TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> InFlight;
    TSharedPtr<NanoBanana::Http::FPollLoop, ESPMode::ThreadSafe> Poll;
    TSharedPtr<NanoBanana::Http::FImageDownloadBatch, ESPMode::ThreadSafe> Downloads;
    bool bCanceled = false;
};
