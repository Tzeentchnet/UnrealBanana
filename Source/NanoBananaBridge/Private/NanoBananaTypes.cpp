#include "NanoBananaTypes.h"

FString FNanoBananaTypeUtils::AspectToString(ENanoBananaAspect Aspect)
{
    switch (Aspect)
    {
    case ENanoBananaAspect::R1x1:  return TEXT("1:1");
    case ENanoBananaAspect::R16x9: return TEXT("16:9");
    case ENanoBananaAspect::R9x16: return TEXT("9:16");
    case ENanoBananaAspect::R4x3:  return TEXT("4:3");
    case ENanoBananaAspect::R3x4:  return TEXT("3:4");
    case ENanoBananaAspect::R3x2:  return TEXT("3:2");
    case ENanoBananaAspect::R2x3:  return TEXT("2:3");
    case ENanoBananaAspect::R21x9: return TEXT("21:9");
    case ENanoBananaAspect::R5x4:  return TEXT("5:4");
    case ENanoBananaAspect::R4x5:  return TEXT("4:5");
    case ENanoBananaAspect::R4x1:  return TEXT("4:1");
    case ENanoBananaAspect::R1x4:  return TEXT("1:4");
    case ENanoBananaAspect::R8x1:  return TEXT("8:1");
    case ENanoBananaAspect::R1x8:  return TEXT("1:8");
    case ENanoBananaAspect::MatchInput:
    case ENanoBananaAspect::Auto:
    default:                       return FString();
    }
}

FString FNanoBananaTypeUtils::ResolutionToString(ENanoBananaResolution Res)
{
    switch (Res)
    {
    case ENanoBananaResolution::Res512: return TEXT("0.5K");
    case ENanoBananaResolution::Res1K:  return TEXT("1K");
    case ENanoBananaResolution::Res2K:  return TEXT("2K");
    case ENanoBananaResolution::Res4K:  return TEXT("4K");
    case ENanoBananaResolution::Res8K:  return TEXT("8K");
    case ENanoBananaResolution::Auto:
    default:                            return FString();
    }
}

int32 FNanoBananaTypeUtils::ResolutionToPixels(ENanoBananaResolution Res)
{
    switch (Res)
    {
    case ENanoBananaResolution::Res512: return 512;
    case ENanoBananaResolution::Res1K:  return 1024;
    case ENanoBananaResolution::Res2K:  return 2048;
    case ENanoBananaResolution::Res4K:  return 4096;
    case ENanoBananaResolution::Res8K:  return 8192;
    case ENanoBananaResolution::Auto:
    default:                            return 0;
    }
}

FString FNanoBananaTypeUtils::OutputFormatToMime(ENanoBananaOutputFormat Fmt)
{
    switch (Fmt)
    {
    case ENanoBananaOutputFormat::JPEG: return TEXT("image/jpeg");
    case ENanoBananaOutputFormat::WebP: return TEXT("image/webp");
    case ENanoBananaOutputFormat::PNG:
    default:                            return TEXT("image/png");
    }
}

FString FNanoBananaTypeUtils::OutputFormatToExt(ENanoBananaOutputFormat Fmt)
{
    switch (Fmt)
    {
    case ENanoBananaOutputFormat::JPEG: return TEXT(".jpg");
    case ENanoBananaOutputFormat::WebP: return TEXT(".webp");
    case ENanoBananaOutputFormat::PNG:
    default:                            return TEXT(".png");
    }
}

FString FNanoBananaTypeUtils::MimeToExt(const FString& Mime)
{
    if (Mime.Equals(TEXT("image/jpeg"), ESearchCase::IgnoreCase)) return TEXT(".jpg");
    if (Mime.Equals(TEXT("image/webp"), ESearchCase::IgnoreCase)) return TEXT(".webp");
    return TEXT(".png");
}

FString FNanoBananaTypeUtils::ThinkingLevelToString(ENanoBananaThinkingLevel Level)
{
    switch (Level)
    {
    case ENanoBananaThinkingLevel::Minimal: return TEXT("minimal");
    case ENanoBananaThinkingLevel::Medium:  return TEXT("medium");
    case ENanoBananaThinkingLevel::High:    return TEXT("high");
    case ENanoBananaThinkingLevel::Default:
    default:                                return FString();
    }
}

FString FNanoBananaTypeUtils::VendorToString(ENanoBananaVendor V)
{
    switch (V)
    {
    case ENanoBananaVendor::Google:    return TEXT("Google");
    case ENanoBananaVendor::Fal:       return TEXT("Fal");
    case ENanoBananaVendor::Replicate: return TEXT("Replicate");
    case ENanoBananaVendor::Auto:      return TEXT("Auto");
    default:                           return TEXT("Unknown");
    }
}

FString FNanoBananaTypeUtils::ModelToDisplayString(ENanoBananaModel M)
{
    switch (M)
    {
    case ENanoBananaModel::NanoBanana:      return TEXT("NanoBanana");
    case ENanoBananaModel::NanoBanana2:     return TEXT("NanoBanana2");
    case ENanoBananaModel::NanoBananaPro:   return TEXT("NanoBananaPro");
    case ENanoBananaModel::Custom:          return TEXT("Custom");
    case ENanoBananaModel::NanoBanana3:     return TEXT("NanoBanana3");
    case ENanoBananaModel::NanoBanana2_1:   return TEXT("NanoBanana2_1");
    case ENanoBananaModel::NanoBanana2Lite: return TEXT("NanoBanana2Lite");
    case ENanoBananaModel::Default:         return TEXT("Default");
    default:                                return TEXT("Unknown");
    }
}

FString FNanoBananaTypeUtils::BuildEffectivePrompt(const FNanoBananaRequest& Request)
{
    if (Request.NegativePrompt.TrimStartAndEnd().IsEmpty())
    {
        return Request.Prompt;
    }
    return FString::Printf(TEXT("%s\n\nAvoid: %s"), *Request.Prompt, *Request.NegativePrompt.TrimStartAndEnd());
}
