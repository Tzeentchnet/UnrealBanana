// Internal interface for vendor-specific image generation backends.
// Not exposed to Blueprint; the public Blueprint surface is UNanoBananaBridgeAsyncAction.
#pragma once

#include "CoreMinimal.h"
#include "Templates/SharedPointer.h"
#include "Templates/Function.h"
#include "NanoBananaTypes.h"

struct FNanoBananaModelInfo;

/** Callbacks fired by a provider over the lifetime of a single Submit() call. */
struct FProviderCallbacks
{
    /** Percent in [0, 1], plus a human-readable stage label. */
    TFunction<void(float /*Percent*/, const FString& /*Stage*/)> OnProgress;

    /** One or more encoded image buffers (PNG/JPEG/WebP as returned by the vendor).
     *  RawResponse is the response body (or a summary) for debug capture. */
    TFunction<void(TArray<TArray<uint8>> /*Images*/, const FString& /*RawResponse*/)> OnSuccess;

    TFunction<void(const FString& /*Error*/)> OnFailure;

    /** Optional: invoked once with the serialized request body, before HTTP send (for debug dump). */
    TFunction<void(const FString& /*RequestJson*/)> OnRequestBuilt;
};

/** Everything a provider needs for one vendor call. Built and validated by the async action. */
struct FProviderRequest
{
    /** Request with Vendor / Model resolved (never Auto / Default) and already validated. */
    FNanoBananaRequest Request;

    /** Registry row for Request.Model; null for Custom. Points into static registry storage. */
    const FNanoBananaModelInfo* ModelInfo = nullptr;

    /** Vendor model id / slug (FAL: the edit slug when there are references). */
    FString ModelId;

    /** Encoded reference images (shared across fan-out calls). Never null. */
    TSharedRef<const TArray<TArray<uint8>>, ESPMode::ThreadSafe> References = MakeShared<TArray<TArray<uint8>>, ESPMode::ThreadSafe>();

    /** Images to produce in this call (<= FNanoBananaModelRegistry::GetMaxOutputsPerCall). */
    int32 NumImages = 1;

    FString ApiKey;
};

/**
 * Vendor-agnostic image generation provider.
 * Lifetime is managed via TSharedPtr held by the async action. Each instance handles
 * exactly one Submit() call; create a fresh provider per call.
 */
class IImageGenProvider : public TSharedFromThis<IImageGenProvider, ESPMode::ThreadSafe>
{
public:
    virtual ~IImageGenProvider() = default;

    /** Begin processing. Must invoke exactly one of OnSuccess/OnFailure unless canceled. */
    virtual void Submit(const FProviderRequest& Request, const FProviderCallbacks& Callbacks) = 0;

    /** Cancel every in-flight HTTP request, poll loop and download. No callback fires afterwards. */
    virtual void Cancel() = 0;
};
