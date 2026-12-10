// Public types for the Nano Banana bridge: enums and request/result structs.
//
// Enum values are serialized by name in Blueprint pins and config files.
// NEVER reorder or remove values; only append.
#pragma once

#include "CoreMinimal.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "NanoBananaTypes.generated.h"

UENUM(BlueprintType)
enum class ENanoBananaVendor : uint8
{
    // Google Generative Language API (generativelanguage.googleapis.com)
    Google      UMETA(DisplayName="Google Gemini (Direct)"),
    // FAL.ai (fal.run / queue.fal.run)
    Fal         UMETA(DisplayName="FAL.ai"),
    // Replicate (api.replicate.com)
    Replicate   UMETA(DisplayName="Replicate"),
    // Project Settings DefaultVendor; if that is Auto too, the first vendor
    // with a configured key, in the order Google, FAL, Replicate.
    Auto        UMETA(DisplayName="Auto (first vendor with a key)"),
};

UENUM(BlueprintType)
enum class ENanoBananaModel : uint8
{
    // Nano Banana (legacy) — Gemini 2.5 Flash Image. Google recommends migrating to NB 2 Lite.
    NanoBanana      UMETA(DisplayName="Nano Banana (legacy)"),
    // Nano Banana 2 — Gemini 3.1 Flash Image. The only model with 0.5K output.
    NanoBanana2     UMETA(DisplayName="Nano Banana 2"),
    // Nano Banana Pro — Gemini 3 Pro Image.
    NanoBananaPro   UMETA(DisplayName="Nano Banana Pro"),
    // Use Request.CustomModelId verbatim (vendor-specific id/slug). Skips per-model validation.
    Custom          UMETA(DisplayName="Custom (use CustomModelId)"),
    // Nano Banana 3 — up to 8K, 14 references, transparency.
    NanoBanana3     UMETA(DisplayName="Nano Banana 3"),
    // Nano Banana 2.1
    NanoBanana2_1   UMETA(DisplayName="Nano Banana 2.1"),
    // Nano Banana 2 Lite — fastest/cheapest; weak at multi-reference.
    NanoBanana2Lite UMETA(DisplayName="Nano Banana 2 Lite"),
    // Project Settings DefaultModel.
    Default         UMETA(DisplayName="Default (Project Settings)"),
};

UENUM(BlueprintType)
enum class ENanoBananaAspect : uint8
{
    Auto    UMETA(DisplayName="Auto (vendor default)"),
    R1x1    UMETA(DisplayName="1:1"),
    R16x9   UMETA(DisplayName="16:9"),
    R9x16   UMETA(DisplayName="9:16"),
    R4x3    UMETA(DisplayName="4:3"),
    R3x4    UMETA(DisplayName="3:4"),
    R3x2    UMETA(DisplayName="3:2"),
    R2x3    UMETA(DisplayName="2:3"),
    R21x9   UMETA(DisplayName="21:9"),
    R5x4    UMETA(DisplayName="5:4"),
    R4x5    UMETA(DisplayName="4:5"),
    R4x1    UMETA(DisplayName="4:1"),
    R1x4    UMETA(DisplayName="1:4"),
    R8x1    UMETA(DisplayName="8:1"),
    R1x8    UMETA(DisplayName="1:8"),
    // Match the first reference image. Requires at least one reference.
    MatchInput UMETA(DisplayName="Match input image"),
};

UENUM(BlueprintType)
enum class ENanoBananaResolution : uint8
{
    Auto    UMETA(DisplayName="Auto"),
    Res512  UMETA(DisplayName="0.5K (512) - Nano Banana 2 only"),
    Res1K   UMETA(DisplayName="1K (1024)"),
    Res2K   UMETA(DisplayName="2K (2048)"),
    Res4K   UMETA(DisplayName="4K (4096)"),
    Res8K   UMETA(DisplayName="8K (8192) - Nano Banana 3 only"),
};

UENUM(BlueprintType)
enum class ENanoBananaOutputFormat : uint8
{
    PNG     UMETA(DisplayName="PNG"),
    JPEG    UMETA(DisplayName="JPEG"),
    WebP    UMETA(DisplayName="WebP"),
};

UENUM(BlueprintType)
enum class ENanoBananaThinkingLevel : uint8
{
    // Don't send a thinking level; the model decides.
    Default UMETA(DisplayName="Default"),
    Minimal UMETA(DisplayName="Minimal"),
    High    UMETA(DisplayName="High"),
    // Appended after High: never reorder, Blueprint pins and config store the names.
    Medium  UMETA(DisplayName="Medium (Nano Banana 3 / 2.1 on Google)"),
};

/**
 * One reference image input. Populate ONE of: Texture, RenderTarget, FilePath.
 * A reference that can't be read fails the request; it is never silently dropped.
 */
USTRUCT(BlueprintType)
struct NANOBANANABRIDGE_API FNanoBananaReferenceImage
{
    GENERATED_BODY()

    /** Any UTexture2D. Compressed textures are read from source data in the editor, or via a GPU copy at runtime. */
    UPROPERTY(BlueprintReadWrite, Category="Nano Banana")
    TObjectPtr<UTexture2D> Texture = nullptr;

    UPROPERTY(BlueprintReadWrite, Category="Nano Banana")
    TObjectPtr<UTextureRenderTarget2D> RenderTarget = nullptr;

    /** Absolute path to a PNG/JPEG/WebP file on disk. */
    UPROPERTY(BlueprintReadWrite, Category="Nano Banana")
    FString FilePath;
};

/**
 * Single image generation request. Vendor + Model select the backend; everything
 * else is a vendor-agnostic description of what to generate. Requests are
 * validated against the model registry before any HTTP call.
 */
USTRUCT(BlueprintType)
struct NANOBANANABRIDGE_API FNanoBananaRequest
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadWrite, Category="Nano Banana")
    FString Prompt;

    /** Auto = Project Settings default, or the first vendor with a key. */
    UPROPERTY(BlueprintReadWrite, Category="Nano Banana")
    ENanoBananaVendor Vendor = ENanoBananaVendor::Auto;

    /** Default = Project Settings DefaultModel. */
    UPROPERTY(BlueprintReadWrite, Category="Nano Banana")
    ENanoBananaModel Model = ENanoBananaModel::Default;

    /** Free-form vendor-specific model id (used when Model == Custom). Replicate accepts "owner/model" or "owner/model:version". */
    UPROPERTY(BlueprintReadWrite, Category="Nano Banana")
    FString CustomModelId;

    UPROPERTY(BlueprintReadWrite, Category="Nano Banana")
    ENanoBananaAspect Aspect = ENanoBananaAspect::Auto;

    UPROPERTY(BlueprintReadWrite, Category="Nano Banana")
    ENanoBananaResolution Resolution = ENanoBananaResolution::Res1K;

    /** Number of images. Vendors that return one image per call are fanned out into parallel calls. */
    UPROPERTY(BlueprintReadWrite, Category="Nano Banana", meta=(ClampMin="1", ClampMax="8"))
    int32 NumImages = 1;

    /**
     * DEPRECATED: no Nano Banana endpoint has a native negative prompt. When set, it is
     * appended to the prompt as "Avoid: ..." for every vendor.
     */
    UPROPERTY(BlueprintReadWrite, Category="Nano Banana", AdvancedDisplay)
    FString NegativePrompt;

    /** 0 means "vendor default / random". Best effort: sent only where the vendor schema has a seed (logged otherwise). */
    UPROPERTY(BlueprintReadWrite, Category="Nano Banana")
    int32 Seed = 0;

    UPROPERTY(BlueprintReadWrite, Category="Nano Banana")
    ENanoBananaOutputFormat OutputFormat = ENanoBananaOutputFormat::PNG;

    UPROPERTY(BlueprintReadWrite, Category="Nano Banana")
    ENanoBananaThinkingLevel ThinkingLevel = ENanoBananaThinkingLevel::Default;

    /** Generate with a transparent background (PNG only). Model- and vendor-gated. */
    UPROPERTY(BlueprintReadWrite, Category="Nano Banana")
    bool bTransparentBackground = false;

    UPROPERTY(BlueprintReadWrite, Category="Nano Banana")
    TArray<FNanoBananaReferenceImage> ReferenceImages;

    /** Inpaint/edit mask (alpha = where to edit). Not wired to any vendor yet (planned v0.4); setting it fails validation. */
    UPROPERTY(BlueprintReadWrite, Category="Nano Banana", AdvancedDisplay)
    TObjectPtr<UTextureRenderTarget2D> OptionalMask = nullptr;
};

/**
 * One generated image in the result set.
 */
USTRUCT(BlueprintType)
struct NANOBANANABRIDGE_API FNanoBananaImageResult
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="Nano Banana")
    TObjectPtr<UTexture2D> Texture = nullptr;

    /** Encoded image bytes as returned by the vendor (see MimeType). Was PngBytes before v0.3. */
    UPROPERTY(BlueprintReadOnly, Category="Nano Banana")
    TArray<uint8> ImageBytes;

    /** image/png, image/jpeg or image/webp, sniffed from ImageBytes. */
    UPROPERTY(BlueprintReadOnly, Category="Nano Banana")
    FString MimeType;

    UPROPERTY(BlueprintReadOnly, Category="Nano Banana")
    FString SavedPath;
};

/** Helpers used by providers and tests. */
struct NANOBANANABRIDGE_API FNanoBananaTypeUtils
{
    /** "16:9" etc. Auto and MatchInput return an empty string; vendors map those themselves. */
    static FString AspectToString(ENanoBananaAspect Aspect);
    /** "1K" etc. Auto returns an empty string. */
    static FString ResolutionToString(ENanoBananaResolution Res);
    static int32 ResolutionToPixels(ENanoBananaResolution Res); // 0 = auto
    static FString OutputFormatToMime(ENanoBananaOutputFormat Fmt);
    static FString OutputFormatToExt(ENanoBananaOutputFormat Fmt); // ".png" etc.
    /** ".png" / ".jpg" / ".webp" for a MIME type; ".png" when unknown. */
    static FString MimeToExt(const FString& Mime);
    /** "minimal" / "high"; empty for Default. */
    static FString ThinkingLevelToString(ENanoBananaThinkingLevel Level);
    static FString VendorToString(ENanoBananaVendor V);
    static FString ModelToDisplayString(ENanoBananaModel M);
    /** Prompt with the deprecated NegativePrompt folded in, identically for every vendor. */
    static FString BuildEffectivePrompt(const FNanoBananaRequest& Request);
};
