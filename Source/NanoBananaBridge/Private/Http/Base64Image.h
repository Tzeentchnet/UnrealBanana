// Helpers for converting reference images / render targets / textures to encoded
// image bytes and base64 / data-URI strings used in vendor request payloads.
#pragma once

#include "CoreMinimal.h"
#include "NanoBananaTypes.h"

namespace NanoBanana::Image
{
    /**
     * Encode any UTexture2D to PNG. Tries, in order: editor source data, CPU-resident
     * uncompressed mip 0, and a GPU copy through a transient render target (works for
     * compressed formats at runtime). Game thread only.
     */
    bool TextureToPng(UTexture2D* Texture, TArray<uint8>& OutPng, FString& OutError);

    /** Read a render target on the game thread and PNG-encode. */
    bool RenderTargetToPng(UTextureRenderTarget2D* RT, TArray<uint8>& OutPng, bool bSRGB = true);

    /** Resolve one reference to encoded image bytes (texture > render target > file path). */
    bool ResolveReference(const FNanoBananaReferenceImage& Ref, TArray<uint8>& OutBytes, FString& OutError);

    /** Resolve every reference. Fails on the first one that can't be read, naming its index and source. */
    bool ResolveAllReferences(const TArray<FNanoBananaReferenceImage>& Refs, TArray<TArray<uint8>>& OutImages, FString& OutError);

    /** Build a "data:image/png;base64,..." URI from encoded image bytes. */
    FString BytesToDataUri(const TArray<uint8>& Bytes, const FString& MimeType = TEXT("image/png"));

    /** Decode a "data:<mime>;base64,<payload>" URI. Returns false if it isn't a base64 data URI. */
    bool DecodeDataUri(const FString& Uri, TArray<uint8>& OutBytes);

    /** Sniff bytes (PNG/JPEG/WebP magic) and return MIME type, defaulting to image/png. */
    FString SniffImageMimeType(const TArray<uint8>& Bytes);

    /** True if the bytes start with a PNG, JPEG or WebP signature. */
    bool LooksLikeImage(const TArray<uint8>& Bytes);
}
