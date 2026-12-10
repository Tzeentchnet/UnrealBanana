// Viewport capture utilities: screenshot the game viewport, read render targets to PNG.
#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/Texture2D.h"
#include "Templates/Function.h"
#include "ViewportCaptureLibrary.generated.h"

USTRUCT(BlueprintType)
struct VIEWPORTCAPTURE_API FViewportCaptureResult
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="Viewport Capture")
    TObjectPtr<UTexture2D> Texture = nullptr;

    UPROPERTY(BlueprintReadOnly, Category="Viewport Capture")
    TArray<uint8> PngBytes;

    UPROPERTY(BlueprintReadOnly, Category="Viewport Capture")
    int32 Width = 0;

    UPROPERTY(BlueprintReadOnly, Category="Viewport Capture")
    int32 Height = 0;
};

DECLARE_DYNAMIC_DELEGATE_TwoParams(FOnViewportCaptured, const FViewportCaptureResult&, Result, const FString&, SavedPath);

/** Native completion callback. Result.PngBytes is empty on failure (no viewport, or timeout). */
using FOnViewportCapturedNative = TFunction<void(const FViewportCaptureResult& /*Result*/, const FString& /*SavedPath*/)>;

UCLASS()
class VIEWPORTCAPTURE_API UViewportCaptureLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    /**
     * Capture the game viewport of the world context asynchronously using the engine
     * screenshot pipeline. Fires OnCaptured exactly once; with an empty result if there is
     * no game viewport or no frame was captured within a few seconds.
     */
    UFUNCTION(BlueprintCallable, Category = "Viewport Capture", meta=(WorldContext="WorldContextObject"))
    static void CaptureCurrentViewportToPNG(UObject* WorldContextObject, bool bShowUI, const FString& OptionalOutputPath, FOnViewportCaptured OnCaptured);

    /** C++ version of CaptureCurrentViewportToPNG. */
    static void CaptureViewportNative(UObject* WorldContextObject, bool bShowUI, const FString& OptionalOutputPath,
        FOnViewportCapturedNative OnCaptured, float TimeoutSeconds = 5.0f);

    // Read a render target and compress to PNG bytes.
    UFUNCTION(BlueprintCallable, Category = "Viewport Capture")
    static bool RenderTargetToPNG(UTextureRenderTarget2D* RenderTarget, TArray<uint8>& OutPNG, int32& OutWidth, int32& OutHeight, bool bSRGB = true);

    // Save PNG bytes to disk at path. Returns final absolute path (empty on failure).
    UFUNCTION(BlueprintCallable, Category = "Viewport Capture")
    static FString SavePNGToDisk(const TArray<uint8>& PNG, const FString& AbsolutePath);

private:
    static void CompressColorsToPNG(const TArray<FColor>& Colors, const FIntPoint& Size, TArray<uint8>& OutPNG);
};
