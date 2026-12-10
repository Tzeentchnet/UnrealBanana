// Tests UNanoBananaSettings::GetEffectiveApiKey: per-user key, then env-var fallback.
#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "HAL/PlatformMisc.h"
#include "NanoBananaSettings.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace NanoBananaSettingsTests
{
    struct FScopedEnv
    {
        const TCHAR* Name;
        FString Original;
        FScopedEnv(const TCHAR* InName, const FString& Value)
            : Name(InName)
        {
            Original = FPlatformMisc::GetEnvironmentVariable(Name);
            FPlatformMisc::SetEnvironmentVar(Name, *Value);
        }
        ~FScopedEnv()
        {
            FPlatformMisc::SetEnvironmentVar(Name, *Original);
        }
    };

    /** Clears configured keys (per-user and legacy) for the test and restores them after. */
    struct FScopedClearKeys
    {
        UNanoBananaSettings* S;
        UNanoBananaUserSettings* U;
        FString SavedUser[3], SavedLegacy[3];
        FScopedClearKeys()
            : S(GetMutableDefault<UNanoBananaSettings>()), U(GetMutableDefault<UNanoBananaUserSettings>())
        {
            SavedUser[0] = U->GoogleApiKey; SavedUser[1] = U->FalApiKey; SavedUser[2] = U->ReplicateApiToken;
            SavedLegacy[0] = S->Google.ApiKey; SavedLegacy[1] = S->Fal.ApiKey; SavedLegacy[2] = S->Replicate.ApiKey;
            U->GoogleApiKey.Reset(); U->FalApiKey.Reset(); U->ReplicateApiToken.Reset();
            S->Google.ApiKey.Reset(); S->Fal.ApiKey.Reset(); S->Replicate.ApiKey.Reset();
        }
        ~FScopedClearKeys()
        {
            U->GoogleApiKey = SavedUser[0]; U->FalApiKey = SavedUser[1]; U->ReplicateApiToken = SavedUser[2];
            S->Google.ApiKey = SavedLegacy[0]; S->Fal.ApiKey = SavedLegacy[1]; S->Replicate.ApiKey = SavedLegacy[2];
        }
    };
}

using namespace NanoBananaSettingsTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNanoBananaSettings_EnvFallback_Test,
    "UnrealBanana.Settings.EnvVarFallback",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNanoBananaSettings_EnvFallback_Test::RunTest(const FString&)
{
    FScopedClearKeys Clear;
    const UNanoBananaSettings& S = UNanoBananaSettings::Get();

    FScopedEnv G(TEXT("GEMINI_API_KEY"), TEXT("ENV_GEMINI"));
    FScopedEnv F(TEXT("FAL_KEY"), TEXT("ENV_FAL"));
    FScopedEnv R(TEXT("REPLICATE_API_TOKEN"), TEXT("ENV_REP"));

    TestEqual(TEXT("Gemini env fallback"),    S.GetEffectiveApiKey(ENanoBananaVendor::Google),    FString(TEXT("ENV_GEMINI")));
    TestEqual(TEXT("FAL env fallback"),       S.GetEffectiveApiKey(ENanoBananaVendor::Fal),       FString(TEXT("ENV_FAL")));
    TestEqual(TEXT("Replicate env fallback"), S.GetEffectiveApiKey(ENanoBananaVendor::Replicate), FString(TEXT("ENV_REP")));

    Clear.U->GoogleApiKey = TEXT("  USER_GEMINI  ");
    TestEqual(TEXT("per-user key beats env, trimmed"), S.GetEffectiveApiKey(ENanoBananaVendor::Google), FString(TEXT("USER_GEMINI")));
    TestTrue(TEXT("Auto has no key"), S.GetEffectiveApiKey(ENanoBananaVendor::Auto).IsEmpty());
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
