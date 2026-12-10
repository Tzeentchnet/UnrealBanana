// Provider: Gemini Interactions API (generativelanguage.googleapis.com).
// Endpoint: POST {base}/interactions, key in the x-goog-api-key header, schema
// pinned with the Api-Revision header. Used for models whose registry row says
// ENanoBananaGoogleApi::Interactions (Nano Banana 3, 2.1). Responses normally
// arrive complete; an "in_progress" interaction is polled with
// GET {base}/interactions/{id}. One image per call; the async action fans out.
#pragma once

#include "CoreMinimal.h"
#include "../IImageGenProvider.h"
#include "Interfaces/IHttpRequest.h"

namespace NanoBanana::Http { class FPollLoop; }

class FGoogleInteractionsProvider : public IImageGenProvider
{
public:
    /** Schema revision the request builder and parser are written against. */
    static const TCHAR* ApiRevision;

    virtual void Submit(const FProviderRequest& Request, const FProviderCallbacks& Callbacks) override;
    virtual void Cancel() override;

    // ---- Static helpers (testable without HTTP or settings) ----

    /** What a response body says about one interaction. */
    struct FInteractionResult
    {
        FString Id;
        /** in_progress, completed, failed, cancelled, incomplete, requires_action, ... Empty if absent. */
        FString Status;
        /** Decoded raster images from model_output steps. Thought-step drafts and SVG are skipped. */
        TArray<TArray<uint8>> Images;
        /** Text the model returned in model_output steps. */
        FString Text;
        /** error.message and errors[].message, joined. */
        FString Error;
    };

    enum class EOutcome : uint8
    {
        Pending,
        Succeeded,
        Failed,
    };

    /** {base}/interactions. The key is never put in the URL. */
    static FString BuildCreateUrl(const FString& BaseUrlOverride);

    /** {base}/interactions/{id}, for polling. */
    static FString BuildGetUrl(const FString& BaseUrlOverride, const FString& InteractionId);

    /** Build the JSON body. ModelInfo may be null (Custom model). */
    static FString BuildRequestJson(const FNanoBananaRequest& Request, const FNanoBananaModelInfo* ModelInfo,
        const FString& ModelId, const TArray<TArray<uint8>>& EncodedReferences);

    /** Parse an interaction body. Returns false for invalid JSON. */
    static bool ParseInteraction(const FString& Body, FInteractionResult& Out);

    /** Whether a parsed interaction is finished, and how. */
    static EOutcome Classify(const FInteractionResult& Result);

    /** User-facing reason a finished interaction produced no image. */
    static FString DescribeFailure(const FInteractionResult& Result, const FString& Body);

private:
    static TSharedRef<IHttpRequest, ESPMode::ThreadSafe> MakeHttpRequest(const FString& Url, const FString& Verb, const FString& ApiKey);
    void StartPolling(const FString& InteractionId, const FString& ApiKey, const FProviderCallbacks& Callbacks);
    static void Finish(const FString& Body, const FProviderCallbacks& Callbacks);

    FString BaseUrl;
    TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> InFlight;
    TSharedPtr<NanoBanana::Http::FPollLoop, ESPMode::ThreadSafe> Poll;
    bool bCanceled = false;
};
