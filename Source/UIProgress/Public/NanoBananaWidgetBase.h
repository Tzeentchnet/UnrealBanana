// Minimal widget base for prompt input, vendor/model selection, progress, cancel, and result display.
#pragma once

#include "Blueprint/UserWidget.h"
#include "NanoBananaTypes.h"
#include "NanoBananaWidgetBase.generated.h"

class UEditableTextBox;
class UProgressBar;
class UImage;
class UButton;
class UComboBoxString;
class UNanoBananaBridgeAsyncAction;

UCLASS(Abstract)
class UIPROGRESS_API UNanoBananaWidgetBase : public UUserWidget
{
    GENERATED_BODY()
public:
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UEditableTextBox> PromptTextBox = nullptr;

    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UProgressBar> ProgressBar = nullptr;

    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UImage> ResultImage = nullptr;

    /** Options: Auto + every vendor. Filled from the model registry. */
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UComboBoxString> VendorCombo = nullptr;

    /** Options: Default + every built-in model. Filled from the model registry. */
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UComboBoxString> ModelCombo = nullptr;

    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UButton> CancelButton = nullptr;

    /** Captures the viewport, then submits using PromptTextBox + the combo selections. */
    UFUNCTION(BlueprintCallable, Category="Nano Banana")
    void StartFromViewport(bool bShowUI = true);

    /** Captures the viewport, then submits the given prompt with the combo selections. */
    UFUNCTION(BlueprintCallable, Category="Nano Banana")
    void StartWithPrompt(const FString& Prompt, bool bShowUI = true);

    /** Text-only generation (no viewport capture) with the given prompt and the combo selections. */
    UFUNCTION(BlueprintCallable, Category="Nano Banana")
    void GenerateFromPrompt(const FString& Prompt);

    /** Cancels any in-flight request. */
    UFUNCTION(BlueprintCallable, Category="Nano Banana")
    void CancelGeneration();

    UFUNCTION(BlueprintPure, Category="Nano Banana")
    bool IsGenerating() const;

protected:
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;

    UFUNCTION(BlueprintImplementableEvent, Category="Nano Banana")
    void OnStageChanged(const FString& Stage);

    UFUNCTION(BlueprintImplementableEvent, Category="Nano Banana")
    void OnCompleted(const TArray<FNanoBananaImageResult>& Results, const FString& CompositePath);

    UFUNCTION(BlueprintImplementableEvent, Category="Nano Banana")
    void OnFailed(const FString& Error);

    /** Current vendor/model selections (Auto / Default when the combos are unbound). */
    ENanoBananaVendor GetSelectedVendor() const;
    ENanoBananaModel  GetSelectedModel() const;

    /** Populates the vendor/model combo boxes from the model registry. */
    void PopulateCombos();

private:
    UPROPERTY()
    TObjectPtr<UNanoBananaBridgeAsyncAction> ActiveAction;

    /** Parallel to the combo options. */
    TArray<ENanoBananaVendor> VendorOptions;
    TArray<ENanoBananaModel> ModelOptions;

    void StartAction(UNanoBananaBridgeAsyncAction* Action);
    /** Cancel the in-flight action; when !bNotify, unbind first so no Blueprint event fires. */
    void StopActive(bool bNotify);

    UFUNCTION()
    void HandleProgress(float P, const FString& Stage);

    UFUNCTION()
    void HandleCompleted(const TArray<FNanoBananaImageResult>& Results, const FString& CompositePath);

    UFUNCTION()
    void HandleFailed(const FString& Error);

    UFUNCTION()
    void HandleCancelClicked();
};
