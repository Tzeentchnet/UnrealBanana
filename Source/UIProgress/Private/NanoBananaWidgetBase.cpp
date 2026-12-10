#include "NanoBananaWidgetBase.h"
#include "Components/EditableTextBox.h"
#include "Components/ProgressBar.h"
#include "Components/Image.h"
#include "Components/Button.h"
#include "Components/ComboBoxString.h"
#include "NanoBananaBridgeAsyncAction.h"
#include "NanoBananaModelRegistry.h"
#include "NanoBananaSettings.h"
#include "Engine/Texture2D.h"

#define LOCTEXT_NAMESPACE "NanoBananaWidgetBase"

void UNanoBananaWidgetBase::NativeConstruct()
{
    Super::NativeConstruct();
    PopulateCombos();
    if (CancelButton)
    {
        CancelButton->OnClicked.AddUniqueDynamic(this, &UNanoBananaWidgetBase::HandleCancelClicked);
    }
}

void UNanoBananaWidgetBase::NativeDestruct()
{
    StopActive(/*bNotify*/ false);
    Super::NativeDestruct();
}

void UNanoBananaWidgetBase::PopulateCombos()
{
    const UNanoBananaSettings& S = UNanoBananaSettings::Get();

    if (VendorCombo)
    {
        VendorCombo->ClearOptions();
        VendorOptions = { ENanoBananaVendor::Auto, ENanoBananaVendor::Google, ENanoBananaVendor::Fal, ENanoBananaVendor::Replicate };
        const UEnum* VendorEnum = StaticEnum<ENanoBananaVendor>();
        int32 Selected = 0;
        for (int32 i = 0; i < VendorOptions.Num(); ++i)
        {
            VendorCombo->AddOption(VendorEnum->GetDisplayNameTextByValue((int64)VendorOptions[i]).ToString());
            if (VendorOptions[i] == S.DefaultVendor) Selected = i;
        }
        VendorCombo->SetSelectedIndex(Selected);
    }
    if (ModelCombo)
    {
        ModelCombo->ClearOptions();
        ModelOptions.Reset();
        ModelOptions.Add(ENanoBananaModel::Default);
        ModelCombo->AddOption(LOCTEXT("DefaultModel", "Default (Project Settings)").ToString());
        for (const FNanoBananaModelInfo& Info : FNanoBananaModelRegistry::GetModels())
        {
            ModelOptions.Add(Info.Model);
            ModelCombo->AddOption(Info.DisplayName.ToString());
        }
        ModelCombo->SetSelectedIndex(0);
    }
}

ENanoBananaVendor UNanoBananaWidgetBase::GetSelectedVendor() const
{
    const int32 Index = VendorCombo ? VendorCombo->GetSelectedIndex() : INDEX_NONE;
    return VendorOptions.IsValidIndex(Index) ? VendorOptions[Index] : ENanoBananaVendor::Auto;
}

ENanoBananaModel UNanoBananaWidgetBase::GetSelectedModel() const
{
    const int32 Index = ModelCombo ? ModelCombo->GetSelectedIndex() : INDEX_NONE;
    return ModelOptions.IsValidIndex(Index) ? ModelOptions[Index] : ENanoBananaModel::Default;
}

void UNanoBananaWidgetBase::StartFromViewport(bool bShowUI)
{
    const FString Prompt = PromptTextBox ? PromptTextBox->GetText().ToString() : FString();
    StartWithPrompt(Prompt, bShowUI);
}

void UNanoBananaWidgetBase::StartWithPrompt(const FString& Prompt, bool bShowUI)
{
    StartAction(UNanoBananaBridgeAsyncAction::CaptureViewportAndGenerate(
        this, Prompt, GetSelectedVendor(), GetSelectedModel(), bShowUI, /*bAlsoSaveComposite*/ true));
}

void UNanoBananaWidgetBase::GenerateFromPrompt(const FString& Prompt)
{
    const UNanoBananaSettings& S = UNanoBananaSettings::Get();
    FNanoBananaRequest Req;
    Req.Prompt = Prompt;
    Req.Vendor = GetSelectedVendor();
    Req.Model = GetSelectedModel();
    Req.Aspect = S.DefaultAspect;
    Req.Resolution = S.DefaultResolution;
    Req.OutputFormat = S.DefaultOutputFormat;
    Req.NumImages = FMath::Clamp(S.DefaultNumImages, 1, 8);
    Req.NegativePrompt = S.DefaultNegativePrompt;
    StartAction(UNanoBananaBridgeAsyncAction::GenerateImage(this, Req, /*bAlsoSaveComposite*/ false));
}

void UNanoBananaWidgetBase::StartAction(UNanoBananaBridgeAsyncAction* Action)
{
    StopActive(/*bNotify*/ false); // never orphan an in-flight request
    ActiveAction = Action;
    if (!ActiveAction) return;
    if (ProgressBar) ProgressBar->SetPercent(0.0f);
    ActiveAction->OnProgress.AddDynamic(this, &UNanoBananaWidgetBase::HandleProgress);
    ActiveAction->OnCompleted.AddDynamic(this, &UNanoBananaWidgetBase::HandleCompleted);
    ActiveAction->OnFailed.AddDynamic(this, &UNanoBananaWidgetBase::HandleFailed);
    ActiveAction->Activate();
}

void UNanoBananaWidgetBase::CancelGeneration()
{
    StopActive(/*bNotify*/ true);
}

void UNanoBananaWidgetBase::StopActive(bool bNotify)
{
    UNanoBananaBridgeAsyncAction* Action = ActiveAction;
    ActiveAction = nullptr;
    if (!Action) return;
    if (!bNotify)
    {
        Action->OnProgress.RemoveAll(this);
        Action->OnCompleted.RemoveAll(this);
        Action->OnFailed.RemoveAll(this);
    }
    Action->Cancel();
}

bool UNanoBananaWidgetBase::IsGenerating() const
{
    return ActiveAction && ActiveAction->IsRunning();
}

void UNanoBananaWidgetBase::HandleCancelClicked()
{
    CancelGeneration();
}

void UNanoBananaWidgetBase::HandleProgress(float P, const FString& Stage)
{
    if (ProgressBar)
    {
        ProgressBar->SetPercent(P);
    }
    OnStageChanged(Stage);
}

void UNanoBananaWidgetBase::HandleCompleted(const TArray<FNanoBananaImageResult>& Results, const FString& CompositePath)
{
    if (ResultImage && Results.Num() > 0 && Results[0].Texture)
    {
        ResultImage->SetBrushFromTexture(Results[0].Texture);
    }
    ActiveAction = nullptr;
    OnCompleted(Results, CompositePath);
}

void UNanoBananaWidgetBase::HandleFailed(const FString& Error)
{
    ActiveAction = nullptr;
    OnStageChanged(FString::Printf(TEXT("Failed: %s"), *Error));
    OnFailed(Error);
}

#undef LOCTEXT_NAMESPACE
