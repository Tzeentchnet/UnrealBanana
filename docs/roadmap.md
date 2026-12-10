# Roadmap

Forward-looking plan for the **UnrealBanana** plugin. It isn't binding: items
may shift, drop or merge. For what shipped, see the
[Changelog](../Changelog.md). For the architecture, see [design.md](design.md).
For contributor workflow, see [AGENTS.md](../AGENTS.md).

This file also holds the [2026-12-09 audit](#audit-2026-12-09) that the
current plan is based on. Audit finding ids (C1, H2, M4, …) are cited here
and in the Changelog.

- **Current version:** v0.3.0, in progress. Everything planned for v0.2.1
  and the v0.3.0 core (registry, catalogue, validation, new parameters,
  settings, Google Interactions transport) is implemented, and every audit
  finding is addressed in code. `RunUAT BuildPlugin` on UE 5.8.4 (Editor,
  Game Development and Shipping) is clean with no warnings, and all 20
  `UnrealBanana` automation tests pass (2026-12-09). **Still open for
  v0.3.0:** the CI job and a live smoke run against each vendor. Nothing has
  been verified against the live APIs yet.
- **Engine:** targets **UE 5.8** (`EngineVersion` 5.8.0), the final planned
  UE5 release. 5.7 is no longer tested.
- **Latest model:** **Nano Banana 3** (`gemini-nano-banana-3`, GA 2026-12-08).

Effort: **S** < 1 day, **M** 1–3 days, **L** 1+ week.

---

## Guiding principles

1. **Working before wide.** No new surface until the existing paths work end
   to end against the live APIs. The audit found several "shipped" paths
   that didn't.
2. **Models are data, not code.** Adding a model should mean adding a registry
   row, not editing three `switch` statements and two UI lists.
3. **Fail loud.** Unsupported parameters, dropped references and missing keys
   produce a clear error before any HTTP request is sent. Inputs are never
   silently degraded.
4. **Blueprint-first, vendor-agnostic.** Every capability is reachable from
   Blueprint. Vendor differences stay behind `IImageGenProvider`.
5. **Keys never ship.** Credentials stay out of committed and packaged config.
   Shipping games go through a proxy.
6. **Tested against reality.** Request-builder tests assert the documented
   vendor schema. A small opt-in live smoke suite catches drift.

---

## Milestone overview

| Version | Theme | Headline | Status |
|---|---|---|---|
| **v0.2.1** | Stabilize | It compiles, and every vendor's request is accepted | Done in code, released as part of v0.3.0 |
| **v0.3.0** | Nano Banana 3 & model refresh | NB3 / NB 2.1 / NB 2 Lite, model registry, UE 5.8 | Implemented; CI and live smoke run open |
| **v0.4.0** | NB3 editing features | Masks, layers, SVG, upscale, multi-turn | Planned (transparency landed early, in v0.3.0) |
| **v0.5.0** | Robustness | Structured errors, retries, mock provider, live smoke suite | Planned (timeouts, shared HTTP and logging landed in v0.3.0) |
| **v0.6.0** | Editor UX | Works without PIE, dockable panel, previews, save as asset | Planned |
| **v0.7.0** | Blueprint power-ups | Batch, templates, apply-to-material, history | Planned |
| Later | Pipeline & platform | Vertex AI, Sequencer, cost tracking, UE6 | Exploratory |

---

## v0.2.1 — Stabilize *(done, folded into v0.3.0)*

Goal: every advertised path works with the models the plugin already listed.

v0.2.1 was never released on its own. Its fixes were made while v0.3.0 was
being developed and ship with it:

- **Build:** the editor module compiles (C1); editor-window actions stay
  alive for the whole request (H6).
- **Google:** request shape fixed (C2, H4), fan-out instead of
  `candidateCount` (H5), key in a header (M11).
- **FAL:** `/edit` endpoints for references (C3), safe queue fallback (H3),
  queue URLs taken from the response (M3), no `negative_prompt` (M13).
- **Replicate:** model-scoped predictions endpoint (C4), payload matches the
  real schema (M2), no token sent to the CDN (L2).
- **Core:** unreadable references fail the request (H2), no JSON log spam
  (M1), unique filenames (M7), composite fixed (M5, M6).
- **Security:** API keys moved to per-user config, with migration (H1).
- **Tests and docs:** request-builder tests assert the documented schemas
  (H7); README and design docs corrected (D1–D4).

Each fix is listed against its finding in
[Findings and fixes](#findings-and-fixes). Its exit criterion, a manual
smoke run against each vendor, moved to v0.3.0.

---

## v0.3.0 — Nano Banana 3 & model refresh *(headline release)*

### Model registry *(M)* — done
- `FNanoBananaModelRegistry` holds one `FNanoBananaModelInfo` row per model:
  display name, deprecation flag, vendor ids (Gemini id, FAL text-to-image
  and edit slugs, Replicate `owner/model`), Google endpoint, resolutions,
  aspect ratios, maximum references, thinking levels, and feature flags
  (transparency, documented Google seed, mask).
- Vendor id lookup, the UMG and editor dropdowns, and validation all read
  from it (L1). Blueprint access is through `UNanoBananaModelLibrary`.
- `ValidateRequest(Request, OutError)` runs before every submit and returns a
  user-facing message (covers M12 and M13).
- Images per call is a vendor property (`GetMaxOutputsPerCall`: Google 1,
  FAL 4, Replicate 1), not a per-model one.
- Flags for layers, SVG and upscale are added when v0.4 implements those
  features.

### Model catalogue *(S)* — done
New `ENanoBananaModel` values were appended. **Never reorder them**: Blueprint
pins and config store the names.

| Tier | Google | FAL | Replicate |
|---|---|---|---|
| **Nano Banana 3** *(new default)* | `gemini-nano-banana-3` | `google/nano-banana-3` · `/edit` | `google/nano-banana-3` |
| Nano Banana 2.1 | `gemini-nano-banana-2.1` | `google/nano-banana-2.1` · `/edit` | `google/nano-banana-2.1` |
| Nano Banana 2 Lite | `gemini-3.1-flash-lite-image` | *none confirmed* | `google/nano-banana-2-lite` |
| Nano Banana 2 | `gemini-3.1-flash-image` | `fal-ai/nano-banana-2` · `/edit` | `google/nano-banana-2` |
| Nano Banana Pro | `gemini-3-pro-image` | `fal-ai/nano-banana-pro` · `/edit` | `google/nano-banana-pro` |
| Nano Banana *(legacy, deprecated)* | `gemini-2.5-flash-image` | `fal-ai/nano-banana` · `/edit` | `google/nano-banana` |

`Custom` remains for anything not yet in the registry. Some NB 2.1 and NB 2
Lite capabilities are marked "unverified" in the registry and need checking
against the vendor docs.

### New request parameters *(S–M)* — done
- **Resolution:** `Res8K` (NB3 only); `Res512` limited to NB2 by validation.
- **Aspect:** `5:4`, `4:5`, `4:1`, `1:4`, `8:1`, `1:8`, and `MatchInput`.
- **`ThinkingLevel`:** `Default` / `Minimal` / `Medium` / `High`, mapped per
  vendor. Pro accepts `High` only; `Medium` is Google-only.
- **`bTransparentBackground`:** Google Interactions
  `response_format.background`, Replicate `transparent_background`. Needs PNG.
  FAL has no documented input and is rejected.
- **References:** up to 14 on current models, validated per model.
- **Negative prompt:** deprecated; folded into the prompt as `Avoid: …` for
  every vendor (M13).

### Google transport split *(M)* — done, unverified live
- **Spike result (2026-12-09, docs only):** every NB3 example uses the
  Interactions API, and the image guide doesn't mention `generateContent`.
  NB3 and NB 2.1 are routed to Interactions; the other models stay on
  `generateContent`.
- `FGoogleInteractionsProvider`: `POST /v1beta/interactions`, `Api-Revision`
  header, `steps[]` response parsing, polling while `status = in_progress`.
- The registry's `GoogleApi` field picks the transport per model.

### Settings and defaults *(S)* — done
- `DefaultVendor` and `DefaultModel` apply (M4). `Auto` vendor picks the
  first vendor with a configured key.
- Default model is **Nano Banana 3**; default vendor is `Auto` (L7).

### Engine *(S–M)*
- **Done:** baseline moved to **UE 5.8** (`EngineVersion` in the
  `.uplugin`). 5.7 is no longer tested.
- **Open:** a CI job that builds the plugin with `RunUAT BuildPlugin` on 5.8
  and runs the automation tests.

### Still open for v0.3.0
- The CI job above.
- **Live smoke run** against each vendor in four modes: text-only, one
  reference, two references, and `NumImages = 2`. Include NB3 text-to-image
  and edit on all three vendors, and an Interactions request with
  transparency.
- Check the registry values marked "unverified".

**Exit criteria.** NB3 text-to-image and edit work on all three vendors
against the live APIs. Invalid requests (for example 8K on Pro, or 15
references) fail before any HTTP call. The `.uplugin` is at `0.3.0` (done).

---

## v0.4.0 — Nano Banana 3 editing features

Capability-gated by the registry. Most of these go through the Interactions
transport on Google (`FGoogleInteractionsProvider` already exists) and
through sub-endpoints on FAL.

### Mask / inpainting, finally wired *(M)*
- `FNanoBananaRequest::OptionalMask` has existed since v0.1. Since v0.3.0 it
  fails validation instead of being silently ignored. Send it:
  - Google: `reference_type: "mask"` annotation.
  - FAL and Replicate: wherever their schema allows it.
- Add helpers: `BuildMaskFromTexture`, `BuildMaskFromRenderTarget`, and
  `CaptureViewportAndInpaint`.

### Transparent assets and object isolation *(M)*
- `bTransparentBackground` shipped in v0.3.0 (NB3 on Google and Replicate).
- Add a `GenerateSprite` node: generate with a transparent background and
  import it as a texture with alpha.
- Object segmentation: isolate a subject from a reference onto RGBA.

### Layers *(M)*
- Support NB3 layer decomposition (3–6 full-canvas layers).
- `FNanoBananaImageResult` gains `LayerIndex` and `LayerName`.
- Add `OnCompleted` overload metadata so Blueprints can tell layers apart from
  variations.

### Layered SVG *(M)*
- Support Google `task: svg_layering` and FAL `/svg-layering`. The
  Interactions parser currently skips SVG output.
- Save the `.svg` beside the PNG preview. The texture is the PNG; the SVG is a
  file artifact (UE has no runtime SVG texture).

### Upscale *(S)*
- Add an `UpscaleImage(Image, TargetResolution)` node: Google
  `task: upscale`, FAL `/upsample`.

### Multi-turn editing sessions *(M)*
- Add `UNanoBananaEditSession`: keep `previous_interaction_id` (Interactions)
  or the thought-signature history (`generateContent`).
- `Refine(Prompt)` iterates on the last result without re-uploading it.

### Reference roles *(S)*
- `FNanoBananaReferenceImage` gains `Role`: `Object` / `Character` / `Style`
  / `Base`. Validate against per-model limits.

---

## v0.5.0 — Robustness

Already done in v0.3.0: per-request timeouts and cancellable downloads (M9),
shared HTTP plumbing (`PollLoop`, `ImageDownloader`; L2), the `LogNanoBanana`
category with a per-request summary that leaves out prompts and image data
(L6), viewport capture hardening (M8), and readable messages for Gemini
safety blocks and finish reasons.

Remaining:

- **Structured errors, S.** Add
  `FNanoBananaError { Code, HttpStatus, Vendor, ProviderMessage, bRetriable }`
  and keep a string `OnFailed` for compatibility. Give Gemini
  `finishReason` / `blockReason` (safety refusals) their own error codes.
- **Retry with backoff, M.** On 408/425/429/5xx and network errors, only
  where the request is known not to have started a billed job. Configurable
  `MaxRetries` and backoff. New delegate `OnRetry(Attempt)`.
- **Mock provider and integration tests, M.** `ENanoBananaVendor::Mock`
  (dev builds only) serves canned responses, so tests can drive the full async
  action. Add parser tests over recorded real responses from each vendor.
- **Live smoke suite, S.** Opt-in automation tests
  (`UnrealBanana.Live.*`, skipped without keys) make one cheap request per
  vendor, to catch API drift.
- **Vendor-side cancel, S.** Cancel FAL queue jobs and Replicate predictions
  on `Cancel()`, so a cancelled request stops being billed.
- **Rate limiting, S.** A per-vendor token bucket.

---

## v0.6.0 — Editor UX

The editor window gained Cancel, a disabled Generate button while running,
and cancel-on-close in v0.3.0 (L5). Remaining:

- **Generate without PIE, M.** Capture the active *editor* viewport
  (`FLevelEditorViewportClient` and a `USceneCaptureComponent2D` at its camera).
- **Dockable panel, M.** Replace the window with a nomad tab:
  - prompt, model selector, and registry-driven parameters
  - reference-image tray with drag-and-drop from disk and the Content Browser
  - live progress and Cancel
  - result preview
- **Save as asset, S.** Import results as a `UTexture2D` `.uasset`, with
  generation metadata kept in asset user data.
- **Content Browser action, S.** Right-click a texture and choose
  "Edit with Nano Banana…" to open the panel with that texture as the
  reference.
- **Result gallery, M.** Browse past generations (backed by v0.7 history).
  Filter by model, prompt or date; re-run or refine.

---

## v0.7.0 — Blueprint power-ups

Carried over from the previous roadmap and re-scoped against the registry:

- **Batch & variations, M:** `BatchGenerateImages(Requests, MaxConcurrency)`
  and `GenerateVariations(Base, Count)`.
- **Image-to-image wrappers, S:** `GenerateFromTexture`,
  `GenerateFromRenderTarget`, `GenerateFromCameraActor`.
- **Result utilities, S:** `ApplyResultToMaterialInstance`,
  `ApplyResultToMeshComponent`, and `SaveResultAsAsset` (editor only).
- **Prompt templates, S:** `FormatPrompt(Template, Params)` with `{key}`
  substitution, plus a `UNanoBananaPromptAsset` data asset.
- **Async lifecycle, S:** `GetElapsedSeconds` and `GetCurrentStage`
  (`IsRunning` shipped in v0.3.0).
- **Runtime overrides, S:** `SetRuntimeEndpoint` / `SetRuntimeAuthToken` for
  proxy-backed shipping titles. Raw vendor keys at runtime are not offered.
- **History subsystem, M:** `UNanoBananaHistorySubsystem`, which persists
  thumbnails and metadata under `Saved/NanoBanana/History/`.
- **Widget base, S:** optional `AspectCombo`, `ResolutionCombo`,
  `ThinkingCombo`, `NumImages`, and a `HistoryList` binding. (The text-only
  `GenerateFromPrompt` split shipped in v0.3.0, M10.)

---

## Later / exploratory

Promote an item into a milestone when it has a concrete use case:

- **Vertex AI vendor:** OAuth / service account, `locations/global`,
  `outputUriPrefix` to GCS. For studios on Google Cloud.
- **Proxy reference server:** a minimal sample server so shipping games never
  hold vendor keys.
- **Search grounding:** Google search tool / FAL `enable_web_search`, opt-in.
- **Video-to-image:** FAL `google/nano-banana-3/video-to-image`, using
  Sequencer or recorded frames as input.
- **Sequencer track:** keyed prompts with bake-to-image-sequence.
- **Cost tracking:** a per-model token or price table in the registry, an
  `EstimateCost` node and a running session total.
- **UE6 readiness:** UE6 Early Access is expected end of 2027. Keep engine
  touchpoints (capture, texture import, editor UI) isolated so the port stays
  small. Reconsider merging `ImageComposer` into `ViewportCapture` then.
- Localization of editor and widget strings.

---

## Non-goals

- General-purpose LLM chat or function-calling clients.
- Audio or video *generation* as a first-class surface. The plugin is
  image-only; video *input* for image generation is in scope.
- On-device or local inference.
- Shipping vendor API keys inside packaged game clients.
- Replacing the engine's render pipeline or texture streaming.

---

## Carry-over from the previous roadmap (2026-04-18)

| Previous item | Now |
|---|---|
| Inpainting / mask end-to-end | v0.4: NB3 masks |
| Batch & variations | v0.7 |
| Image-to-image ergonomics | v0.7; editor capture without PIE moved to v0.6 |
| Result utilities | v0.7; save as asset also in v0.6 |
| Prompt templating / prompt asset | v0.7 |
| Async lifecycle parity | v0.7, with `OnRetry` in v0.5 |
| Settings as Blueprint / runtime override | v0.7, re-scoped to proxy endpoint and token, not raw keys |
| History subsystem / gallery | v0.7 subsystem, v0.6 gallery |
| Widget base improvements | v0.7 |
| Structured errors, retry, rate limiting, mock tests | v0.5 |
| Telemetry hooks | Folded into the `LogNanoBanana` log category (v0.3.0) |
| Replicate webhooks | Dropped. Editors and games can't receive inbound webhooks without a server, so this belongs with the proxy sample. |
| Decouple editor from PIE, asset action, drag-drop, gallery | v0.6 |
| Sequencer, cost estimator | Later |
| Niagara helpers, material function library | Dropped. Covered by the generic apply-to-material utilities. |

---

## Audit (2026-12-09)

Audit of **UnrealBanana v0.2.0** (UE 5.7 target) against the Nano Banana
model family and vendor APIs as documented on 2026-12-09. It set the plan
above. Every finding has since been addressed in code (v0.3.0, unreleased);
none of the fixes has been verified against the live APIs yet.

**Method.** Full read of every source file (~3.7k lines, 5 modules), the
docs and the tests; vendor API docs checked on 2026-12-09. Nothing was
compiled or run during the audit. Findings were tagged **[code]** (follows
from the source), **[docs]** (conflicts with vendor documentation) or
**[verify]** (needs a build or a live request to confirm).

Severity: **Critical** (broken at the time) · **High** · **Medium** ·
**Low** · **Docs**.

**Summary at the time.** The architecture was sound: a vendor-agnostic async
action over a small provider interface, pure request builders, and
weak-pointer-safe HTTP callbacks. The contents were out of date and several
"shipped" paths were broken:

1. The editor module didn't compile.
2. All three providers sent requests the vendors rejected or mishandled.
3. The model catalogue was a generation behind (no NB3, stale `-preview`
   ids).
4. API keys were saved to the committed, packaged `Config/DefaultGame.ini`.
5. The unit tests asserted the buggy payloads, so they passed while the
   requests failed.

### Vendor landscape (2026-12-09)

The model registry's values come from this section. Update both when the
vendors change their docs.

**Google (Gemini Developer API / Vertex AI)**

| Marketing name | Model id | Notes |
|---|---|---|
| **Nano Banana 3** | `gemini-nano-banana-3` | GA 2026-12-08. Paid tier only. Up to **8K**, 14 reference images, thinking levels, masks, layers, layered SVG, transparent output, upsampling. Vertex: `locations/global` only. |
| Nano Banana 2.1 | `gemini-nano-banana-2.1` | GA. |
| Nano Banana 2 Lite | `gemini-3.1-flash-lite-image` | Fastest and cheapest. Weak at multi-reference and multi-turn. |
| Nano Banana 2 | `gemini-3.1-flash-image` | "Previous generation". Only model with 512px (0.5K). |
| Nano Banana Pro | `gemini-3-pro-image` | GA. Thinking level `HIGH` only. |
| Nano Banana (legacy) | `gemini-2.5-flash-image` | "Legacy"; Google recommends migrating to NB 2 Lite. |

The `-preview` ids (`gemini-3.1-flash-image-preview`,
`gemini-3-pro-image-preview`) are no longer listed; the plugin now uses the
GA ids.

- **API surface.** Google's AI Studio image docs show only the
  **Interactions API** (`POST /v1beta/interactions`, `x-goog-api-key`
  header, `Api-Revision: 2026-05-20`). NB3 features (`task: upscale |
  svg_layering`, `response_format.background: transparent`, mask and
  base-image annotations, `previous_interaction_id` for multi-turn) are
  documented there. Vertex AI still documents `generateContent` for NB3 with
  `generationConfig.imageConfig`. **[verify]** whether the Developer API's
  `generateContent` accepts NB3; the plugin sidesteps this by sending NB3 and
  NB 2.1 to Interactions.
- NB3 docs mention neither `seed` nor `candidateCount`, so several images per
  request are made by fan-out.

**FAL.ai**

- Newer models live in the **`google/` namespace**: `google/nano-banana-3`,
  `google/nano-banana-3/edit`, `/upsample`, `/svg-layering`,
  `/video-to-image`; `google/nano-banana-2.1[/edit]`. Older ones stay under
  `fal-ai/` (`fal-ai/nano-banana[/edit]`, `fal-ai/nano-banana-2[/edit]`,
  `fal-ai/nano-banana-pro[/edit]`). There is no `fal-ai/nano-banana-3` (404).
- **Text-to-image and edit are separate endpoints.** Text-to-image endpoints
  have no `image_urls` input.
- Inputs: `prompt`, `image_urls`, `num_images` (1–4), `seed`, `aspect_ratio`
  (incl. `auto`, `5:4`, `4:5`, `4:1`, `1:4`, `8:1`, `1:8`), `resolution`,
  `output_format`, `safety_tolerance`, `sync_mode`, `thinking_level`,
  `system_prompt`, `enable_web_search`. **There is no `negative_prompt`.**

**Replicate**

- Official models: `google/nano-banana-3`, `nano-banana-2.1`,
  `nano-banana-2-lite`, `nano-banana-2`, `nano-banana-pro`, `nano-banana`.
- `POST /v1/predictions` requires **`version`** (which may be
  `owner/model`); it has no `model` body field. Official models can also use
  `POST /v1/models/{owner}/{name}/predictions`.
- NB3 inputs: `prompt`, `image_input`, `aspect_ratio` (default
  `match_input_image`), `resolution` (`1K`–`8K`), `transparent_background`,
  `thinking_level` (`high`/`minimal`), `output_format` (`jpg`/`png`). No
  `width`/`height`/`num_outputs`/`seed`/`negative_prompt`.

**Engine.** UE **5.8** shipped June 2026 and is Epic's last planned UE5
release; UE6 Early Access is targeted for end of 2027. The plugin moved from
5.7 to 5.8 in v0.3.0.

### Findings and fixes

All fixes below are in v0.3.0 (unreleased). File and line references from
the original audit are omitted because the code has since changed.

**Critical**

| # | Finding (v0.2.0) | Tag | Fix |
|---|---|---|---|
| C1 | Editor module didn't compile: `AddLambda` on dynamic multicast delegates. | [code] | Native `…Native` delegates on the async action; the editor window binds those. |
| C2 | Gemini `imageConfig` sent at the JSON root, so any non-Auto aspect or resolution got HTTP 400. | [docs] | `imageConfig` and `thinkingConfig` sent inside `generationConfig`. |
| C3 | FAL reference images went to text-to-image slugs and were silently dropped. | [docs] | The `/edit` slug is used whenever there are references. |
| C4 | Replicate sent a `model` field that `/v1/predictions` doesn't accept. | [docs] | Model-scoped `/v1/models/{owner}/{name}/predictions`; `/v1/predictions` with `version` only when pinned. |
| C5 | Stale `-preview` model ids; NB3, NB 2.1 and NB 2 Lite missing; Replicate NB2 mapped to `google/nano-banana`. | [docs] | GA ids and new models in the registry. |

**High**

| # | Finding (v0.2.0) | Tag | Fix |
|---|---|---|---|
| H1 | API keys saved to `Config/DefaultGame.ini`, which is committed and packaged. | [code] | Keys in per-user `UNanoBananaUserSettings`; existing keys migrated on editor start, with a warning. |
| H2 | References that failed to encode (most compressed textures) were silently skipped. | [code] | Editor source data or a GPU copy for compressed textures; an unreadable reference fails the request. |
| H3 | FAL sync→queue fallback could switch models, and could bill one job twice. | [code] | Fallback keeps the resolved slug and only runs on connection errors or 5xx, never after a read timeout. |
| H4 | Gemini parts set `inlineData`/`inline_data` and `mimeType`/`mime_type` twice. | [verify] | One `inlineData` per reference. |
| H5 | `candidateCount > 1` sent to Gemini image models. | [verify] | Not sent; `NumImages` fans out into parallel calls. |
| H6 | Editor-window action could be garbage-collected mid-request. | [code] | The action roots itself when there is no game instance; the window holds it with `TStrongObjectPtr`. |
| H7 | Tests asserted the buggy payloads; the composer test checked `2 + 2 == 4`. | [code] | Tests parse the JSON and assert fields by path, including absent ones; real composer, registry and settings tests. |

**Medium**

| # | Finding (v0.2.0) | Tag | Fix |
|---|---|---|---|
| M1 | JSON scanner logged errors on absent keys and didn't skip `thought` parts. | [code] | `TryGetObjectField`; `thought` parts skipped. |
| M2 | Replicate payload sent inputs NB models don't accept and never sent `resolution`. | [docs] | Current schema: `image_input`, `resolution`, `output_format`. |
| M3 | FAL queue status/result URLs rebuilt from the slug, breaking `…/edit`. | [verify] | Uses the `status_url` / `response_url` the queue returns. |
| M4 | `DefaultVendor` / `DefaultModel` ignored; a Gemini-only user got "FAL: missing API key". | [code] | `Auto` vendor and `Default` model, resolved from settings. |
| M5 | Composite only built in capture mode. | [code] | Built whenever there is a reference image. |
| M6 | Composer decoded PNG only; result bytes named `PngBytes` whatever the format. | [code] | Any ImageWrapper format; `ImageBytes` + `MimeType`, with a CoreRedirect. |
| M7 | 1-second timestamps in filenames, so concurrent runs overwrote each other. | [code] | Millisecond timestamp plus a unique id. |
| M8 | Viewport capture ignored the world context and could leave its screenshot handler bound. | [code] | World context's viewport; handler removed after the capture or a timeout. |
| M9 | No timeouts on queue submit, polls, fetches or downloads; downloads not cancellable. | [code] | Every request has a timeout; `Cancel()` aborts downloads too. |
| M10 | Widget `StartWithPrompt` always captured; restarting orphaned the running action; Cancel bound twice. | [code] | `GenerateFromPrompt` for text-only; restart cancels; single binding. |
| M11 | Gemini key sent in the URL query. | [docs] | `x-goog-api-key` header. |
| M12 | `0.5K` sent to every model; no 8K; missing aspect ratios and *match input*. | [docs] | Per-model resolution gating, `Res8K`, new aspects and `MatchInput`. |
| M13 | `NegativePrompt` handled differently per vendor; FAL and Replicate got an unknown field. | [docs] | Deprecated; appended as `Avoid: …` for every vendor. |

**Low**

| # | Finding (v0.2.0) | Fix |
|---|---|---|
| L1 | Vendor and model lists hardcoded in three places. | All read from the model registry. |
| L2 | Image download code duplicated; Replicate sent its token to the CDN. | Shared `ImageDownloader`; no auth header on downloads. |
| L3 | Dead code (`FPollLoop::TickPoll`, unused decode buffer). | Removed. |
| L4 | Raw `UObject` pointers; capture result not exported. | `TObjectPtr` members; exported `FViewportCaptureResult`. |
| L5 | Editor window: no Cancel, Generate not disabled, no cancel on close, no preview. | Cancel, disabled Generate and cancel-on-close added. Result preview is planned for v0.6. |
| L6 | No log category. | `LogNanoBanana`. |
| L7 | Default vendor FAL, while the README recommended Google. | Default vendor `Auto`. |

**Docs**

| # | Finding (v0.2.0) | Fix |
|---|---|---|
| D1 | The whole v0.1 README was still appended to the current one. | Removed. |
| D2 | README model table and Replicate footnote stale. | Updated from the registry. |
| D3 | Design doc described sequential downloads and an always-working composite. | Corrected. |
| D4 | Old roadmap status table marked broken paths "Shipped". | Replaced by the status snapshot below. |

### Status snapshot

| Capability | v0.2.0 (at audit) | v0.3.0 (now, unverified live) |
|---|---|---|
| Text-to-image — Google | Broken (C2) unless Aspect and Resolution were Auto | Fixed |
| Text-to-image — FAL | Worked (`negative_prompt` ignored) | Works |
| Text-to-image — Replicate | Broken without a version hash (C4) | Fixed |
| Image-to-image — Google | Blocked by C2, then H4 | Fixed |
| Image-to-image — FAL | Broken: references silently dropped (C3) | Fixed |
| Image-to-image — Replicate | Blocked by C4 | Fixed |
| Texture references | Uncompressed textures only (H2) | Any texture |
| Editor toolbar window | Didn't compile (C1) | Compiles; Cancel and cancel-on-close |
| Async action, progress, cancel | Worked; downloads not cancellable (M9) | Everything cancellable, with timeouts |
| Viewport capture | Worked in PIE / game, with caveats (M8) | Fixed |
| Composite | Capture mode and PNG only (M5, M6) | Any reference, any format |
| UMG widget base | Worked, with M10 | Fixed |
| Unit tests | Passed while asserting the wrong payloads (H7) | Assert the documented schemas; 20 tests pass |
| Mask / inpainting | Not wired | Not wired; fails validation (v0.4) |

### Structural recommendations and outcome

1. **Model registry**: one table for vendor ids, capabilities and feature
   flags, read by UI, validation and request builders. *Done (v0.3.0).*
2. **Validate before sending**: fail fast with a clear message instead of
   vendor 400s or dropped inputs. *Done (v0.3.0).*
3. **Split Google into two transports**: `generateContent` for older models,
   Interactions for NB3 features. *Done (v0.3.0); NB3-only tasks follow in
   v0.4.*
4. **Shared HTTP plumbing**: downloads, timeouts and cancellation in
   `Private/Http/`. *Done (v0.3.0); retry is v0.5.*
5. **Secrets out of `DefaultGame.ini`**: per-user config, env-var fallback,
   warning for packaged keys, proxy documented for shipping games. *Done
   (v0.3.0).*
6. **Module layout**: keep the five modules; merging `ImageComposer` into
   `ViewportCapture` would need CoreRedirects for little gain. *Revisit for
   UE6 (see Later).*
7. **Docs**: remove the v0.1 README tail, describe the registry and both
   Google transports, note the audit in the Changelog. *Done.*

### Sources

- Google Cloud — [Develop with Gemini Nano Banana 3](https://docs.cloud.google.com/gemini/platform/models/guides/gemini-nano-banana-3)
- Google AI Studio — [Nano Banana image generation](https://aistudio.google.com/docs/image-generation)
- Google Cloud — [Thought signatures](https://docs.cloud.google.com/gemini/platform/models/capabilities/thinking/thought-signatures)
- FAL — [nano-banana-pro/edit](https://fal.ai/models/fal-ai/nano-banana-pro/edit/llms.txt), [google/nano-banana-2.1/edit](https://fal.ai/models/google/nano-banana-2.1/edit/llms.txt), [google/nano-banana-3](https://fal.ai/models/google/nano-banana-3), [nano-banana API reference](https://fal.ai/docs/model-api-reference/image-generation-api/nano-banana.md)
- Replicate — [google models](https://replicate.com/google), [google/nano-banana-3](https://replicate.com/google/nano-banana-3), [HTTP API reference](https://replicate.com/docs/reference/http#predictions.create)
- Epic — [Unreal Engine 5.8 is now available](https://www.unrealengine.com/en-US/news/unreal-engine-5-8-is-now-available)

---

## Contribution notes

- Follow [AGENTS.md](../AGENTS.md). Bump the `.uplugin` version with each
  milestone.
- **Adding a model** means adding a registry row plus a request-builder test.
  It should not need provider code unless the model adds a new capability.
  Record where the values came from in the
  [vendor landscape](#vendor-landscape-2026-12-09).
- **Adding a vendor** means implementing `IImageGenProvider`, registering it
  in `FProviderFactory`, adding registry ids, and adding tests under
  `Source/NanoBananaBridge/Private/Tests/Providers/`. See
  [design.md](design.md#provider-architecture).
- Request builders stay pure (no HTTP, no settings reads) so they remain
  testable.
- Open a GitHub Issue for feature requests rather than editing this file.

---

*Last updated: 2026-12-09.*
