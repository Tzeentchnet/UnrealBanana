// Provider: Google Generative Language API (generativelanguage.googleapis.com)
// Endpoint: POST {base}/models/{modelId}:generateContent, key in the x-goog-api-key header.
// Image inputs/outputs are base64 inlineData parts. One image per call; the async
// action fans out for NumImages > 1.
#pragma once

#include "CoreMinimal.h"
#include "../IImageGenProvider.h"
#include "Interfaces/IHttpRequest.h"

class FGoogleGeminiProvider : public IImageGenProvider
{
public:
    virtual void Submit(const FProviderRequest& Request, const FProviderCallbacks& Callbacks) override;
    virtual void Cancel() override;

    // ---- Static helpers (testable without HTTP or settings) ----

    /** Base URL without a trailing slash: the override, or https://generativelanguage.googleapis.com/v1beta. */
    static FString ResolveBaseUrl(const FString& BaseUrlOverride);

    /** {base}/models/{modelId}:generateContent. The key is never put in the URL. */
    static FString BuildEndpointUrl(const FString& BaseUrlOverride, const FString& ModelId);

    /** Build the JSON body. ModelInfo may be null (Custom model). */
    static FString BuildRequestJson(const FNanoBananaRequest& Request, const FNanoBananaModelInfo* ModelInfo,
        const TArray<TArray<uint8>>& EncodedReferences);

    /** Explain a 2xx response that carried no image (safety block, finish reason, text-only answer). */
    static FString DescribeNoImageResponse(const FString& Body);

private:
    TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> InFlight;
    bool bCanceled = false;
};
