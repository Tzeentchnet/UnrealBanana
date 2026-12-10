#include "Base64Image.h"
#include "ViewportCaptureLibrary.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "ImageUtils.h"
#include "ImageCore.h"
#include "CanvasTypes.h"
#include "CanvasItem.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Modules/ModuleManager.h"
#include "PixelFormat.h"
#include "TextureResource.h"
#include "UnrealClient.h"
#include "Misc/App.h"
#include "Misc/Base64.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

namespace NanoBanana::Image
{
    namespace
    {
        bool EncodeImageToPng(const FImageView& View, TArray<uint8>& OutPng)
        {
            TArray64<uint8> Png64;
            if (!FImageUtils::CompressImage(Png64, TEXT("png"), View) || Png64.Num() == 0)
            {
                return false;
            }
            OutPng = TArray<uint8>(Png64.GetData(), (int32)Png64.Num());
            return true;
        }

#if WITH_EDITORONLY_DATA
        bool TrySourceData(UTexture2D* Texture, TArray<uint8>& OutPng)
        {
            if (!Texture->Source.IsValid())
            {
                return false;
            }
            FImage Img;
            if (!FImageUtils::GetTexture2DSourceImage(Texture, Img))
            {
                return false;
            }
            // HDR / 16-bit sources: convert to 8-bit sRGB so PNG stays small and widely accepted.
            if (Img.Format != ERawImageFormat::BGRA8)
            {
                FImage Converted;
                Img.CopyTo(Converted, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
                return EncodeImageToPng(Converted, OutPng);
            }
            return EncodeImageToPng(Img, OutPng);
        }
#endif

        bool TryUncompressedMip(UTexture2D* Texture, TArray<uint8>& OutPng)
        {
            FTexturePlatformData* PD = Texture->GetPlatformData();
            if (!PD || PD->Mips.Num() == 0) return false;

            const EPixelFormat Fmt = Texture->GetPixelFormat();
            if (Fmt != PF_B8G8R8A8 && Fmt != PF_R8G8B8A8) return false;

            FTexture2DMipMap& Mip = PD->Mips[0];
            if (!Mip.BulkData.IsBulkDataLoaded() || Mip.BulkData.GetBulkDataSize() <= 0) return false;

            const int32 W = Mip.SizeX;
            const int32 H = Mip.SizeY;
            const void* Data = Mip.BulkData.LockReadOnly();
            if (!Data)
            {
                Mip.BulkData.Unlock();
                return false;
            }

            IImageWrapperModule& Mod = FModuleManager::LoadModuleChecked<IImageWrapperModule>(FName("ImageWrapper"));
            TSharedPtr<IImageWrapper> Wrapper = Mod.CreateImageWrapper(EImageFormat::PNG);
            const ERGBFormat RGBFmt = (Fmt == PF_B8G8R8A8) ? ERGBFormat::BGRA : ERGBFormat::RGBA;
            const bool bSet = Wrapper.IsValid() && Wrapper->SetRaw(Data, (int64)W * (int64)H * 4, W, H, RGBFmt, 8);
            Mip.BulkData.Unlock();
            if (!bSet) return false;

            const TArray64<uint8> Png = Wrapper->GetCompressed(100);
            OutPng = TArray<uint8>(Png.GetData(), (int32)Png.Num());
            return OutPng.Num() > 0;
        }

        // Draw the texture into a transient render target and read it back. Handles
        // any GPU format (BC/ASTC/...). Uses whatever mips are resident, so force
        // full residency first.
        bool TryGpuCopy(UTexture2D* Texture, TArray<uint8>& OutPng)
        {
            const int32 W = Texture->GetSizeX();
            const int32 H = Texture->GetSizeY();
            if (W <= 0 || H <= 0 || !FApp::CanEverRender()) return false;

            Texture->SetForceMipLevelsToBeResident(30.0f);
            Texture->WaitForStreaming();

            TStrongObjectPtr<UTextureRenderTarget2D> RT(NewObject<UTextureRenderTarget2D>(GetTransientPackage()));
            RT->ClearColor = FLinearColor::Transparent;
            RT->InitCustomFormat(W, H, PF_B8G8R8A8, /*bForceLinearGamma*/ false);
            RT->UpdateResourceImmediate(true);

            FTextureRenderTargetResource* RTRes = RT->GameThread_GetRenderTargetResource();
            if (!RTRes || !Texture->GetResource()) return false;

            {
                FCanvas Canvas(RTRes, nullptr, FGameTime(), GMaxRHIFeatureLevel);
                Canvas.Clear(FLinearColor::Transparent);
                FCanvasTileItem Tile(FVector2D::ZeroVector, Texture->GetResource(), FVector2D(W, H), FLinearColor::White);
                Tile.BlendMode = SE_BLEND_Opaque;
                Canvas.DrawItem(Tile);
                Canvas.Flush_GameThread(true);
            }

            TArray<FColor> Pixels;
            if (!RTRes->ReadPixels(Pixels) || Pixels.Num() != W * H) return false;

            TArray64<uint8> Png64;
            FImageUtils::PNGCompressImageArray(W, H, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Png64);
            OutPng = TArray<uint8>(Png64.GetData(), (int32)Png64.Num());
            return OutPng.Num() > 0;
        }
    }

    bool TextureToPng(UTexture2D* Texture, TArray<uint8>& OutPng, FString& OutError)
    {
        OutPng.Reset();
        if (!Texture)
        {
            OutError = TEXT("texture is null");
            return false;
        }
#if WITH_EDITORONLY_DATA
        if (TrySourceData(Texture, OutPng)) return true;
#endif
        if (TryUncompressedMip(Texture, OutPng)) return true;
        if (TryGpuCopy(Texture, OutPng)) return true;

        OutError = FString::Printf(TEXT("couldn't read texture '%s' (format %s). Use a RenderTarget or FilePath reference instead."),
            *Texture->GetName(), GetPixelFormatString(Texture->GetPixelFormat()));
        return false;
    }

    bool RenderTargetToPng(UTextureRenderTarget2D* RT, TArray<uint8>& OutPng, bool bSRGB)
    {
        OutPng.Reset();
        if (!RT)
        {
            return false;
        }
        int32 W = 0, H = 0;
        return UViewportCaptureLibrary::RenderTargetToPNG(RT, OutPng, W, H, bSRGB);
    }

    bool ResolveReference(const FNanoBananaReferenceImage& Ref, TArray<uint8>& OutBytes, FString& OutError)
    {
        OutBytes.Reset();
        if (Ref.Texture)
        {
            return TextureToPng(Ref.Texture, OutBytes, OutError);
        }
        if (Ref.RenderTarget)
        {
            if (RenderTargetToPng(Ref.RenderTarget, OutBytes, /*bSRGB*/ true)) return true;
            OutError = FString::Printf(TEXT("couldn't read render target '%s'"), *Ref.RenderTarget->GetName());
            return false;
        }
        if (!Ref.FilePath.IsEmpty())
        {
            if (!FFileHelper::LoadFileToArray(OutBytes, *Ref.FilePath))
            {
                OutError = FString::Printf(TEXT("couldn't read file '%s'"), *Ref.FilePath);
                return false;
            }
            if (!LooksLikeImage(OutBytes))
            {
                OutError = FString::Printf(TEXT("file '%s' isn't a PNG, JPEG or WebP image"), *Ref.FilePath);
                return false;
            }
            return true;
        }
        OutError = TEXT("reference has no Texture, RenderTarget or FilePath");
        return false;
    }

    bool ResolveAllReferences(const TArray<FNanoBananaReferenceImage>& Refs, TArray<TArray<uint8>>& OutImages, FString& OutError)
    {
        OutImages.Reset();
        for (int32 i = 0; i < Refs.Num(); ++i)
        {
            TArray<uint8> Bytes;
            FString Err;
            if (!ResolveReference(Refs[i], Bytes, Err) || Bytes.Num() == 0)
            {
                OutError = FString::Printf(TEXT("Reference image %d: %s."), i, Err.IsEmpty() ? TEXT("empty") : *Err);
                return false;
            }
            OutImages.Add(MoveTemp(Bytes));
        }
        return true;
    }

    FString BytesToDataUri(const TArray<uint8>& Bytes, const FString& MimeType)
    {
        if (Bytes.Num() == 0)
        {
            return FString();
        }
        return FString::Printf(TEXT("data:%s;base64,%s"), *MimeType, *FBase64::Encode(Bytes));
    }

    bool DecodeDataUri(const FString& Uri, TArray<uint8>& OutBytes)
    {
        if (!Uri.StartsWith(TEXT("data:"), ESearchCase::IgnoreCase)) return false;
        const int32 Comma = Uri.Find(TEXT(","));
        if (Comma == INDEX_NONE) return false;
        const FString Header = Uri.Mid(5, Comma - 5);
        if (!Header.EndsWith(TEXT(";base64"), ESearchCase::IgnoreCase)) return false;
        return FBase64::Decode(Uri.RightChop(Comma + 1), OutBytes) && OutBytes.Num() > 0;
    }

    FString SniffImageMimeType(const TArray<uint8>& Bytes)
    {
        if (Bytes.Num() >= 4 && Bytes[0] == 0x89 && Bytes[1] == 0x50 && Bytes[2] == 0x4E && Bytes[3] == 0x47)
        {
            return TEXT("image/png");
        }
        if (Bytes.Num() >= 3 && Bytes[0] == 0xFF && Bytes[1] == 0xD8 && Bytes[2] == 0xFF)
        {
            return TEXT("image/jpeg");
        }
        if (Bytes.Num() >= 12 && Bytes[0] == 'R' && Bytes[1] == 'I' && Bytes[2] == 'F' && Bytes[3] == 'F'
            && Bytes[8] == 'W' && Bytes[9] == 'E' && Bytes[10] == 'B' && Bytes[11] == 'P')
        {
            return TEXT("image/webp");
        }
        return TEXT("image/png");
    }

    bool LooksLikeImage(const TArray<uint8>& Bytes)
    {
        if (Bytes.Num() < 4) return false;
        const bool bPng = Bytes[0] == 0x89 && Bytes[1] == 0x50 && Bytes[2] == 0x4E && Bytes[3] == 0x47;
        const bool bJpg = Bytes[0] == 0xFF && Bytes[1] == 0xD8 && Bytes[2] == 0xFF;
        const bool bWebp = Bytes.Num() >= 12 && Bytes[0] == 'R' && Bytes[1] == 'I' && Bytes[2] == 'F' && Bytes[3] == 'F'
            && Bytes[8] == 'W' && Bytes[9] == 'E' && Bytes[10] == 'B' && Bytes[11] == 'P';
        return bPng || bJpg || bWebp;
    }
}
