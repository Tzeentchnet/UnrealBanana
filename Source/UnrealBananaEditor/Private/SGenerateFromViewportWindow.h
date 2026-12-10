// Slate window: prompt + vendor/model dropdowns + Generate / Cancel.
// While PIE runs, the game viewport is captured and sent as a reference image;
// otherwise the request is text-only.
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "UObject/StrongObjectPtr.h"
#include "NanoBananaTypes.h"
#include "NanoBananaBridgeAsyncAction.h"

class SWindow;
class SMultiLineEditableTextBox;
class STextBlock;

class SGenerateFromViewportWindow : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SGenerateFromViewportWindow) {}
        SLATE_ARGUMENT(TSharedPtr<SWindow>, ParentWindow)
    SLATE_END_ARGS()

    void Construct(const FArguments& InArgs);
    virtual ~SGenerateFromViewportWindow() override;

    /** Cancel any running request without updating the UI (window closing). */
    void CancelSilently();

private:
    FReply OnGenerateClicked();
    FReply OnCancelClicked();
    FReply OnCloseClicked();

    void SetStatus(const FString& Stage);
    void FinishRun();
    bool IsRunning() const { return ActiveAction.IsValid(); }

    TSharedPtr<SMultiLineEditableTextBox> PromptBox;
    TSharedPtr<STextBlock> StatusText;
    TWeakPtr<SWindow> ParentWindow;

    TArray<TSharedPtr<ENanoBananaVendor>> VendorOptions;
    TArray<TSharedPtr<ENanoBananaModel>> ModelOptions;
    ENanoBananaVendor SelectedVendor = ENanoBananaVendor::Auto;
    ENanoBananaModel  SelectedModel  = ENanoBananaModel::Default;

    /** Strong reference for the request's lifetime (the editor world has no game instance). */
    TStrongObjectPtr<UNanoBananaBridgeAsyncAction> ActiveAction;
    FDelegateHandle ProgressHandle, CompletedHandle, FailedHandle;
};
