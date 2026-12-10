#include "ViewportCaptureLibrary.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "HAL/PlatformFileManager.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "TextureResource.h"
#include "UnrealClient.h"

namespace
{
    void EnsureDirectory(const FString& InDir)
    {
        IPlatformFile& PF = FPlatformFileManager::Get().GetPlatformFile();
        if (!PF.DirectoryExists(*InDir))
        {
            PF.CreateDirectoryTree(*InDir);
        }
    }

    /** One pending capture: the screenshot handler and its timeout, removed together. */
    struct FPendingCapture
    {
        FDelegateHandle ScreenshotHandle;
        FTSTicker::FDelegateHandle TimeoutHandle;
        FOnViewportCapturedNative OnCaptured;
        bool bDone = false;

        void Complete(const FViewportCaptureResult& Result, const FString& SavedPath)
        {
            if (bDone) return;
            bDone = true;
            UGameViewportClient::OnScreenshotCaptured().Remove(ScreenshotHandle);
            if (TimeoutHandle.IsValid())
            {
                FTSTicker::GetCoreTicker().RemoveTicker(TimeoutHandle);
                TimeoutHandle.Reset();
            }
            if (OnCaptured)
            {
                FOnViewportCapturedNative Cb = MoveTemp(OnCaptured);
                Cb(Result, SavedPath);
            }
        }
    };
}

void UViewportCaptureLibrary::CaptureCurrentViewportToPNG(UObject* WorldContextObject, bool bShowUI, const FString& OptionalOutputPath, FOnViewportCaptured OnCaptured)
{
    CaptureViewportNative(WorldContextObject, bShowUI, OptionalOutputPath,
        [OnCaptured](const FViewportCaptureResult& Result, const FString& SavedPath)
        {
            OnCaptured.ExecuteIfBound(Result, SavedPath);
        });
}

void UViewportCaptureLibrary::CaptureViewportNative(UObject* WorldContextObject, bool bShowUI, const FString& OptionalOutputPath,
    FOnViewportCapturedNative OnCaptured, float TimeoutSeconds)
{
    UWorld* World = (GEngine && WorldContextObject)
        ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull)
        : nullptr;
    UGameViewportClient* GVC = World ? World->GetGameViewport() : nullptr;
    if (!GVC && GEngine)
    {
        GVC = GEngine->GameViewport;
    }
    if (!GVC)
    {
        if (OnCaptured) OnCaptured(FViewportCaptureResult(), FString());
        return;
    }

    TSharedRef<FPendingCapture> Pending = MakeShared<FPendingCapture>();
    Pending->OnCaptured = MoveTemp(OnCaptured);

    // The screenshot delegate is global; the handler removes itself on the first
    // frame it sees, or on timeout, so it never lingers and hijacks later screenshots.
    Pending->ScreenshotHandle = UGameViewportClient::OnScreenshotCaptured().AddLambda(
        [Pending, OptionalOutputPath](int32 Width, int32 Height, const TArray<FColor>& Colors)
        {
            if (Pending->bDone) return;

            TArray<uint8> PNG;
            CompressColorsToPNG(Colors, FIntPoint(Width, Height), PNG);

            FString SavedPath;
            if (!OptionalOutputPath.IsEmpty() && PNG.Num() > 0)
            {
                SavedPath = SavePNGToDisk(PNG, OptionalOutputPath);
            }

            FViewportCaptureResult Result;
            Result.Texture = PNG.Num() > 0 ? FImageUtils::ImportBufferAsTexture2D(PNG) : nullptr;
            Result.PngBytes = MoveTemp(PNG);
            Result.Width = Width;
            Result.Height = Height;
            Pending->Complete(Result, SavedPath);
        });

    Pending->TimeoutHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
        [Pending](float) -> bool
        {
            Pending->TimeoutHandle.Reset(); // returning false removes the ticker
            Pending->Complete(FViewportCaptureResult(), FString());
            return false;
        }), FMath::Max(0.5f, TimeoutSeconds));

    FScreenshotRequest::RequestScreenshot(bShowUI);
}

bool UViewportCaptureLibrary::RenderTargetToPNG(UTextureRenderTarget2D* RenderTarget, TArray<uint8>& OutPNG, int32& OutWidth, int32& OutHeight, bool bSRGB)
{
    OutPNG.Reset();
    if (!RenderTarget)
    {
        return false;
    }

    FTextureRenderTargetResource* RTResource = RenderTarget->GameThread_GetRenderTargetResource();
    if (!RTResource)
    {
        return false;
    }

    TArray<FColor> Bitmap;
    FReadSurfaceDataFlags ReadPixelFlags(RCM_UNorm);
    ReadPixelFlags.SetLinearToGamma(bSRGB);
    if (!RTResource->ReadPixels(Bitmap, ReadPixelFlags))
    {
        return false;
    }

    OutWidth = RenderTarget->SizeX;
    OutHeight = RenderTarget->SizeY;
    if (Bitmap.Num() != OutWidth * OutHeight)
    {
        return false;
    }
    CompressColorsToPNG(Bitmap, FIntPoint(OutWidth, OutHeight), OutPNG);
    return OutPNG.Num() > 0;
}

FString UViewportCaptureLibrary::SavePNGToDisk(const TArray<uint8>& PNG, const FString& AbsolutePath)
{
    FString Path = AbsolutePath;
    if (Path.IsEmpty())
    {
        Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("NanoBanana") / TEXT("Viewport.png"));
    }
    EnsureDirectory(FPaths::GetPath(Path));
    return FFileHelper::SaveArrayToFile(PNG, *Path) ? Path : FString();
}

void UViewportCaptureLibrary::CompressColorsToPNG(const TArray<FColor>& Colors, const FIntPoint& Size, TArray<uint8>& OutPNG)
{
    OutPNG.Reset();
    if (Size.X <= 0 || Size.Y <= 0 || Colors.Num() != Size.X * Size.Y)
    {
        return;
    }
    TArray64<uint8> Png64;
    FImageUtils::PNGCompressImageArray(Size.X, Size.Y, TArrayView64<const FColor>(Colors.GetData(), Colors.Num()), Png64);
    OutPNG = TArray<uint8>(Png64.GetData(), (int32)Png64.Num());
}
