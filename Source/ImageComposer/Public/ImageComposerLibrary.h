// Utilities to compose images and save to disk
#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "ImageComposerLibrary.generated.h"

UCLASS()
class IMAGECOMPOSER_API UImageComposerLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    /**
     * Compose two encoded images side by side (left, padding gap, right; top-aligned)
     * and encode the result as PNG. Inputs may be PNG, JPEG, WebP or any other format
     * the ImageWrapper module can decode, despite the function's historical name.
     */
    UFUNCTION(BlueprintCallable, Category = "Image Composer")
    static bool ComposeSideBySidePNGs(const TArray<uint8>& LeftPNG, const TArray<uint8>& RightPNG, TArray<uint8>& OutCompositePNG, int32 Padding = 8);

    /** Decode any supported encoded image to 8-bit BGRA. */
    static bool DecodeToBGRA(const TArray<uint8>& Encoded, TArray<uint8>& OutBGRA, int32& OutWidth, int32& OutHeight);
};
