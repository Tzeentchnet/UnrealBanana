# Changelog

## v0.3.0 — Nano Banana 3, model registry, UE 5.8

Implements the v0.2.1 stabilization items from the
[2026-12-09 audit](docs/roadmap.md#audit-2026-12-09) and the core of the
v0.3.0 milestone in the [Roadmap](docs/roadmap.md).
Audit ids are cited inline. Not yet verified against the live vendor APIs.

### Breaking / behaviour changes
- `EngineVersion` is now **5.8.0**.
- `FNanoBananaImageResult.PngBytes` is renamed `ImageBytes` (it holds whatever
  format the vendor returned) and gains `MimeType` (M6). A CoreRedirect in
  `Config/DefaultUnrealBanana.ini` keeps saved Blueprints working.
- `FNanoBananaRequest` now defaults to `Vendor = Auto` (first vendor with a
  key) and `Model = Default` (Project Settings, Nano Banana 3 out of the box)
  (M4, L7).
- API keys move to per-user `UNanoBananaUserSettings`
  (`EditorPerProjectUserSettings`). Keys found in `DefaultGame.ini` are moved
  on editor start and removed from that file (H1).
- `OutputDirectory` is resolved against the project directory, not the
  binaries directory.
- `OptionalMask` now fails validation instead of being silently ignored.
  `NegativePrompt` is deprecated and folded into the prompt as "Avoid: ..."
  on every vendor (M13).
- Saved files are named `NanoBanana_<timestamp>_<id>_Result[_NN].<ext>`, with
  millisecond timestamps, a unique id, and the extension of the actual image
  format (M7).

### New
- **Model registry** (`NanoBananaModelRegistry.h`): one table of vendor ids
  and capabilities per model, `Auto` / `Default` resolution, and
  `ValidateRequest`, which fails unsupported combinations before any HTTP
  call. Blueprint library `UNanoBananaModelLibrary` (L1).
- Models: **Nano Banana 3**, Nano Banana 2.1, Nano Banana 2 Lite; current
  GA ids for the rest. The original Nano Banana is marked deprecated (C5).
- Request fields: `ThinkingLevel`, `bTransparentBackground`; aspect ratios
  5:4, 4:5, 4:1, 1:4, 8:1, 1:8 and `MatchInput`; resolution 8K. Resolutions
  are gated per model (M12).
- `NumImages` fans out over several calls where a vendor returns one image
  per call (H5).
- Native (`...Native`) delegates on the async action for C++ and Slate (C1).
- `CaptureViewportNative` (C++) in `ViewportCapture`.
- Widget `GenerateFromPrompt` (text only) and `IsGenerating` (M10).
- Editor window: Cancel button, Generate disabled while running, cancel on
  close, multi-line prompt (L5).
- `LogNanoBanana` log category (L6).
- **Google Interactions transport** (`FGoogleInteractionsProvider`):
  Nano Banana 3 and 2.1 on Google go through `POST /v1beta/interactions`
  (`Api-Revision: 2026-05-20`), chosen per model by the registry's new
  `GoogleApi` field. Transparent backgrounds now work on Google for NB3.
  In-progress interactions are polled. Other Google models stay on
  `generateContent`.
- `ThinkingLevel` gains `Medium` (NB3 / NB 2.1 on Google only; appended to
  the enum, so existing values keep their names).

### Fixed
- Editor module compiles again (C1).
- Google: `imageConfig` inside `generationConfig` (C2); one `inlineData` per
  reference (H4); no `candidateCount` (H5); key in the `x-goog-api-key`
  header, not the URL (M11); safety blocks and finish reasons reported.
- FAL: `/edit` slug when there are references (C3); the sync-to-queue
  fallback keeps the same model and doesn't start a duplicate job after a
  read timeout (H3); queue polling through the returned `status_url` /
  `response_url` (M3).
- Replicate: model-scoped predictions endpoint (C4); current input schema
  (`image_input`, `resolution`, `output_format`) (M2); no token sent to the
  output CDN (L2).
- References: compressed textures are read through a GPU copy, and an
  unreadable reference fails the request instead of being dropped (H2).
- The async action can no longer be garbage-collected mid-request in the
  editor, and all callbacks run on the game thread (H6).
- `JsonResponseScanner` uses `TryGetObjectField` and skips `thought` parts
  (M1).
- Composites are built whenever there is a reference image (M5), from any
  image format (M6).
- Viewport capture uses the world context's viewport and removes its handler
  after the capture or a timeout (M8).
- Every submit, poll, result fetch and download has a timeout, and
  `Cancel()` aborts downloads too (M9). Downloads run in parallel through one
  downloader shared by FAL and Replicate (L2).
- Widget: starting again cancels the previous run; no duplicate Cancel
  binding (M10). `TObjectPtr` members and exported capture result (L4).
- Dead code removed (L3). `PollLoop.cpp`: added a missing include.
- Packaged builds now include `Config/` (with the CoreRedirects), `docs/`,
  `README.md`, `Changelog.md` and `LICENSE`; `FilterPlugin.ini` listed none
  of them, so `BuildPlugin` left them out.

### Tests and docs
- Request-builder tests parse the JSON and assert fields by path, including
  fields that must be absent (H7). New registry, settings and image-composer
  tests; the `2 + 2 == 4` smoke test is gone.
- README, Design and Roadmap updated; stale v0.1 README removed (D1–D4).

### Audits
- [Audit (2026-12-09)](docs/roadmap.md#audit-2026-12-09), now a section of
  the roadmap: findings C1–C5, H1–H7, M1–M13, L1–L7 and D1–D4. All are
  addressed in code. The UE 5.8.4 build is clean and the 20 automation tests
  pass; CI and live-API smoke tests are still open.

### Docs
- New `docs/` folder: overview, providers, usage notes. Design, Roadmap and
  Audit moved there; the audit is now part of `docs/roadmap.md`.

## v0.2.0 — Multi-vendor support (UE 5.7)

Major rewrite. Adds Google Gemini, FAL.ai, and Replicate as first-class vendors;
adds Nano Banana 2 / Nano Banana Pro model tiers; introduces an editor toolbar
window; reorganizes the bridge module into provider/HTTP folders.

### Plugin manifest / build
- `UnrealBanana.uplugin` — bumped to **v0.2.0**, `EngineVersion: 5.7.0`,
  registered new `UnrealBananaEditor` module.
- `Source/NanoBananaBridge/NanoBananaBridge.Build.cs` — added `DeveloperSettings`
  public dependency and `PrivateIncludePaths` so nested `Providers/`, `Http/`,
  and `Tests/` folders resolve cleanly.
- `Source/UIProgress/UIProgress.Build.cs` — added `DeveloperSettings` private
  dependency.

### New: types & settings
- `Source/NanoBananaBridge/Public/NanoBananaTypes.h` + `Private/NanoBananaTypes.cpp`
  — `ENanoBananaVendor`, `ENanoBananaModel`, aspect / resolution / output-format
  enums, `FNanoBananaRequest`, `FNanoBananaReferenceImage`,
  `FNanoBananaImageResult`, plus `FNanoBananaTypeUtils` helpers.
- `Source/NanoBananaBridge/Public/NanoBananaSettings.h` + `Private/NanoBananaSettings.cpp`
  — fully rewritten `UNanoBananaSettings`. Per-vendor structs
  (`FGoogleVendorConfig`, `FFalVendorConfig`, `FReplicateVendorConfig`),
  defaults, `GetEffectiveApiKey()` with env-var fallback
  (`GEMINI_API_KEY` / `GOOGLE_API_KEY`, `FAL_KEY`, `REPLICATE_API_TOKEN`).

### New: provider abstraction
- `Source/NanoBananaBridge/Private/Providers/IImageGenProvider.h` — interface
  `IImageGenProvider` plus `FProviderCallbacks` (lambda callbacks for progress,
  success, failure, request-built).
- `Source/NanoBananaBridge/Private/Providers/ProviderFactory.h` / `.cpp` —
  `FProviderFactory::Make(ENanoBananaVendor)` factory.
- `Source/NanoBananaBridge/Private/Providers/Google/GoogleGeminiProvider.h` / `.cpp`
  — Gemini `:generateContent` endpoint, `inlineData` reference images, static
  helpers `ResolveModelId` / `BuildEndpointUrl` / `BuildRequestJson`.
- `Source/NanoBananaBridge/Private/Providers/Fal/FalAiProvider.h` / `.cpp` — sync
  `fal.run/{slug}` first, falls back to `queue.fal.run/{slug}` on timeout / 5xx
  (skips fallback on 401 / 403 / 422), polls `/requests/{id}/status`, fetches
  result JSON, then parallel image-URL downloads.
- `Source/NanoBananaBridge/Private/Providers/Replicate/ReplicateProvider.h` / `.cpp`
  — POST `/v1/predictions` with `Prefer: wait`, polls `urls.get` if non-terminal.
  Optional version-hash override per model.

### New: shared HTTP utilities
- `Source/NanoBananaBridge/Private/Http/Base64Image.h` / `.cpp` — texture /
  render-target / file-path → PNG, data-URI builder, MIME sniffer (PNG / JPEG /
  WebP).
- `Source/NanoBananaBridge/Private/Http/JsonResponseScanner.h` / `.cpp` —
  recursive scanner for `inline_data` / `inlineData` / `b64_json` / `bytesBase64`
  fields in arbitrary JSON responses.
- `Source/NanoBananaBridge/Private/Http/PollLoop.h` / `.cpp` — `FPollLoop`
  (`TSharedFromThis`) with caller-supplied request factory and decision
  function; `FTSTicker`-driven exponential backoff.

### Rewritten: async action
- `Source/NanoBananaBridge/Public/NanoBananaBridgeAsyncAction.h` +
  `Private/NanoBananaBridgeAsyncAction.cpp` — new factories `GenerateImage(Request)`
  and `CaptureViewportAndGenerate(prompt, vendor, model, ...)`. Multi-image
  `OnCompleted(TArray<FNanoBananaImageResult>, CompositePath)`. `Cancel()` API.
  When `bSaveDebugRequestResponse` is on, dumps `Saved/NanoBanana/Debug/*_request.json`
  and `*_response.json`.

### Rewritten: UMG widget base
- `Source/UIProgress/Public/NanoBananaWidgetBase.h` +
  `Private/NanoBananaWidgetBase.cpp` — added `UComboBoxString* VendorCombo` and
  `ModelCombo`, `UButton* CancelButton`, `CancelGeneration()`, multi-image
  `OnCompleted` BlueprintImplementableEvent. Combos auto-populate in
  `NativeConstruct`.

### New: editor module
- `Source/UnrealBananaEditor/UnrealBananaEditor.Build.cs`
- `Source/UnrealBananaEditor/Public/UnrealBananaEditorModule.h` +
  `Private/UnrealBananaEditorModule.cpp` — registers a Tools menu entry
  (`LevelEditor.MainMenu.Tools` → "Generate from Viewport (Nano Banana)").
- `Source/UnrealBananaEditor/Private/SGenerateFromViewportWindow.h` / `.cpp` —
  Slate window with prompt text box, vendor / model `SComboBox`, Generate /
  Close. Uses `CaptureViewportAndGenerate` when a `GameViewport` exists,
  otherwise falls back to text-only `GenerateImage`. Reports completion via
  `FNotificationInfo`.

### Tests
- `Source/NanoBananaBridge/Private/Tests/Providers/Providers_RequestBuilder_Tests.cpp`
  — 9 automation tests covering the static request builders for all three
  providers (`UnrealBanana.Providers.*`).
- `Source/NanoBananaBridge/Private/Tests/Settings_EnvFallback_Test.cpp` —
  env-var fallback test (`UnrealBanana.Settings.EnvVarFallback`) using an
  `FScopedEnv` RAII helper around `FPlatformMisc::SetEnvironmentVar`.

### Notes
- `IHttpRequest::OnRequestProgress` is deprecated in 5.7; upload-progress
  callback removed in favor of stage-based progress.
- Provider lifetime during in-flight HTTP is preserved via
  `TSharedFromThis<IImageGenProvider, ESPMode::ThreadSafe>` + `TWeakPtr`
  lambda captures.
- Reference images use `FNanoBananaReferenceImage` (`Texture` / `RenderTarget`
  / `FilePath`) so they remain Blueprint-friendly; bytes are resolved
  internally.

## v0.1.0 — Initial release

- Single-vendor (Google Gemini 2.5 Flash via `:generateContent`).
- Modules: `ViewportCapture`, `NanoBananaBridge`, `ImageComposer`, `UIProgress`.
- Async Blueprint node `CaptureAndGenerate` + advanced variant with mask /
  size / negative prompt.
- Side-by-side composite output.
