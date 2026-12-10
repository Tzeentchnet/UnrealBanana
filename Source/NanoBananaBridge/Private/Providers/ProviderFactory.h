#pragma once

#include "CoreMinimal.h"
#include "Templates/SharedPointer.h"
#include "NanoBananaTypes.h"

class IImageGenProvider;

/** Factory: returns a fresh provider instance for the given vendor, or nullptr if unsupported. */
class FProviderFactory
{
public:
    /** Model must be resolved (not Default); on Google it picks generateContent or Interactions from the registry. */
    static TSharedPtr<IImageGenProvider, ESPMode::ThreadSafe> Make(ENanoBananaVendor Vendor, ENanoBananaModel Model);
};
