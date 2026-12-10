#include "NanoBananaSettings.h"
#include "NanoBananaLog.h"
#include "HAL/PlatformMisc.h"

FString UNanoBananaUserSettings::GetConfiguredKey(ENanoBananaVendor Vendor) const
{
    switch (Vendor)
    {
    case ENanoBananaVendor::Google:    return GoogleApiKey.TrimStartAndEnd();
    case ENanoBananaVendor::Fal:       return FalApiKey.TrimStartAndEnd();
    case ENanoBananaVendor::Replicate: return ReplicateApiToken.TrimStartAndEnd();
    default:                           return FString();
    }
}

const UNanoBananaSettings& UNanoBananaSettings::Get()
{
    return *GetDefault<UNanoBananaSettings>();
}

const FString& UNanoBananaSettings::GetLegacyKey(ENanoBananaVendor Vendor) const
{
    static const FString Empty;
    switch (Vendor)
    {
    case ENanoBananaVendor::Google:    return Google.ApiKey;
    case ENanoBananaVendor::Fal:       return Fal.ApiKey;
    case ENanoBananaVendor::Replicate: return Replicate.ApiKey;
    default:                           return Empty;
    }
}

FString UNanoBananaSettings::GetEffectiveApiKey(ENanoBananaVendor Vendor) const
{
    if (const UNanoBananaUserSettings* User = GetDefault<UNanoBananaUserSettings>())
    {
        const FString Key = User->GetConfiguredKey(Vendor);
        if (!Key.IsEmpty()) return Key;
    }

    const FString Legacy = GetLegacyKey(Vendor).TrimStartAndEnd();
    if (!Legacy.IsEmpty())
    {
        static bool bWarned = false;
        if (!bWarned)
        {
            bWarned = true;
            UE_LOG(LogNanoBanana, Warning, TEXT("Using an API key from DefaultGame.ini. That file is committed and packaged; move keys to Project Settings > Plugins > Nano Banana - API Keys or env vars."));
        }
        return Legacy;
    }

    switch (Vendor)
    {
    case ENanoBananaVendor::Google:
    {
        FString K = FPlatformMisc::GetEnvironmentVariable(TEXT("GEMINI_API_KEY"));
        if (K.IsEmpty()) K = FPlatformMisc::GetEnvironmentVariable(TEXT("GOOGLE_API_KEY"));
        return K;
    }
    case ENanoBananaVendor::Fal:
        return FPlatformMisc::GetEnvironmentVariable(TEXT("FAL_KEY"));
    case ENanoBananaVendor::Replicate:
        return FPlatformMisc::GetEnvironmentVariable(TEXT("REPLICATE_API_TOKEN"));
    default:
        return FString();
    }
}

FString UNanoBananaSettings::GetMissingKeyHint(ENanoBananaVendor Vendor)
{
    const TCHAR* Env = TEXT("");
    switch (Vendor)
    {
    case ENanoBananaVendor::Google:    Env = TEXT("GEMINI_API_KEY"); break;
    case ENanoBananaVendor::Fal:       Env = TEXT("FAL_KEY"); break;
    case ENanoBananaVendor::Replicate: Env = TEXT("REPLICATE_API_TOKEN"); break;
    default: break;
    }
    return FString::Printf(TEXT("%s: missing API key. Set it in Project Settings > Plugins > Nano Banana - API Keys, or the %s env var."),
        *FNanoBananaTypeUtils::VendorToString(Vendor), Env);
}

void UNanoBananaSettings::MigrateLegacyKeys()
{
    UNanoBananaSettings* S = GetMutableDefault<UNanoBananaSettings>();
    UNanoBananaUserSettings* U = GetMutableDefault<UNanoBananaUserSettings>();
    if (!S || !U) return;

    const bool bHasLegacy = !S->Google.ApiKey.IsEmpty() || !S->Fal.ApiKey.IsEmpty() || !S->Replicate.ApiKey.IsEmpty();
    if (!bHasLegacy) return;

#if WITH_EDITOR
    auto Move = [](FString& Legacy, FString& User)
    {
        if (Legacy.IsEmpty()) return;
        if (User.IsEmpty()) User = Legacy;
        Legacy.Reset();
    };
    Move(S->Google.ApiKey, U->GoogleApiKey);
    Move(S->Fal.ApiKey, U->FalApiKey);
    Move(S->Replicate.ApiKey, U->ReplicateApiToken);

    U->SaveConfig();
    const bool bRewrote = S->TryUpdateDefaultConfigFile(FString(), /*bWarnIfFail*/ false);
    if (bRewrote)
    {
        UE_LOG(LogNanoBanana, Warning, TEXT("Moved Nano Banana API keys out of DefaultGame.ini into per-user settings. If DefaultGame.ini was committed with keys, rotate them."));
    }
    else
    {
        UE_LOG(LogNanoBanana, Warning, TEXT("Moved Nano Banana API keys into per-user settings, but couldn't rewrite DefaultGame.ini (read-only?). Remove the ApiKey entries under [/Script/NanoBananaBridge.NanoBananaSettings] by hand."));
    }
#else
    UE_LOG(LogNanoBanana, Warning, TEXT("This build contains Nano Banana API keys in its packaged config. Vendor keys should never ship; use a server-side proxy."));
#endif
}
