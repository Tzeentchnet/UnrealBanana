// Async action: vendor-agnostic image generation, optionally seeded with a viewport capture.
#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintAsyncActionBase.h"
#include "Engine/Texture2D.h"
#include "Templates/SharedPointer.h"
#include "NanoBananaTypes.h"
#include "NanoBananaBridgeAsyncAction.generated.h"

class IImageGenProvider;
struct FViewportCaptureResult;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FNanoBananaProgress, float, Percent, const FString&, Stage);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FNanoBananaCompleted, const TArray<FNanoBananaImageResult>&, Results, const FString&, CompositePath);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FNanoBananaFailed, const FString&, Error);

// Native (lambda-bindable) mirrors of the Blueprint delegates, for C++ and Slate callers.
DECLARE_MULTICAST_DELEGATE_TwoParams(FNanoBananaProgressNative, float /*Percent*/, const FString& /*Stage*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FNanoBananaCompletedNative, const TArray<FNanoBananaImageResult>& /*Results*/, const FString& /*CompositePath*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FNanoBananaFailedNative, const FString& /*Error*/);

/**
 * Vendor-agnostic image generation async action. Supports Google Gemini, FAL.ai and
 * Replicate via the Vendor field on FNanoBananaRequest. The request is resolved
 * (Auto vendor, Default model) and validated against the model registry before any
 * HTTP call. NumImages larger than one vendor call allows is fanned out in parallel.
 *
 * C++ usage: create with GenerateImage / CaptureViewportAndGenerate, bind the *Native
 * delegates, then call Activate(). The action keeps itself alive until it finishes,
 * also outside a game instance (editor tools).
 */
UCLASS()
class NANOBANANABRIDGE_API UNanoBananaBridgeAsyncAction : public UBlueprintAsyncActionBase
{
    GENERATED_BODY()
public:
    UPROPERTY(BlueprintAssignable)
    FNanoBananaProgress OnProgress;

    UPROPERTY(BlueprintAssignable)
    FNanoBananaCompleted OnCompleted;

    UPROPERTY(BlueprintAssignable)
    FNanoBananaFailed OnFailed;

    FNanoBananaProgressNative OnProgressNative;
    FNanoBananaCompletedNative OnCompletedNative;
    FNanoBananaFailedNative OnFailedNative;

    /**
     * Generate one or more images from an FNanoBananaRequest.
     * @param Request            Vendor + model + prompt + reference images, etc. Auto / Default use Project Settings.
     * @param bAlsoSaveComposite If true and there is at least one reference image, also save a side-by-side PNG.
     */
    UFUNCTION(BlueprintCallable, meta=(BlueprintInternalUseOnly="true", WorldContext="WorldContextObject"), Category="Nano Banana")
    static UNanoBananaBridgeAsyncAction* GenerateImage(UObject* WorldContextObject, const FNanoBananaRequest& Request, bool bAlsoSaveComposite = true);

    /**
     * Capture the current game viewport, attach it as the first reference image, and
     * submit using the project's defaults (Auto vendor / Default model unless overridden).
     */
    UFUNCTION(BlueprintCallable, meta=(BlueprintInternalUseOnly="true", WorldContext="WorldContextObject"), Category="Nano Banana")
    static UNanoBananaBridgeAsyncAction* CaptureViewportAndGenerate(
        UObject* WorldContextObject,
        const FString& Prompt,
        ENanoBananaVendor Vendor = ENanoBananaVendor::Auto,
        ENanoBananaModel Model = ENanoBananaModel::Default,
        bool bShowUI = true,
        bool bAlsoSaveComposite = true);

    /** Cancel an in-flight request. Broadcasts OnFailed("Canceled") and tears down. */
    UFUNCTION(BlueprintCallable, Category="Nano Banana")
    void Cancel();

    /** True between Activate() and completion / failure / cancel. */
    UFUNCTION(BlueprintPure, Category="Nano Banana")
    bool IsRunning() const { return bActivated && !bFinished; }

    // Overrides for save paths. Leave empty to auto-name under settings OutputDirectory.
    UPROPERTY()
    FString InputSavePath;

    UPROPERTY()
    FString CompositeSavePath;

    virtual void Activate() override;
    virtual void SetReadyToDestroy() override;

protected:
    virtual void BeginDestroy() override;

private:
    enum class EMode : uint8 { Direct, CaptureFirst };

    UPROPERTY()
    TObjectPtr<UObject> WorldContextObject;

    FNanoBananaRequest Request;
    EMode Mode = EMode::Direct;
    bool bShowUI = true;
    bool bAlsoSaveComposite = true;
    bool bActivated = false;
    bool bFinished = false;
    bool bRootedSelf = false;

    /** Unique per run: yyyyMMdd_HHmmss_mmm_<8 hex>. Shared by input, results and composite. */
    FString RunId;
    FString ApiKey;

    /** Encoded references (capture first, if any); also the composite's left image. */
    TSharedPtr<TArray<TArray<uint8>>, ESPMode::ThreadSafe> EncodedReferences;

    // Fan-out state: one provider per vendor call.
    TArray<TSharedPtr<IImageGenProvider, ESPMode::ThreadSafe>> Providers;
    TArray<TArray<TArray<uint8>>> BatchImages;
    TArray<float> BatchProgress;
    int32 PendingBatches = 0;
    FString LastRawResponse;

    void KeepAlive(UObject* InWorldContextObject);
    bool ResolveAndValidate(int32 ExtraReferences, FString& OutError);
    void HandleCaptured(const FViewportCaptureResult& Capture, const FString& SavedPath);
    void StartProviders();
    void HandleBatchProgress(int32 Batch, float Pct, const FString& Stage);
    void HandleBatchSuccess(int32 Batch, TArray<TArray<uint8>> Images, const FString& RawResponse);
    void HandleAllSucceeded();
    void Fail(const FString& Error);
    void CancelProviders();

    void BroadcastProgress(float Pct, const FString& Stage);
    FString OutputDir() const;
    void DumpDebug(const FString& Suffix, const FString& Body) const;
};
