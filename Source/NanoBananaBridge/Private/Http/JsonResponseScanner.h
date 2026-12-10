// JSON helpers: parsing, and a recursive scanner that extracts inline base64
// image payloads from vendor responses (Gemini "inlineData", "b64_json", ...).
#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

namespace NanoBanana::Json
{
    /** Parse a JSON object; returns null on invalid JSON or a non-object root. */
    TSharedPtr<FJsonObject> Parse(const FString& Body);

    /** Serialize an object to a compact string. */
    FString Serialize(const TSharedRef<FJsonObject>& Obj);

    /**
     * Walk a JSON tree, decoding base64 image fields. Objects marked
     * "thought": true (Gemini interim drafts) are skipped with their children.
     */
    void CollectInlineImages(const TSharedPtr<FJsonObject>& Root, TArray<TArray<uint8>>& OutImages);

    /** Convenience: parse a response body and collect images in one call. */
    void CollectInlineImagesFromResponseBody(const FString& Body, TArray<TArray<uint8>>& OutImages);

    /** Read a nested string by dotted path ("a.b.c"); array elements by index ("a.0.b"). */
    bool TryGetStringPath(const TSharedPtr<FJsonObject>& Root, const FString& Path, FString& Out);
}
