#include "ImageComposerLibrary.h"
#include "Modules/ModuleManager.h"
#include "IImageWrapperModule.h"
#include "IImageWrapper.h"

bool UImageComposerLibrary::DecodeToBGRA(const TArray<uint8>& Encoded, TArray<uint8>& OutBGRA, int32& OutW, int32& OutH)
{
    OutBGRA.Reset();
    OutW = OutH = 0;
    if (Encoded.Num() == 0) return false;

    IImageWrapperModule& Mod = FModuleManager::LoadModuleChecked<IImageWrapperModule>(FName("ImageWrapper"));
    const EImageFormat Format = Mod.DetectImageFormat(Encoded.GetData(), Encoded.Num());
    if (Format == EImageFormat::Invalid) return false;

    TSharedPtr<IImageWrapper> Wrapper = Mod.CreateImageWrapper(Format);
    if (!Wrapper.IsValid() || !Wrapper->SetCompressed(Encoded.GetData(), Encoded.Num())) return false;

    OutW = (int32)Wrapper->GetWidth();
    OutH = (int32)Wrapper->GetHeight();
    TArray64<uint8> Raw;
    if (!Wrapper->GetRaw(ERGBFormat::BGRA, 8, Raw) || Raw.Num() != (int64)OutW * OutH * 4) return false;

    OutBGRA = TArray<uint8>(Raw.GetData(), (int32)Raw.Num());
    return true;
}

static bool EncodeBGRAToPNG(const TArray<uint8>& RawBGRA, int32 W, int32 H, TArray<uint8>& OutPNG)
{
    IImageWrapperModule& Mod = FModuleManager::LoadModuleChecked<IImageWrapperModule>(FName("ImageWrapper"));
    TSharedPtr<IImageWrapper> Wrapper = Mod.CreateImageWrapper(EImageFormat::PNG);
    if (!Wrapper.IsValid() || !Wrapper->SetRaw(RawBGRA.GetData(), RawBGRA.Num(), W, H, ERGBFormat::BGRA, 8)) return false;
    const TArray64<uint8> Png = Wrapper->GetCompressed(100);
    OutPNG = TArray<uint8>(Png.GetData(), (int32)Png.Num());
    return OutPNG.Num() > 0;
}

bool UImageComposerLibrary::ComposeSideBySidePNGs(const TArray<uint8>& LeftPNG, const TArray<uint8>& RightPNG, TArray<uint8>& OutCompositePNG, int32 Padding)
{
    OutCompositePNG.Reset();
    Padding = FMath::Max(0, Padding);

    int32 LW = 0, LH = 0, RW = 0, RH = 0;
    TArray<uint8> LRaw, RRaw;
    if (!DecodeToBGRA(LeftPNG, LRaw, LW, LH)) return false;
    if (!DecodeToBGRA(RightPNG, RRaw, RW, RH)) return false;

    const int32 OutW = LW + Padding + RW;
    const int32 OutH = FMath::Max(LH, RH);
    if ((int64)OutW * OutH * 4 > MAX_int32) return false;

    TArray<uint8> OutRaw;
    OutRaw.SetNumZeroed(OutW * OutH * 4); // padding and unused area stay transparent black

    for (int32 Y = 0; Y < OutH; ++Y)
    {
        uint8* OutRow = &OutRaw[Y * OutW * 4];
        if (Y < LH)
        {
            FMemory::Memcpy(OutRow, &LRaw[Y * LW * 4], LW * 4);
        }
        if (Y < RH)
        {
            FMemory::Memcpy(OutRow + (LW + Padding) * 4, &RRaw[Y * RW * 4], RW * 4);
        }
    }

    return EncodeBGRAToPNG(OutRaw, OutW, OutH, OutCompositePNG);
}
