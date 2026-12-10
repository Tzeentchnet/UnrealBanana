#include "SGenerateFromViewportWindow.h"
#include "NanoBananaBridgeAsyncAction.h"
#include "NanoBananaModelRegistry.h"
#include "NanoBananaSettings.h"

#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"

#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Editor.h"
#include "Engine/GameViewportClient.h"

#define LOCTEXT_NAMESPACE "SGenerateFromViewportWindow"

namespace
{
    FText VendorText(ENanoBananaVendor V)
    {
        return StaticEnum<ENanoBananaVendor>()->GetDisplayNameTextByValue((int64)V);
    }

    FText ModelText(ENanoBananaModel M)
    {
        if (M == ENanoBananaModel::Default)
        {
            const ENanoBananaModel Resolved = FNanoBananaModelRegistry::ResolveModel(M, UNanoBananaSettings::Get().DefaultModel);
            const FNanoBananaModelInfo* Info = FNanoBananaModelRegistry::Find(Resolved);
            return FText::Format(LOCTEXT("DefaultModelFmt", "Default ({0})"),
                Info ? Info->DisplayName : FText::FromString(FNanoBananaTypeUtils::ModelToDisplayString(Resolved)));
        }
        if (const FNanoBananaModelInfo* Info = FNanoBananaModelRegistry::Find(M))
        {
            return Info->bDeprecated
                ? FText::Format(LOCTEXT("DeprecatedFmt", "{0} - deprecated"), Info->DisplayName)
                : Info->DisplayName;
        }
        return FText::FromString(FNanoBananaTypeUtils::ModelToDisplayString(M));
    }
}

void SGenerateFromViewportWindow::Construct(const FArguments& InArgs)
{
    ParentWindow = InArgs._ParentWindow;

    for (ENanoBananaVendor V : { ENanoBananaVendor::Auto, ENanoBananaVendor::Google, ENanoBananaVendor::Fal, ENanoBananaVendor::Replicate })
    {
        VendorOptions.Add(MakeShared<ENanoBananaVendor>(V));
    }
    ModelOptions.Add(MakeShared<ENanoBananaModel>(ENanoBananaModel::Default));
    for (const FNanoBananaModelInfo& Info : FNanoBananaModelRegistry::GetModels())
    {
        ModelOptions.Add(MakeShared<ENanoBananaModel>(Info.Model));
    }

    ChildSlot
    [
        SNew(SBorder).Padding(12)
        [
            SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
            [
                SNew(STextBlock).Text(LOCTEXT("PromptLabel", "Prompt"))
            ]
            + SVerticalBox::Slot().FillHeight(1.0f).Padding(0, 0, 0, 10)
            [
                SAssignNew(PromptBox, SMultiLineEditableTextBox)
                .HintText(LOCTEXT("PromptHint", "Describe the image..."))
                .AutoWrapText(true)
                .IsReadOnly_Lambda([this]() { return IsRunning(); })
            ]
            + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
            [
                SNew(SHorizontalBox)
                .IsEnabled_Lambda([this]() { return !IsRunning(); })
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
                [
                    SNew(STextBlock).Text(LOCTEXT("VendorLabel", "Vendor:"))
                ]
                + SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 16, 0)
                [
                    SNew(SComboBox<TSharedPtr<ENanoBananaVendor>>)
                    .OptionsSource(&VendorOptions)
                    .InitiallySelectedItem(VendorOptions[0])
                    .OnGenerateWidget_Lambda([](TSharedPtr<ENanoBananaVendor> Opt) { return SNew(STextBlock).Text(VendorText(*Opt)); })
                    .OnSelectionChanged_Lambda([this](TSharedPtr<ENanoBananaVendor> Opt, ESelectInfo::Type) { if (Opt.IsValid()) SelectedVendor = *Opt; })
                    [
                        SNew(STextBlock).Text_Lambda([this]() { return VendorText(SelectedVendor); })
                    ]
                ]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
                [
                    SNew(STextBlock).Text(LOCTEXT("ModelLabel", "Model:"))
                ]
                + SHorizontalBox::Slot().FillWidth(1)
                [
                    SNew(SComboBox<TSharedPtr<ENanoBananaModel>>)
                    .OptionsSource(&ModelOptions)
                    .InitiallySelectedItem(ModelOptions[0])
                    .OnGenerateWidget_Lambda([](TSharedPtr<ENanoBananaModel> Opt) { return SNew(STextBlock).Text(ModelText(*Opt)); })
                    .OnSelectionChanged_Lambda([this](TSharedPtr<ENanoBananaModel> Opt, ESelectInfo::Type) { if (Opt.IsValid()) SelectedModel = *Opt; })
                    [
                        SNew(STextBlock).Text_Lambda([this]() { return ModelText(SelectedModel); })
                    ]
                ]
            ]
            + SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
            [
                SNew(STextBlock)
                .Text_Lambda([]()
                {
                    return (GEditor && GEditor->PlayWorld)
                        ? LOCTEXT("ModeCapture", "PIE is running: the game viewport will be sent as a reference image.")
                        : LOCTEXT("ModeText", "No PIE session: text-only generation. Start PIE to send the viewport.");
                })
                .ColorAndOpacity(FSlateColor::UseSubduedForeground())
            ]
            + SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)
            [
                SAssignNew(StatusText, STextBlock)
                .Text(LOCTEXT("StatusReady", "Ready."))
                .AutoWrapText(true)
            ]
            + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0, 16, 0, 0)
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
                [
                    SNew(SButton).Text(LOCTEXT("Close", "Close"))
                    .OnClicked(this, &SGenerateFromViewportWindow::OnCloseClicked)
                ]
                + SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
                [
                    SNew(SButton).Text(LOCTEXT("Cancel", "Cancel"))
                    .IsEnabled_Lambda([this]() { return IsRunning(); })
                    .OnClicked(this, &SGenerateFromViewportWindow::OnCancelClicked)
                ]
                + SHorizontalBox::Slot().AutoWidth()
                [
                    SNew(SButton).Text(LOCTEXT("Generate", "Generate"))
                    .IsEnabled_Lambda([this]() { return !IsRunning(); })
                    .OnClicked(this, &SGenerateFromViewportWindow::OnGenerateClicked)
                ]
            ]
        ]
    ];
}

SGenerateFromViewportWindow::~SGenerateFromViewportWindow()
{
    CancelSilently();
}

void SGenerateFromViewportWindow::SetStatus(const FString& S)
{
    if (StatusText.IsValid()) StatusText->SetText(FText::FromString(S));
}

FReply SGenerateFromViewportWindow::OnGenerateClicked()
{
    if (IsRunning()) return FReply::Handled();

    const FString Prompt = PromptBox.IsValid() ? PromptBox->GetText().ToString().TrimStartAndEnd() : FString();
    if (Prompt.IsEmpty())
    {
        SetStatus(TEXT("Prompt is empty."));
        return FReply::Handled();
    }

    UWorld* PlayWorld = GEditor ? GEditor->PlayWorld.Get() : nullptr;
    UWorld* EditorWorld = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;

    UNanoBananaBridgeAsyncAction* Action = nullptr;
    if (PlayWorld && PlayWorld->GetGameViewport())
    {
        Action = UNanoBananaBridgeAsyncAction::CaptureViewportAndGenerate(
            PlayWorld, Prompt, SelectedVendor, SelectedModel, /*bShowUI*/ false, /*bAlsoSaveComposite*/ true);
    }
    else
    {
        const UNanoBananaSettings& S = UNanoBananaSettings::Get();
        FNanoBananaRequest Req;
        Req.Prompt = Prompt;
        Req.Vendor = SelectedVendor;
        Req.Model = SelectedModel;
        Req.Aspect = S.DefaultAspect;
        Req.Resolution = S.DefaultResolution;
        Req.OutputFormat = S.DefaultOutputFormat;
        Req.NumImages = FMath::Clamp(S.DefaultNumImages, 1, 8);
        Req.NegativePrompt = S.DefaultNegativePrompt;
        Action = UNanoBananaBridgeAsyncAction::GenerateImage(EditorWorld, Req, /*bAlsoSaveComposite*/ false);
    }

    if (!Action)
    {
        SetStatus(TEXT("Failed to create action."));
        return FReply::Handled();
    }

    ActiveAction.Reset(Action);
    TWeakPtr<SGenerateFromViewportWindow> WeakThis = SharedThis(this);

    ProgressHandle = Action->OnProgressNative.AddLambda([WeakThis](float Pct, const FString& Stage)
    {
        if (TSharedPtr<SGenerateFromViewportWindow> Pinned = WeakThis.Pin())
        {
            Pinned->SetStatus(FString::Printf(TEXT("[%d%%] %s"), FMath::RoundToInt(Pct * 100.0f), *Stage));
        }
    });
    CompletedHandle = Action->OnCompletedNative.AddLambda([WeakThis](const TArray<FNanoBananaImageResult>& Results, const FString& CompositePath)
    {
        if (TSharedPtr<SGenerateFromViewportWindow> Pinned = WeakThis.Pin())
        {
            const FString Path = Results.Num() > 0 ? Results[0].SavedPath : FString();
            Pinned->SetStatus(FString::Printf(TEXT("Done. %d image(s). First saved to: %s"), Results.Num(), *Path));
            FNotificationInfo Info(FText::Format(LOCTEXT("DoneToast", "Nano Banana generated {0} image(s)."), Results.Num()));
            Info.ExpireDuration = 4.0f;
            FSlateNotificationManager::Get().AddNotification(Info);
            Pinned->FinishRun();
        }
    });
    FailedHandle = Action->OnFailedNative.AddLambda([WeakThis](const FString& Err)
    {
        if (TSharedPtr<SGenerateFromViewportWindow> Pinned = WeakThis.Pin())
        {
            Pinned->SetStatus(FString::Printf(TEXT("Failed: %s"), *Err));
            Pinned->FinishRun();
        }
    });

    SetStatus(TEXT("Submitting..."));
    Action->Activate();
    return FReply::Handled();
}

void SGenerateFromViewportWindow::FinishRun()
{
    if (UNanoBananaBridgeAsyncAction* Action = ActiveAction.Get())
    {
        Action->OnProgressNative.Remove(ProgressHandle);
        Action->OnCompletedNative.Remove(CompletedHandle);
        Action->OnFailedNative.Remove(FailedHandle);
    }
    ActiveAction.Reset();
}

void SGenerateFromViewportWindow::CancelSilently()
{
    TStrongObjectPtr<UNanoBananaBridgeAsyncAction> Action = ActiveAction;
    FinishRun(); // unbind first so nothing touches a closing widget
    if (Action.IsValid())
    {
        Action->Cancel();
    }
}

FReply SGenerateFromViewportWindow::OnCancelClicked()
{
    if (UNanoBananaBridgeAsyncAction* Action = ActiveAction.Get())
    {
        Action->Cancel(); // OnFailedNative("Canceled") updates the status and clears ActiveAction
    }
    return FReply::Handled();
}

FReply SGenerateFromViewportWindow::OnCloseClicked()
{
    CancelSilently();
    if (TSharedPtr<SWindow> W = ParentWindow.Pin())
    {
        FSlateApplication::Get().RequestDestroyWindow(W.ToSharedRef());
    }
    return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
