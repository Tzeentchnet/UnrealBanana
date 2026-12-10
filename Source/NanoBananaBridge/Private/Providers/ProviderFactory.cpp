#include "ProviderFactory.h"
#include "IImageGenProvider.h"
#include "Google/GoogleGeminiProvider.h"
#include "Google/GoogleInteractionsProvider.h"
#include "NanoBananaModelRegistry.h"
#include "Fal/FalAiProvider.h"
#include "Replicate/ReplicateProvider.h"

TSharedPtr<IImageGenProvider, ESPMode::ThreadSafe> FProviderFactory::Make(ENanoBananaVendor Vendor, ENanoBananaModel Model)
{
    switch (Vendor)
    {
    case ENanoBananaVendor::Google:
        if (FNanoBananaModelRegistry::GetGoogleApi(Model) == ENanoBananaGoogleApi::Interactions)
        {
            return MakeShared<FGoogleInteractionsProvider, ESPMode::ThreadSafe>();
        }
        return MakeShared<FGoogleGeminiProvider, ESPMode::ThreadSafe>();
    case ENanoBananaVendor::Fal:
        return MakeShared<FFalAiProvider, ESPMode::ThreadSafe>();
    case ENanoBananaVendor::Replicate:
        return MakeShared<FReplicateProvider, ESPMode::ThreadSafe>();
    default:
        return nullptr;
    }
}
