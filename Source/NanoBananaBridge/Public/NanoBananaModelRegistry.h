// Model registry: one table describing every built-in Nano Banana model, its
// vendor ids and its capabilities. Request builders, validation and every UI
// list read from here, so adding a model is a data change.
#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Templates/Function.h"
#include "NanoBananaTypes.h"
#include "NanoBananaModelRegistry.generated.h"

/** Which Google endpoint serves a model. */
UENUM(BlueprintType)
enum class ENanoBananaGoogleApi : uint8
{
    /** POST {base}/models/{id}:generateContent */
    GenerateContent UMETA(DisplayName="generateContent"),
    /** POST {base}/interactions (needed for Nano Banana 3 features such as transparency) */
    Interactions    UMETA(DisplayName="Interactions"),
};

/** Capabilities and vendor ids of one built-in model. */
USTRUCT(BlueprintType)
struct NANOBANANABRIDGE_API FNanoBananaModelInfo
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="Nano Banana")
    ENanoBananaModel Model = ENanoBananaModel::Custom;

    UPROPERTY(BlueprintReadOnly, Category="Nano Banana")
    FText DisplayName;

    /** Still works, but the vendor recommends migrating away. */
    UPROPERTY(BlueprintReadOnly, Category="Nano Banana")
    bool bDeprecated = false;

    /** Gemini model id. Empty = not offered by Google. */
    UPROPERTY(BlueprintReadOnly, Category="Nano Banana")
    FString GoogleModelId;

    /** Google endpoint for this model. Custom models use generateContent. */
    UPROPERTY(BlueprintReadOnly, Category="Nano Banana")
    ENanoBananaGoogleApi GoogleApi = ENanoBananaGoogleApi::GenerateContent;

    /** FAL text-to-image endpoint. Empty = not offered by FAL. */
    UPROPERTY(BlueprintReadOnly, Category="Nano Banana")
    FString FalTextToImageSlug;

    /** FAL edit endpoint, used whenever the request has reference images. */
    UPROPERTY(BlueprintReadOnly, Category="Nano Banana")
    FString FalEditSlug;

    /** Replicate "owner/model". Empty = not offered by Replicate. */
    UPROPERTY(BlueprintReadOnly, Category="Nano Banana")
    FString ReplicateModel;

    /** Explicit resolutions this model accepts. Auto is always accepted. */
    UPROPERTY(BlueprintReadOnly, Category="Nano Banana")
    TArray<ENanoBananaResolution> Resolutions;

    /** False when the model has a fixed output size and the vendor schemas have no resolution input. */
    UPROPERTY(BlueprintReadOnly, Category="Nano Banana")
    bool bAcceptsResolutionParam = true;

    /** Explicit aspect ratios this model accepts. Auto and MatchInput are always accepted. */
    UPROPERTY(BlueprintReadOnly, Category="Nano Banana")
    TArray<ENanoBananaAspect> Aspects;

    UPROPERTY(BlueprintReadOnly, Category="Nano Banana")
    int32 MaxReferenceImages = 0;

    /** Explicit thinking levels. Default is always accepted. Empty = no thinking control. */
    UPROPERTY(BlueprintReadOnly, Category="Nano Banana")
    TArray<ENanoBananaThinkingLevel> ThinkingLevels;

    UPROPERTY(BlueprintReadOnly, Category="Nano Banana")
    bool bSupportsTransparency = false;

    /** Seed is documented for this model on Google. */
    UPROPERTY(BlueprintReadOnly, Category="Nano Banana")
    bool bGoogleSeed = true;

    /** Native mask support in the model (not yet wired in the plugin). */
    UPROPERTY(BlueprintReadOnly, Category="Nano Banana")
    bool bSupportsMask = false;

    bool IsAvailableOn(ENanoBananaVendor Vendor) const;
};

/** Static model table plus request resolution and validation. Pure: no settings reads, no HTTP. */
struct NANOBANANABRIDGE_API FNanoBananaModelRegistry
{
    /** All built-in models, newest first. Excludes Custom and Default. */
    static const TArray<FNanoBananaModelInfo>& GetModels();

    /** Registry row for a built-in model, or nullptr for Custom / Default. */
    static const FNanoBananaModelInfo* Find(ENanoBananaModel Model);

    /** Model used when both the request and Project Settings say Default. */
    static ENanoBananaModel GetFallbackModel() { return ENanoBananaModel::NanoBanana3; }

    /** Google endpoint for a model: the registry value, or generateContent for Custom / Default. */
    static ENanoBananaGoogleApi GetGoogleApi(ENanoBananaModel Model);

    /** Most images one vendor call can return; larger NumImages are fanned out. */
    static int32 GetMaxOutputsPerCall(ENanoBananaVendor Vendor);

    /**
     * Resolve Auto: request value, then settings default, then the first vendor
     * (Google, FAL, Replicate) for which HasKey returns true. Returns Auto when
     * no vendor has a key.
     */
    static ENanoBananaVendor ResolveVendor(ENanoBananaVendor Requested, ENanoBananaVendor SettingsDefault,
        TFunctionRef<bool(ENanoBananaVendor)> HasKey);

    /** Resolve Default: request value, then settings default, then GetFallbackModel(). */
    static ENanoBananaModel ResolveModel(ENanoBananaModel Requested, ENanoBananaModel SettingsDefault);

    /**
     * Vendor id for the resolved model: Gemini model id, FAL slug (edit slug when
     * bHasReferences) or Replicate "owner/model". Custom returns CustomModelId.
     * Empty when the model isn't offered by that vendor.
     */
    static FString ResolveVendorModelId(ENanoBananaVendor Vendor, ENanoBananaModel Model,
        const FString& CustomModelId, bool bHasReferences);

    /**
     * Check a request whose Vendor and Model are already resolved (not Auto /
     * Default) against the registry and the vendor's schema. NumReferences
     * overrides Request.ReferenceImages.Num() when >= 0 (e.g. a pending
     * viewport capture). Returns false with a user-facing message.
     */
    static bool ValidateRequest(const FNanoBananaRequest& Request, FString& OutError, int32 NumReferences = -1);
};

/** Blueprint access to the model registry. */
UCLASS()
class NANOBANANABRIDGE_API UNanoBananaModelLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    /** All built-in models, newest first. */
    UFUNCTION(BlueprintPure, Category="Nano Banana|Models")
    static TArray<FNanoBananaModelInfo> GetAvailableModels();

    /** Models offered by one vendor (Auto = all). */
    UFUNCTION(BlueprintPure, Category="Nano Banana|Models")
    static TArray<FNanoBananaModelInfo> GetModelsForVendor(ENanoBananaVendor Vendor);

    /** Registry row for a model. Returns false for Custom / Default. */
    UFUNCTION(BlueprintPure, Category="Nano Banana|Models")
    static bool GetModelInfo(ENanoBananaModel Model, FNanoBananaModelInfo& OutInfo);

    /**
     * Validate a request as it would be sent: Auto / Default are resolved from
     * Project Settings first. Returns false with a reason.
     */
    UFUNCTION(BlueprintCallable, Category="Nano Banana|Models")
    static bool ValidateRequest(const FNanoBananaRequest& Request, FString& OutError);
};
