// Project Settings > Plugins > Nano Banana / Gemini Images   (project-wide, DefaultGame.ini)
// Project Settings > Plugins > Nano Banana - API Keys         (per user, never committed or staged)
#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "NanoBananaTypes.h"
#include "NanoBananaSettings.generated.h"

USTRUCT(BlueprintType)
struct NANOBANANABRIDGE_API FGoogleVendorConfig
{
    GENERATED_BODY()

    /** LEGACY: keys used to live in DefaultGame.ini. Migrated to UNanoBananaUserSettings on editor start; not editable. */
    UPROPERTY(Config)
    FString ApiKey;

    /** Override base URL (e.g. your own proxy). Default: https://generativelanguage.googleapis.com/v1beta */
    UPROPERTY(EditAnywhere, Config, Category="Google", AdvancedDisplay)
    FString BaseUrlOverride;
};

USTRUCT(BlueprintType)
struct NANOBANANABRIDGE_API FFalVendorConfig
{
    GENERATED_BODY()

    /** LEGACY: see FGoogleVendorConfig::ApiKey. */
    UPROPERTY(Config)
    FString ApiKey;

    /** When true, always submit via the queue (queue.fal.run) instead of trying sync first. Recommended for 4K/8K. */
    UPROPERTY(EditAnywhere, Config, Category="FAL")
    bool bAlwaysUseQueue = false;

    /** Sync base URL. Default: https://fal.run */
    UPROPERTY(EditAnywhere, Config, Category="FAL", AdvancedDisplay)
    FString SyncBaseUrlOverride;

    /** Queue base URL. Default: https://queue.fal.run */
    UPROPERTY(EditAnywhere, Config, Category="FAL", AdvancedDisplay)
    FString QueueBaseUrlOverride;
};

USTRUCT(BlueprintType)
struct NANOBANANABRIDGE_API FReplicateVendorConfig
{
    GENERATED_BODY()

    /** LEGACY: see FGoogleVendorConfig::ApiKey. */
    UPROPERTY(Config)
    FString ApiKey;

    /** Send "Prefer: wait" to get the result in the first response when possible, before falling back to polling. */
    UPROPERTY(EditAnywhere, Config, Category="Replicate")
    bool bPreferSyncWait = true;

    /** Optional: pin a version hash for Nano Banana (legacy). Uses POST /v1/predictions instead of the model endpoint. */
    UPROPERTY(EditAnywhere, Config, Category="Replicate", AdvancedDisplay)
    FString NanoBananaVersionHash;

    /** Optional: pin a version hash for Nano Banana Pro. */
    UPROPERTY(EditAnywhere, Config, Category="Replicate", AdvancedDisplay)
    FString NanoBananaProVersionHash;

    /** Base URL override. Default: https://api.replicate.com/v1 */
    UPROPERTY(EditAnywhere, Config, Category="Replicate", AdvancedDisplay)
    FString BaseUrlOverride;
};

/**
 * Per-user API keys. Stored in Saved/Config/<Platform>Editor/EditorPerProjectUserSettings.ini,
 * which is neither committed nor staged into packaged builds. Env vars are the fallback.
 * Shipping games should call a server-side proxy (see the base-URL overrides) instead of holding keys.
 */
UCLASS(Config=EditorPerProjectUserSettings, meta=(DisplayName="Nano Banana - API Keys"))
class NANOBANANABRIDGE_API UNanoBananaUserSettings : public UDeveloperSettings
{
    GENERATED_BODY()
public:
    /** Gemini API key. Falls back to env var GEMINI_API_KEY, then GOOGLE_API_KEY. */
    UPROPERTY(EditAnywhere, Config, Category="API Keys", meta=(PasswordField=true))
    FString GoogleApiKey;

    /** FAL key. Falls back to env var FAL_KEY. */
    UPROPERTY(EditAnywhere, Config, Category="API Keys", meta=(PasswordField=true))
    FString FalApiKey;

    /** Replicate API token. Falls back to env var REPLICATE_API_TOKEN. */
    UPROPERTY(EditAnywhere, Config, Category="API Keys", meta=(PasswordField=true))
    FString ReplicateApiToken;

    virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

    /** Configured key for a vendor (no env fallback). */
    FString GetConfiguredKey(ENanoBananaVendor Vendor) const;
};

UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Nano Banana / Gemini Images"))
class NANOBANANABRIDGE_API UNanoBananaSettings : public UDeveloperSettings
{
    GENERATED_BODY()
public:
    // ---------------- Defaults ----------------

    /** Vendor used when a request says Auto. Auto here = first vendor with a configured key (Google, FAL, Replicate). */
    UPROPERTY(EditAnywhere, Config, Category="Defaults")
    ENanoBananaVendor DefaultVendor = ENanoBananaVendor::Auto;

    /** Model used when a request says Default. (Default here means Nano Banana 3.) */
    UPROPERTY(EditAnywhere, Config, Category="Defaults")
    ENanoBananaModel DefaultModel = ENanoBananaModel::NanoBanana3;

    UPROPERTY(EditAnywhere, Config, Category="Defaults")
    ENanoBananaAspect DefaultAspect = ENanoBananaAspect::Auto;

    UPROPERTY(EditAnywhere, Config, Category="Defaults")
    ENanoBananaResolution DefaultResolution = ENanoBananaResolution::Res1K;

    UPROPERTY(EditAnywhere, Config, Category="Defaults")
    ENanoBananaOutputFormat DefaultOutputFormat = ENanoBananaOutputFormat::PNG;

    UPROPERTY(EditAnywhere, Config, Category="Defaults", meta=(ClampMin="1", ClampMax="8"))
    int32 DefaultNumImages = 1;

    /** DEPRECATED: appended to prompts as "Avoid: ..." (no vendor has a native negative prompt). */
    UPROPERTY(EditAnywhere, Config, Category="Defaults", AdvancedDisplay)
    FString DefaultNegativePrompt;

    // ---------------- Per-vendor configuration ----------------

    UPROPERTY(EditAnywhere, Config, Category="Vendors", meta=(ShowOnlyInnerProperties))
    FGoogleVendorConfig Google;

    UPROPERTY(EditAnywhere, Config, Category="Vendors", meta=(ShowOnlyInnerProperties))
    FFalVendorConfig Fal;

    UPROPERTY(EditAnywhere, Config, Category="Vendors", meta=(ShowOnlyInnerProperties))
    FReplicateVendorConfig Replicate;

    // ---------------- IO + behavior ----------------

    /** Output directory for saved images (absolute or project-relative). */
    UPROPERTY(EditAnywhere, Config, Category="Output")
    FString OutputDirectory = TEXT("Saved/NanoBanana");

    /** When true, dumps each request/response JSON to OutputDirectory/Debug/. Bodies include base64 images, not keys. */
    UPROPERTY(EditAnywhere, Config, Category="Output")
    bool bSaveDebugRequestResponse = false;

    /** Timeout for each individual HTTP request (sync attempts, queue submit, polls, downloads). */
    UPROPERTY(EditAnywhere, Config, Category="Behavior", meta=(ClampMin="5", ClampMax="600"))
    int32 RequestTimeoutSeconds = 60;

    /** Maximum total time (in seconds) spent polling a queued/async job before giving up. */
    UPROPERTY(EditAnywhere, Config, Category="Behavior", meta=(ClampMin="10", ClampMax="1800"))
    int32 MaxPollSeconds = 240;

    // ---------------- Helpers ----------------

    /** Effective API key: per-user settings, then (with a warning) legacy DefaultGame.ini, then env vars. */
    FString GetEffectiveApiKey(ENanoBananaVendor Vendor) const;

    /** Settings-UI / error hint naming where a vendor's key can be set. */
    static FString GetMissingKeyHint(ENanoBananaVendor Vendor);

    /**
     * Editor: move keys found in DefaultGame.ini into the per-user settings and
     * rewrite DefaultGame.ini without them. Non-editor: warn that keys were packaged.
     * Called once at module startup.
     */
    static void MigrateLegacyKeys();

    /** Convenience accessor matching UDeveloperSettings idiom. */
    static const UNanoBananaSettings& Get();

private:
    const FString& GetLegacyKey(ENanoBananaVendor Vendor) const;
};
