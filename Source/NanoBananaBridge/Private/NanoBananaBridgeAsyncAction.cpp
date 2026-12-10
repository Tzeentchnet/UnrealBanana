#include "NanoBananaBridgeAsyncAction.h"
#include "NanoBananaLog.h"
#include "NanoBananaModelRegistry.h"
#include "NanoBananaSettings.h"
#include "ViewportCaptureLibrary.h"
#include "ImageComposerLibrary.h"
#include "Http/Base64Image.h"
#include "Providers/IImageGenProvider.h"
#include "Providers/ProviderFactory.h"

#include "Async/Async.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/PlatformFileManager.h"
#include "ImageUtils.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"

namespace
{
    FString MakeRunId()
    {
        const FDateTime Now = FDateTime::Now();
        const FString Guid = FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(8).ToLower();
        return FString::Printf(TEXT("%s_%03d_%s"), *Now.ToString(TEXT("%Y%m%d_%H%M%S")), Now.GetMillisecond(), *Guid);
    }

    void EnsureDir(const FString& Dir)
    {
        IPlatformFile& PF = FPlatformFileManager::Get().GetPlatformFile();
        if (!PF.DirectoryExists(*Dir)) PF.CreateDirectoryTree(*Dir);
    }
}

// ---------------------------------------------------------------------------
// Factories & lifetime
// ---------------------------------------------------------------------------

UNanoBananaBridgeAsyncAction* UNanoBananaBridgeAsyncAction::GenerateImage(UObject* InWorldContextObject, const FNanoBananaRequest& InRequest, bool bInAlsoSaveComposite)
{
    UNanoBananaBridgeAsyncAction* Action = NewObject<UNanoBananaBridgeAsyncAction>();
    Action->WorldContextObject = InWorldContextObject;
    Action->Request = InRequest;
    Action->Mode = EMode::Direct;
    Action->bAlsoSaveComposite = bInAlsoSaveComposite;
    Action->KeepAlive(InWorldContextObject);
    return Action;
}

UNanoBananaBridgeAsyncAction* UNanoBananaBridgeAsyncAction::CaptureViewportAndGenerate(
    UObject* InWorldContextObject,
    const FString& InPrompt,
    ENanoBananaVendor InVendor,
    ENanoBananaModel InModel,
    bool bInShowUI,
    bool bInAlsoSaveComposite)
{
    UNanoBananaBridgeAsyncAction* Action = NewObject<UNanoBananaBridgeAsyncAction>();
    Action->WorldContextObject = InWorldContextObject;
    Action->Mode = EMode::CaptureFirst;
    Action->bShowUI = bInShowUI;
    Action->bAlsoSaveComposite = bInAlsoSaveComposite;

    const UNanoBananaSettings& S = UNanoBananaSettings::Get();
    Action->Request.Prompt = InPrompt;
    Action->Request.Vendor = InVendor;
    Action->Request.Model = InModel;
    Action->Request.Aspect = S.DefaultAspect;
    Action->Request.Resolution = S.DefaultResolution;
    Action->Request.OutputFormat = S.DefaultOutputFormat;
    Action->Request.NumImages = FMath::Clamp(S.DefaultNumImages, 1, 8);
    Action->Request.NegativePrompt = S.DefaultNegativePrompt;

    Action->KeepAlive(InWorldContextObject);
    return Action;
}

void UNanoBananaBridgeAsyncAction::KeepAlive(UObject* InWorldContextObject)
{
    // In a game (or PIE) the game instance references us. Editor tools have no game
    // instance, so root ourselves until SetReadyToDestroy.
    UWorld* World = (GEngine && InWorldContextObject)
        ? GEngine->GetWorldFromContextObject(InWorldContextObject, EGetWorldErrorMode::ReturnNull)
        : nullptr;
    if (World && World->GetGameInstance())
    {
        RegisterWithGameInstance(World->GetGameInstance());
    }
    else
    {
        AddToRoot();
        bRootedSelf = true;
    }
}

void UNanoBananaBridgeAsyncAction::SetReadyToDestroy()
{
    Super::SetReadyToDestroy();
    if (bRootedSelf)
    {
        bRootedSelf = false;
        RemoveFromRoot();
    }
}

void UNanoBananaBridgeAsyncAction::BeginDestroy()
{
    CancelProviders();
    Super::BeginDestroy();
}

void UNanoBananaBridgeAsyncAction::Cancel()
{
    if (bFinished) return;
    CancelProviders();
    Fail(TEXT("Canceled"));
}

void UNanoBananaBridgeAsyncAction::CancelProviders()
{
    for (const TSharedPtr<IImageGenProvider, ESPMode::ThreadSafe>& P : Providers)
    {
        if (P.IsValid()) P->Cancel();
    }
    Providers.Reset();
}

// ---------------------------------------------------------------------------
// Flow
// ---------------------------------------------------------------------------

bool UNanoBananaBridgeAsyncAction::ResolveAndValidate(int32 ExtraReferences, FString& OutError)
{
    const UNanoBananaSettings& S = UNanoBananaSettings::Get();

    Request.Model = FNanoBananaModelRegistry::ResolveModel(Request.Model, S.DefaultModel);
    Request.Vendor = FNanoBananaModelRegistry::ResolveVendor(Request.Vendor, S.DefaultVendor,
        [&S](ENanoBananaVendor V) { return !S.GetEffectiveApiKey(V).IsEmpty(); });

    if (Request.Vendor == ENanoBananaVendor::Auto)
    {
        OutError = TEXT("No API key configured for any vendor. Set one in Project Settings > Plugins > Nano Banana - API Keys, or an env var (GEMINI_API_KEY, FAL_KEY, REPLICATE_API_TOKEN).");
        return false;
    }

    if (!FNanoBananaModelRegistry::ValidateRequest(Request, OutError, Request.ReferenceImages.Num() + ExtraReferences))
    {
        return false;
    }

    ApiKey = S.GetEffectiveApiKey(Request.Vendor);
    if (ApiKey.IsEmpty())
    {
        OutError = UNanoBananaSettings::GetMissingKeyHint(Request.Vendor);
        return false;
    }
    return true;
}

void UNanoBananaBridgeAsyncAction::Activate()
{
    if (bActivated) return;
    bActivated = true;
    RunId = MakeRunId();

    FString Error;
    if (!ResolveAndValidate(Mode == EMode::CaptureFirst ? 1 : 0, Error))
    {
        Fail(Error);
        return;
    }

    if (Mode == EMode::CaptureFirst)
    {
        BroadcastProgress(0.05f, TEXT("Capturing viewport"));
        if (InputSavePath.IsEmpty())
        {
            InputSavePath = OutputDir() / FString::Printf(TEXT("NanoBanana_%s_Input.png"), *RunId);
        }

        TWeakObjectPtr<UNanoBananaBridgeAsyncAction> Weak(this);
        UViewportCaptureLibrary::CaptureViewportNative(WorldContextObject.Get(), bShowUI, InputSavePath,
            [Weak](const FViewportCaptureResult& Capture, const FString& SavedPath)
            {
                if (UNanoBananaBridgeAsyncAction* This = Weak.Get())
                {
                    This->HandleCaptured(Capture, SavedPath);
                }
            });
    }
    else
    {
        StartProviders();
    }
}

void UNanoBananaBridgeAsyncAction::HandleCaptured(const FViewportCaptureResult& Capture, const FString& SavedPath)
{
    if (bFinished) return;
    if (Capture.PngBytes.Num() == 0)
    {
        Fail(TEXT("Failed to capture the viewport (no game viewport, or the screenshot timed out)."));
        return;
    }

    FNanoBananaReferenceImage Ref;
    Ref.FilePath = SavedPath.IsEmpty() ? InputSavePath : SavedPath;
    Request.ReferenceImages.Insert(Ref, 0);

    BroadcastProgress(0.15f, TEXT("Submitting request"));
    StartProviders();
}

void UNanoBananaBridgeAsyncAction::StartProviders()
{
    // Resolve references once; every fan-out call shares the encoded bytes.
    TSharedPtr<TArray<TArray<uint8>>, ESPMode::ThreadSafe> Refs = MakeShared<TArray<TArray<uint8>>, ESPMode::ThreadSafe>();
    FString Error;
    if (!NanoBanana::Image::ResolveAllReferences(Request.ReferenceImages, *Refs, Error))
    {
        Fail(Error);
        return;
    }
    EncodedReferences = Refs;

    const bool bHasRefs = Refs->Num() > 0;
    const FString ModelId = FNanoBananaModelRegistry::ResolveVendorModelId(Request.Vendor, Request.Model, Request.CustomModelId, bHasRefs);
    if (ModelId.IsEmpty())
    {
        Fail(FString::Printf(TEXT("No %s model id for %s."), *FNanoBananaTypeUtils::VendorToString(Request.Vendor),
            *FNanoBananaTypeUtils::ModelToDisplayString(Request.Model)));
        return;
    }

    const int32 PerCall = FMath::Max(1, FNanoBananaModelRegistry::GetMaxOutputsPerCall(Request.Vendor));
    const int32 NumCalls = FMath::DivideAndRoundUp(Request.NumImages, PerCall);

    UE_LOG(LogNanoBanana, Log, TEXT("Generating %d image(s) with %s %s (%d call(s), %d reference(s))."),
        Request.NumImages, *FNanoBananaTypeUtils::VendorToString(Request.Vendor), *ModelId, NumCalls, Refs->Num());

    BatchImages.Reset();
    BatchImages.SetNum(NumCalls);
    BatchProgress.Init(0.0f, NumCalls);
    PendingBatches = NumCalls;
    Providers.Reset();

    TWeakObjectPtr<UNanoBananaBridgeAsyncAction> Weak(this);
    int32 Remaining = Request.NumImages;
    for (int32 Batch = 0; Batch < NumCalls; ++Batch)
    {
        TSharedPtr<IImageGenProvider, ESPMode::ThreadSafe> Provider = FProviderFactory::Make(Request.Vendor, Request.Model);
        if (!Provider.IsValid())
        {
            Fail(FString::Printf(TEXT("Unsupported vendor: %s"), *FNanoBananaTypeUtils::VendorToString(Request.Vendor)));
            return;
        }
        Providers.Add(Provider);

        FProviderRequest PR;
        PR.Request = Request;
        PR.ModelInfo = FNanoBananaModelRegistry::Find(Request.Model);
        PR.ModelId = ModelId;
        PR.References = Refs.ToSharedRef();
        PR.NumImages = FMath::Min(PerCall, Remaining);
        PR.ApiKey = ApiKey;
        if (Request.Seed != 0 && Batch > 0)
        {
            PR.Request.Seed = Request.Seed + Batch; // distinct but reproducible per call
        }
        Remaining -= PR.NumImages;

        FProviderCallbacks Cb;
        Cb.OnProgress = [Weak, Batch](float Pct, const FString& Stage)
        {
            AsyncTask(ENamedThreads::GameThread, [Weak, Batch, Pct, Stage]()
            {
                if (UNanoBananaBridgeAsyncAction* This = Weak.Get()) This->HandleBatchProgress(Batch, Pct, Stage);
            });
        };
        Cb.OnSuccess = [Weak, Batch](TArray<TArray<uint8>> Images, const FString& RawResponse)
        {
            AsyncTask(ENamedThreads::GameThread, [Weak, Batch, Images = MoveTemp(Images), RawResponse]() mutable
            {
                if (UNanoBananaBridgeAsyncAction* This = Weak.Get()) This->HandleBatchSuccess(Batch, MoveTemp(Images), RawResponse);
            });
        };
        Cb.OnFailure = [Weak, Batch, NumCalls](const FString& Err)
        {
            AsyncTask(ENamedThreads::GameThread, [Weak, Batch, NumCalls, Err]()
            {
                if (UNanoBananaBridgeAsyncAction* This = Weak.Get())
                {
                    This->Fail(NumCalls > 1 ? FString::Printf(TEXT("[call %d/%d] %s"), Batch + 1, NumCalls, *Err) : Err);
                }
            });
        };
        if (Batch == 0)
        {
            Cb.OnRequestBuilt = [Weak](const FString& Body)
            {
                AsyncTask(ENamedThreads::GameThread, [Weak, Body]()
                {
                    if (UNanoBananaBridgeAsyncAction* This = Weak.Get()) This->DumpDebug(TEXT("_request.json"), Body);
                });
            };
        }

        Provider->Submit(PR, Cb);
        if (bFinished) return; // a synchronous failure already tore us down
    }
}

void UNanoBananaBridgeAsyncAction::HandleBatchProgress(int32 Batch, float Pct, const FString& Stage)
{
    if (bFinished || !BatchProgress.IsValidIndex(Batch)) return;
    BatchProgress[Batch] = Pct;
    float Sum = 0.0f;
    for (float P : BatchProgress) Sum += P;
    const float Avg = Sum / FMath::Max(1, BatchProgress.Num());
    BroadcastProgress(0.15f + 0.75f * Avg, Stage);
}

void UNanoBananaBridgeAsyncAction::HandleBatchSuccess(int32 Batch, TArray<TArray<uint8>> Images, const FString& RawResponse)
{
    if (bFinished || !BatchImages.IsValidIndex(Batch)) return;
    if (Images.Num() == 0)
    {
        Fail(TEXT("Vendor returned an empty result."));
        return;
    }
    BatchImages[Batch] = MoveTemp(Images);
    BatchProgress[Batch] = 1.0f;
    LastRawResponse = RawResponse;
    if (--PendingBatches == 0)
    {
        HandleAllSucceeded();
    }
}

void UNanoBananaBridgeAsyncAction::HandleAllSucceeded()
{
    DumpDebug(TEXT("_response.json"), LastRawResponse);
    BroadcastProgress(0.92f, TEXT("Saving images"));

    const FString Dir = OutputDir();
    EnsureDir(Dir);

    TArray<TArray<uint8>> All;
    for (TArray<TArray<uint8>>& B : BatchImages)
    {
        for (TArray<uint8>& Img : B) All.Add(MoveTemp(Img));
    }
    BatchImages.Reset();

    TArray<FNanoBananaImageResult> Results;
    Results.Reserve(All.Num());
    for (int32 i = 0; i < All.Num(); ++i)
    {
        FNanoBananaImageResult R;
        R.ImageBytes = MoveTemp(All[i]);
        R.MimeType = NanoBanana::Image::SniffImageMimeType(R.ImageBytes);
        const FString Ext = FNanoBananaTypeUtils::MimeToExt(R.MimeType);
        R.SavedPath = Dir / (All.Num() == 1
            ? FString::Printf(TEXT("NanoBanana_%s_Result%s"), *RunId, *Ext)
            : FString::Printf(TEXT("NanoBanana_%s_Result_%02d%s"), *RunId, i + 1, *Ext));
        if (!FFileHelper::SaveArrayToFile(R.ImageBytes, *R.SavedPath))
        {
            UE_LOG(LogNanoBanana, Warning, TEXT("Couldn't save %s"), *R.SavedPath);
            R.SavedPath.Reset();
        }
        R.Texture = FImageUtils::ImportBufferAsTexture2D(R.ImageBytes);
        if (!R.Texture)
        {
            UE_LOG(LogNanoBanana, Warning, TEXT("Couldn't decode result %d (%s) into a texture."), i, *R.MimeType);
        }
        Results.Add(MoveTemp(R));
    }

    // Side-by-side composite of the first reference (or capture) and the first result.
    FString CompositePath;
    if (bAlsoSaveComposite && Results.Num() > 0 && EncodedReferences.IsValid() && EncodedReferences->Num() > 0)
    {
        TArray<uint8> CompositePng;
        if (UImageComposerLibrary::ComposeSideBySidePNGs((*EncodedReferences)[0], Results[0].ImageBytes, CompositePng, 8)
            && CompositePng.Num() > 0)
        {
            CompositePath = CompositeSavePath.IsEmpty()
                ? Dir / FString::Printf(TEXT("NanoBanana_%s_Composite.png"), *RunId)
                : CompositeSavePath;
            if (!FFileHelper::SaveArrayToFile(CompositePng, *CompositePath))
            {
                UE_LOG(LogNanoBanana, Warning, TEXT("Couldn't save composite %s"), *CompositePath);
                CompositePath.Reset();
            }
        }
        else
        {
            UE_LOG(LogNanoBanana, Warning, TEXT("Couldn't build the side-by-side composite."));
        }
    }

    bFinished = true;
    Providers.Reset();
    BroadcastProgress(1.0f, TEXT("Completed"));
    UE_LOG(LogNanoBanana, Log, TEXT("Generated %d image(s): %s"), Results.Num(), Results.Num() > 0 ? *Results[0].SavedPath : TEXT(""));
    OnCompleted.Broadcast(Results, CompositePath);
    OnCompletedNative.Broadcast(Results, CompositePath);
    SetReadyToDestroy();
}

void UNanoBananaBridgeAsyncAction::Fail(const FString& Error)
{
    if (bFinished) return;
    bFinished = true;
    CancelProviders();
    if (Error == TEXT("Canceled"))
    {
        UE_LOG(LogNanoBanana, Log, TEXT("Generation canceled."));
    }
    else
    {
        UE_LOG(LogNanoBanana, Warning, TEXT("Generation failed: %s"), *Error);
    }
    OnFailed.Broadcast(Error);
    OnFailedNative.Broadcast(Error);
    SetReadyToDestroy();
}

void UNanoBananaBridgeAsyncAction::BroadcastProgress(float Pct, const FString& Stage)
{
    if (bFinished) return;
    OnProgress.Broadcast(Pct, Stage);
    OnProgressNative.Broadcast(Pct, Stage);
}

FString UNanoBananaBridgeAsyncAction::OutputDir() const
{
    const FString Configured = UNanoBananaSettings::Get().OutputDirectory;
    const FString Base = FPaths::IsRelative(Configured) ? FPaths::ProjectDir() / Configured : Configured;
    return FPaths::ConvertRelativePathToFull(Base);
}

void UNanoBananaBridgeAsyncAction::DumpDebug(const FString& Suffix, const FString& Body) const
{
    if (!UNanoBananaSettings::Get().bSaveDebugRequestResponse || Body.IsEmpty()) return;
    const FString DebugDir = OutputDir() / TEXT("Debug");
    EnsureDir(DebugDir);
    FFileHelper::SaveStringToFile(Body, *(DebugDir / FString::Printf(TEXT("%s%s"), *RunId, *Suffix)));
}
