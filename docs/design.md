# Design Overview

This Unreal Engine plugin captures the current viewport (or any prompt) and
generates images via one of three vendors — **Google Gemini**, **FAL.ai**, or
**Replicate** — through a single vendor-agnostic Blueprint surface. The code
is split into small modules with narrow responsibilities and a provider
interface that isolates per-vendor HTTP/JSON quirks from the rest of the
plugin.

> Looking for what changed recently? See [Changelog.md](../Changelog.md).
> For planned work, see [roadmap.md](roadmap.md). For user-facing docs, see [the docs index](README.md).

## Modules

- **ViewportCapture** ([Source/ViewportCapture/](../Source/ViewportCapture))
  - Public API: `UViewportCaptureLibrary`
    - `CaptureCurrentViewportToPNG(WorldContext, bShowUI, OutputPath, OnCaptured)`
    - `RenderTargetToPNG(RenderTarget, OutPNG, OutW, OutH)` and `SavePNGToDisk(PNG, AbsolutePath)`
  - Captures the game viewport of the world context via the engine screenshot
    delegate, compresses to PNG, and optionally saves to disk. The handler is
    removed after the first frame or a timeout, so it never lingers.
    `CaptureViewportNative` is the C++ (`TFunction`) form.

- **ImageComposer** ([Source/ImageComposer/](../Source/ImageComposer))
  - Public API: `UImageComposerLibrary`
    - `ComposeSideBySidePNGs(LeftPNG, RightPNG, OutCompositePNG, Padding)`
  - Decodes any `ImageWrapper` format (PNG, JPEG, WebP, ...) to BGRA,
    composites scanlines, re-encodes to PNG. Used to save an
    "input + result" comparison image.

- **NanoBananaBridge** ([Source/NanoBananaBridge/](../Source/NanoBananaBridge))
  - Public Blueprint API: `UNanoBananaBridgeAsyncAction`
    - `GenerateImage(WorldContext, Request, bAlsoSaveComposite)` — direct,
      vendor-agnostic generation from an `FNanoBananaRequest`.
    - `CaptureViewportAndGenerate(WorldContext, Prompt, Vendor, Model, bShowUI, bAlsoSaveComposite)` —
      captures the viewport, attaches it as a reference image, then submits.
    - `Cancel()` — aborts every in-flight HTTP request, poll and download.
  - Delegates: `OnProgress(Percent, Stage)`, `OnCompleted(Results, CompositePath)`,
    `OnFailed(Error)`, each mirrored by a native `...Native` delegate for C++.
  - Public types ([NanoBananaTypes.h](../Source/NanoBananaBridge/Public/NanoBananaTypes.h)):
    `ENanoBananaVendor`, `ENanoBananaModel`, `ENanoBananaAspect`,
    `ENanoBananaResolution`, `ENanoBananaOutputFormat`,
    `ENanoBananaThinkingLevel`, `FNanoBananaRequest`,
    `FNanoBananaReferenceImage`, `FNanoBananaImageResult`. Enum values are
    stored by name in Blueprint pins and config: only ever append.
  - Model registry ([NanoBananaModelRegistry.h](../Source/NanoBananaBridge/Public/NanoBananaModelRegistry.h)):
    `FNanoBananaModelInfo`, `FNanoBananaModelRegistry`, and the Blueprint
    library `UNanoBananaModelLibrary`.
  - Internal: `IImageGenProvider` + `FProviderFactory` dispatch to one of three
    provider implementations under
    [Private/Providers/](../Source/NanoBananaBridge/Private/Providers).

- **UIProgress** ([Source/UIProgress/](../Source/UIProgress))
  - `UNanoBananaWidgetBase` — abstract `UUserWidget` that auto-binds optional
    widgets (`PromptTextBox`, `ProgressBar`, `ResultImage`, `VendorCombo`,
    `ModelCombo`, `CancelButton`) and exposes `StartFromViewport`,
    `StartWithPrompt`, `CancelGeneration`, plus
    `OnStageChanged`/`OnCompleted`/`OnFailed` BlueprintImplementableEvents.

- **UnrealBananaEditor** ([Source/UnrealBananaEditor/](../Source/UnrealBananaEditor))
  - Editor-only module that adds **Tools → Generate from Viewport (Nano Banana)**
    and opens `SGenerateFromViewportWindow`, a Slate window with prompt input
    and vendor/model dropdowns that drives the same async action.

## Model registry

Models are data. `FNanoBananaModelRegistry::GetModels()` returns one
`FNanoBananaModelInfo` row per built-in model:

- display name, deprecation flag
- vendor ids: Gemini model id, FAL text-to-image slug **and** edit slug,
  Replicate `owner/model` (empty = not offered by that vendor)
- supported resolutions and aspect ratios, whether the vendor schemas take a
  resolution input at all, maximum reference images, thinking levels
- feature flags: transparency, documented Google seed, native mask
- Google endpoint (`ENanoBananaGoogleApi`): `generateContent` or
  `Interactions`. `FProviderFactory::Make(Vendor, Model)` picks the provider
  from it.

Everything that used to be a per-provider `switch` or a hardcoded UI list
reads from it: `ResolveVendorModelId` (FAL picks the edit slug whenever
there are references), the UMG and editor dropdowns, and validation.
`ResolveVendor` / `ResolveModel` turn `Auto` / `Default` into concrete values
(request, then Project Settings, then the first vendor with a key /
Nano Banana 3). `ValidateRequest` checks a resolved request against the row
and the vendor schema and returns a user-facing error before any HTTP call.
`GetMaxOutputsPerCall` (Google 1, FAL 4, Replicate 1) drives fan-out.

Adding a model is a registry row plus a test. Adding a capability (a new
input) also needs the request builders to send it.

## Provider architecture

`UNanoBananaBridgeAsyncAction` is intentionally vendor-blind. All HTTP and
JSON shape lives behind a single interface:

```cpp
class IImageGenProvider : public TSharedFromThis<IImageGenProvider, ESPMode::ThreadSafe>
{
public:
    virtual void Submit(const FProviderRequest&, const FProviderCallbacks&) = 0;
    virtual void Cancel() = 0;
};
```

`FProviderRequest` is built by the async action: the resolved and validated
request, its registry row (null for `Custom`), the vendor model id, the
encoded reference images (shared between fan-out calls), the number of
images for this call, and the API key. Request builders are static and pure
(no HTTP, no settings reads) so tests can assert the exact JSON.

`FProviderCallbacks` carries `OnProgress`, `OnSuccess(Images, RawResponse)`,
`OnFailure(Error)`, and an optional `OnRequestBuilt(RequestJson)` hook used
for debug dumps. Each `Submit()` call must invoke exactly one of
`OnSuccess`/`OnFailure`. Providers are constructed per request via
`FProviderFactory::Make(Vendor)` and held by `TSharedPtr`; in-flight HTTP
callbacks capture `TWeakPtr<This>` so a `Cancel()` or async-action teardown
cannot dangle.

Current providers ([Private/Providers/](../Source/NanoBananaBridge/Private/Providers)):

| Vendor | Class | Endpoint(s) | Async model |
|---|---|---|---|
| **Google Gemini**  | `FGoogleGeminiProvider` | `models/{id}:generateContent` on `generativelanguage.googleapis.com/v1beta`, key in `x-goog-api-key`; `generationConfig.imageConfig` / `thinkingConfig`. Used for NB2, NB2 Lite, Pro, legacy and Custom. | Synchronous response, one image per call |
| **Google Gemini (Interactions)** | `FGoogleInteractionsProvider` | `POST {base}/interactions`, key in `x-goog-api-key`, `Api-Revision: 2026-05-20`; `input[]` text/image parts, `response_format` (`aspect_ratio`, `image_size`, `mime_type`, `background`), `generation_config.thinking_level`. Used for NB3 and NB 2.1. | Synchronous response; an `in_progress` interaction is polled with `GET {base}/interactions/{id}`. Images come from `steps[type=model_output].content[type=image]`; `thought` drafts are skipped |
| **FAL.ai**         | `FFalAiProvider`        | `fal.run/{slug}` (sync) or `queue.fal.run/{slug}` (queue + poll using the returned `status_url` / `response_url`); `/edit` slug when there are references | Sync first; queue fallback only on connection errors or 5xx, never after a read timeout |
| **Replicate**      | `FReplicateProvider`    | `POST /v1/models/{owner}/{name}/predictions`, or `/v1/predictions` with `version` when pinned; optional `Prefer: wait` | Sync-wait first, then polls `urls.get` |

The Interactions transport covers text-to-image, edit with references,
transparency and thinking level. Upscale, SVG layering, masks and multi-turn
(`previous_interaction_id`) are v0.4 work. `store` is left at the vendor
default so polling and later multi-turn can retrieve the interaction. Seed is
not sent: the Interactions docs don't document it for image models.

Shared HTTP utilities live under
[Private/Http/](../Source/NanoBananaBridge/Private/Http): `Base64Image`
(reference resolution: editor source data, uncompressed mips, or a GPU copy
for compressed textures; data URIs; MIME sniffing), `JsonResponseScanner`
(JSON parse/serialize, a recursive walk that finds inline base64 images and
skips Gemini `thought` parts), `PollLoop` (cancellable ticker-driven poller),
and `ImageDownloader` (parallel, cancellable, timed result downloads that
never send auth headers to the CDN).

To add a new vendor:
1. Append it to `ENanoBananaVendor` in
   [NanoBananaTypes.h](../Source/NanoBananaBridge/Public/NanoBananaTypes.h), and
   add its id column to `FNanoBananaModelInfo` and the registry rows.
2. Implement `IImageGenProvider` under
   [Private/Providers/<Name>/](../Source/NanoBananaBridge/Private/Providers).
3. Wire it into [ProviderFactory.cpp](../Source/NanoBananaBridge/Private/Providers/ProviderFactory.cpp).
4. Add URL overrides to `UNanoBananaSettings` and the key to
   `UNanoBananaUserSettings`.
5. Add a request-builder unit test under
   [Private/Tests/Providers/](../Source/NanoBananaBridge/Private/Tests/Providers).

## Data flow

1. UI / Blueprint / editor window builds an `FNanoBananaRequest` and invokes
   either `GenerateImage` or `CaptureViewportAndGenerate`. The action roots
   itself when there is no game instance (editor tools), so it can't be
   garbage-collected mid-request.
2. `Activate()` resolves `Auto` / `Default`, validates the request against
   the registry (counting a pending viewport capture as a reference), and
   looks up the API key. Any problem fails here, before HTTP.
3. If `CaptureViewportAndGenerate`: `ViewportCapture` writes the current
   viewport to PNG and prepends it as a reference image.
4. Every reference is resolved to encoded bytes once. A reference that can't
   be read fails the request, naming its index.
5. `NumImages` is split into `ceil(N / GetMaxOutputsPerCall(Vendor))` calls.
   Each gets a fresh provider from `FProviderFactory::Make(Vendor)`; with a
   seed, call *k* uses `Seed + k`.
6. Each provider serializes its JSON, fires `OnRequestBuilt` (first call only,
   for `bSaveDebugRequestResponse`), and POSTs via `HttpModule`. FAL and
   Replicate may poll (`PollLoop`) until the job finishes or `MaxPollSeconds`
   elapses, then download the result URLs in parallel (`ImageDownloader`).
   Google returns inline base64 images.
7. When every call has succeeded, the action saves each image under
   `OutputDirectory` (relative to the project) as
   `NanoBanana_<yyyyMMdd_HHmmss_mmm>_<id>_Result[_NN].<ext>`, with the
   extension taken from the sniffed format. It imports a transient
   `UTexture2D` for each and, if there was a reference and
   `bAlsoSaveComposite` is true, writes a side-by-side composite of the
   first reference and the first result. Any failed call cancels the others
   and fails the action.
8. `OnCompleted(Results, CompositePath)` fires with all
   `FNanoBananaImageResult` entries (`Texture`, `ImageBytes`, `MimeType`,
   `SavedPath`).

## Sequence diagram

```mermaid
sequenceDiagram
    autonumber
    participant UI as Widget / Editor / BP
    participant AA as UNanoBananaBridgeAsyncAction
    participant VC as ViewportCapture
    participant PF as ProviderFactory
    participant Prov as IImageGenProvider
    participant HTTP as HttpModule
    participant IC as ImageComposer

    UI->>AA: GenerateImage(Request) / CaptureViewportAndGenerate(Prompt)
    AA->>AA: Activate()
    opt CaptureFirst mode
        AA->>VC: CaptureCurrentViewportToPNG(...)
        VC-->>AA: OnCaptured(PNG, SavedPath)
        AA->>AA: Prepend reference image
    end
    AA->>AA: Resolve Auto/Default, validate against registry
    AA->>AA: Encode references once
    AA->>PF: Make(Request.Vendor) (one per fan-out call)
    PF-->>AA: TSharedPtr<IImageGenProvider>
    AA->>Prov: Submit(ProviderRequest, Callbacks)
    Prov->>HTTP: POST request JSON
    alt Sync response with images
        HTTP-->>Prov: 200 OK (inline images / URLs)
    else Queued / async (FAL, Replicate)
        HTTP-->>Prov: 202 / job id
        loop until done or MaxPollSeconds
            Prov->>HTTP: GET status
            HTTP-->>Prov: status + (eventually) result
        end
    end
    Prov->>Prov: Scan JSON, fetch URLs, decode
    Prov-->>AA: OnSuccess(Images, RawResponse)
    AA->>AA: Merge calls, save images, build UTexture2D
    opt Reference image present and bAlsoSaveComposite
        AA->>IC: ComposeSideBySidePNGs(Reference, Result)
        IC-->>AA: Composite PNG
    end
    AA-->>UI: OnCompleted(Results, CompositePath)
```

## Configuration

`UNanoBananaUserSettings` (Project Settings → Plugins → **Nano Banana - API
Keys**, `Config=EditorPerProjectUserSettings`) holds the per-user keys:
`GoogleApiKey`, `FalApiKey`, `ReplicateApiToken`. They are never committed
or staged. Keys that older versions saved in `DefaultGame.ini` are moved
here on editor start (`UNanoBananaSettings::MigrateLegacyKeys`).

`UNanoBananaSettings` (Project Settings → Plugins → **Nano Banana / Gemini
Images**, `DefaultGame.ini`) holds project-wide defaults and vendor options:

- **Defaults** — `DefaultVendor` (`Auto`), `DefaultModel` (Nano Banana 3),
  `DefaultAspect`, `DefaultResolution`, `DefaultOutputFormat`,
  `DefaultNumImages`, `DefaultNegativePrompt` (deprecated).
- **Vendors → Google** — `BaseUrlOverride`.
- **Vendors → FAL** — `bAlwaysUseQueue`, `SyncBaseUrlOverride`,
  `QueueBaseUrlOverride`.
- **Vendors → Replicate** — `bPreferSyncWait`, `NanoBananaVersionHash`,
  `NanoBananaProVersionHash`, `BaseUrlOverride`.
- **Output** — `OutputDirectory` (default `Saved/NanoBanana`, relative to
  the project), `bSaveDebugRequestResponse`.
- **Behavior** — `RequestTimeoutSeconds` (per HTTP request),
  `MaxPollSeconds`.

`GetEffectiveApiKey(Vendor)` returns the per-user key, then a legacy
`DefaultGame.ini` key (with a warning), then the env var (`GEMINI_API_KEY` /
`GOOGLE_API_KEY`, `FAL_KEY`, `REPLICATE_API_TOKEN`). The async action is the
only caller; providers receive the key in `FProviderRequest`.

## Usage examples

### Blueprint (UMG)
- Create a Widget Blueprint subclassing `NanoBananaWidgetBase`.
- Add any subset of `PromptTextBox`, `ProgressBar`, `ResultImage`,
  `VendorCombo`, `ModelCombo`, `CancelButton` — bindings are optional.
- Call `StartFromViewport(true)` or `StartWithPrompt("a cozy living room", true)`
  from a button or `BeginPlay`.
- Implement `OnStageChanged`, `OnCompleted`, `OnFailed` for UX feedback.

### C++
```cpp
void AMyActor::RunNanoBanana()
{
    FNanoBananaRequest Req;
    Req.Prompt   = TEXT("A cozy living room, evening light");
    Req.Vendor   = ENanoBananaVendor::Auto;        // first vendor with a key
    Req.Model    = ENanoBananaModel::NanoBanana3;
    Req.Aspect   = ENanoBananaAspect::R16x9;
    Req.NumImages = 2;                              // fanned out on Google / Replicate

    FString Error;
    if (!UNanoBananaModelLibrary::ValidateRequest(Req, Error)) { /* show Error */ return; }

    auto* Action = UNanoBananaBridgeAsyncAction::GenerateImage(this, Req, /*bAlsoSaveComposite*/ false);
    Action->OnCompletedNative.AddLambda([](const TArray<FNanoBananaImageResult>& Results, const FString&) { /* ... */ });
    Action->OnFailedNative.AddLambda([](const FString& Err) { /* ... */ });
    Action->Activate();
}
```

### Editor
**Tools → Generate from Viewport (Nano Banana)** opens a Slate window with
prompt input and registry-driven vendor/model dropdowns. It holds the action
with a `TStrongObjectPtr`, binds the native delegates, disables Generate while
a request runs, offers Cancel, and cancels on close. Results land in
`OutputDirectory` and a notification reports the count.

## Error handling & telemetry

- `OnFailed(Error)` fires for validation errors, unreadable references,
  capture failures, missing API keys, HTTP non-2xx responses (with the
  vendor's error message), Gemini safety blocks / finish reasons,
  empty/malformed result payloads, timeouts, and user-initiated cancellation
  (`"Canceled"`). With fan-out, the message is prefixed `[call k/N]`.
- Every failure and completion is also logged to `LogNanoBanana`.
- Progress stages emitted via `OnProgress(Percent, Stage)` follow the rough
  pipeline: `capture` → `submit` → `poll` (when applicable) → `download` →
  `compose` → `completed`.
- When `bSaveDebugRequestResponse` is enabled, both the outgoing request
  body and the raw response are written to `OutputDirectory/Debug/` with
  timestamped filenames.

## Key files

- [UViewportCaptureLibrary](../Source/ViewportCapture/Public/ViewportCaptureLibrary.h) — viewport → PNG.
- [UImageComposerLibrary](../Source/ImageComposer/Public/ImageComposerLibrary.h) — side-by-side composite.
- [UNanoBananaBridgeAsyncAction](../Source/NanoBananaBridge/Public/NanoBananaBridgeAsyncAction.h) — public async action.
- [NanoBananaTypes.h](../Source/NanoBananaBridge/Public/NanoBananaTypes.h) — request / result / enum types.
- [UNanoBananaSettings](../Source/NanoBananaBridge/Public/NanoBananaSettings.h) — project settings.
- [NanoBananaModelRegistry.h](../Source/NanoBananaBridge/Public/NanoBananaModelRegistry.h) — model registry and validation.
- [IImageGenProvider](../Source/NanoBananaBridge/Private/Providers/IImageGenProvider.h) — provider interface.
- [FProviderFactory](../Source/NanoBananaBridge/Private/Providers/ProviderFactory.h) — provider dispatch.
- [UNanoBananaWidgetBase](../Source/UIProgress/Public/NanoBananaWidgetBase.h) — UMG base.
- [UnrealBananaEditorModule.cpp](../Source/UnrealBananaEditor/Private/UnrealBananaEditorModule.cpp) — Tools menu entry.
