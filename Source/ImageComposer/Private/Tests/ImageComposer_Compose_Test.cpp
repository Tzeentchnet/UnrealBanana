// Composes two generated images and checks the decoded result pixel by pixel.
#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "ImageComposerLibrary.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Modules/ModuleManager.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
    TArray<uint8> MakeSolidImage(EImageFormat Format, int32 W, int32 H, FColor Color)
    {
        TArray<FColor> Pixels;
        Pixels.Init(Color, W * H);
        IImageWrapperModule& Mod = FModuleManager::LoadModuleChecked<IImageWrapperModule>(FName("ImageWrapper"));
        TSharedPtr<IImageWrapper> Wrapper = Mod.CreateImageWrapper(Format);
        Wrapper->SetRaw(Pixels.GetData(), Pixels.Num() * sizeof(FColor), W, H, ERGBFormat::BGRA, 8);
        const TArray64<uint8> Out = Wrapper->GetCompressed(100);
        return TArray<uint8>(Out.GetData(), (int32)Out.Num());
    }

    FColor PixelAt(const TArray<uint8>& BGRA, int32 W, int32 X, int32 Y)
    {
        const int32 I = (Y * W + X) * 4;
        return FColor(BGRA[I + 2], BGRA[I + 1], BGRA[I + 0], BGRA[I + 3]);
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FImageComposer_SideBySide_Test,
    "UnrealBanana.ImageComposer.SideBySide",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FImageComposer_SideBySide_Test::RunTest(const FString&)
{
    const TArray<uint8> Left = MakeSolidImage(EImageFormat::PNG, 4, 3, FColor::Red);
    const TArray<uint8> Right = MakeSolidImage(EImageFormat::PNG, 2, 5, FColor::Blue);

    TArray<uint8> Composite;
    if (!TestTrue(TEXT("compose succeeds"), UImageComposerLibrary::ComposeSideBySidePNGs(Left, Right, Composite, 1)))
    {
        return false;
    }

    TArray<uint8> Raw;
    int32 W = 0, H = 0;
    if (!TestTrue(TEXT("composite decodes"), UImageComposerLibrary::DecodeToBGRA(Composite, Raw, W, H)))
    {
        return false;
    }
    TestEqual(TEXT("width = 4 + 1 + 2"), W, 7);
    TestEqual(TEXT("height = max(3, 5)"), H, 5);
    TestEqual(TEXT("left pixel red"), PixelAt(Raw, W, 0, 0), FColor::Red);
    TestEqual(TEXT("padding transparent"), PixelAt(Raw, W, 4, 0), FColor(0, 0, 0, 0));
    TestEqual(TEXT("right pixel blue"), PixelAt(Raw, W, 5, 4), FColor::Blue);
    TestEqual(TEXT("below short left image is empty"), PixelAt(Raw, W, 0, 4), FColor(0, 0, 0, 0));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FImageComposer_MixedFormats_Test,
    "UnrealBanana.ImageComposer.MixedFormats",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FImageComposer_MixedFormats_Test::RunTest(const FString&)
{
    // Vendors may return JPEG; the composite must still build.
    const TArray<uint8> Left = MakeSolidImage(EImageFormat::PNG, 8, 8, FColor::Green);
    const TArray<uint8> Right = MakeSolidImage(EImageFormat::JPEG, 8, 8, FColor::White);

    TArray<uint8> Composite;
    TestTrue(TEXT("PNG + JPEG compose"), UImageComposerLibrary::ComposeSideBySidePNGs(Left, Right, Composite, 0));
    TestTrue(TEXT("output is PNG"), Composite.Num() > 8 && Composite[0] == 0x89 && Composite[1] == 0x50);

    TArray<uint8> Bad = { 1, 2, 3, 4 };
    TArray<uint8> Out;
    TestFalse(TEXT("garbage input fails"), UImageComposerLibrary::ComposeSideBySidePNGs(Bad, Right, Out, 0));
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
