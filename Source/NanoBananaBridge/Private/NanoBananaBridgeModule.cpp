#include "Modules/ModuleManager.h"
#include "NanoBananaLog.h"
#include "NanoBananaSettings.h"

DEFINE_LOG_CATEGORY(LogNanoBanana);

class FNanoBananaBridgeModule : public IModuleInterface
{
public:
    virtual void StartupModule() override
    {
        UNanoBananaSettings::MigrateLegacyKeys();
    }
    virtual void ShutdownModule() override {}
};

IMPLEMENT_MODULE(FNanoBananaBridgeModule, NanoBananaBridge)
