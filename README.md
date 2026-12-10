# Unreal Banana

An Unreal Engine 5.8 plugin that turns your viewport (or any prompt) into
AI-generated images using Google's **Nano Banana** family of models. Pick
your vendor — **Google Gemini**, **FAL.ai**, or **Replicate** — drop in an
API key, and generate from Blueprint, UMG, or the editor toolbar.

> [!WARNING]
> **Experimental.** This plugin is for testing and is not recommended for
> production use yet. APIs, settings and Blueprint nodes may change between
> versions, and requests haven't been verified against the live vendor APIs.

> Looking for a list of what changed recently? See [Changelog.md](Changelog.md).

---

## Documentation

This README covers install, keys, settings and a quick start. The
[docs/](docs/README.md) folder goes further:

- [Overview](docs/overview.md): what the plugin does, the model table with
  capabilities, the modules, and what happens during one generation.
- [Providers](docs/providers.md): how each vendor is called (endpoints,
  authentication, how request fields are sent, polling, downloads, errors),
  and how to route requests through your own server.
- [Usage notes](docs/usage.md): choosing a vendor and model, reference
  images, output files, cancelling, timeouts, security, and known
  limitations.

Contributors: see [docs/design.md](docs/design.md) for the internals and
[docs/roadmap.md](docs/roadmap.md) for planned work and the latest audit.

---

## What you can do with it

- **Generate from the editor.** `Tools → Generate from Viewport (Nano Banana)`
  opens a window with a prompt box and vendor/model dropdowns.
- **Generate from Blueprint.** Async node `Capture Viewport And Generate` (or
  `Generate Image` for text-only) returns one or more images plus a saved
  side-by-side composite.
- **Use it from a UMG widget.** Inherit from `NanoBananaWidgetBase` and bind
  the optional `PromptTextBox`, `ProgressBar`, `ResultImage`, `VendorCombo`,
  `ModelCombo`, and `CancelButton` widgets — everything is auto-wired.

Supported models (the full table, with capabilities, lives in
`FNanoBananaModelRegistry`; Blueprint: `Get Available Models`):

| Model | Google | FAL.ai (text / edit) | Replicate |
|---|---|---|---|
| **Nano Banana 3** *(default)* | `gemini-nano-banana-3` | `google/nano-banana-3` · `/edit` | `google/nano-banana-3` |
| Nano Banana 2.1 | `gemini-nano-banana-2.1` | `google/nano-banana-2.1` · `/edit` | `google/nano-banana-2.1` |
| Nano Banana 2 Lite | `gemini-3.1-flash-lite-image` | — | `google/nano-banana-2-lite` |
| Nano Banana 2 | `gemini-3.1-flash-image` | `fal-ai/nano-banana-2` · `/edit` | `google/nano-banana-2` |
| Nano Banana Pro | `gemini-3-pro-image` | `fal-ai/nano-banana-pro` · `/edit` | `google/nano-banana-pro` |
| Nano Banana *(legacy)* | `gemini-2.5-flash-image` | `fal-ai/nano-banana` · `/edit` | `google/nano-banana` |

On FAL, requests with reference images go to the `/edit` endpoint
automatically. Pick **Custom** and set `CustomModelId` to target anything not
in the table (Replicate accepts `owner/model` or `owner/model:version`).

Requests are checked against the model before anything is sent: an
unsupported resolution (8K is NB3-only, 0.5K is NB2-only), aspect ratio,
reference count, thinking level or transparent background fails immediately
with a clear message. Reference images that can't be read fail the request
instead of being silently dropped. The per-model limits are listed in
[docs/overview.md](docs/overview.md#models).

---

## Install

1. Copy this folder into your project as `Plugins/UnrealBanana/`.
2. Open the project — UnrealBuildTool compiles the modules on launch.
3. Confirm the plugin is enabled in **Edit → Plugins → Project → Other**.

---

## Get your API keys

You only need the key for the vendor(s) you plan to use. They all have free
tiers.

### Google Gemini (recommended for first-time users)

1. Go to **<https://aistudio.google.com/apikey>**.
2. Sign in with a Google account, click **Create API key**, and copy the
   value (starts with `AIza...`).
3. The Gemini free tier covers casual use; image generation is metered — see
   <https://ai.google.dev/pricing>.

### FAL.ai

1. Sign up at **<https://fal.ai/dashboard>**.
2. Open **Dashboard → Keys** and click **Add key**. Copy the value (starts
   with `fal-...` or contains a `:` separator depending on the key style).
3. Pricing is per-image — see <https://fal.ai/pricing>.

### Replicate

1. Sign up at **<https://replicate.com>**.
2. Open **<https://replicate.com/account/api-tokens>** and create a token
   (starts with `r8_...`).
3. Replicate bills per second of GPU time. Pricing for the model is on its
   page, e.g. <https://replicate.com/google/nano-banana>.

---

## Configure the plugin

### API keys (per user, never committed)

Open **Edit → Project Settings → Plugins → Nano Banana - API Keys** and paste
the keys for the vendors you use. They are stored in your per-user
`Saved/Config/…/EditorPerProjectUserSettings.ini`, which is not committed and
not staged into packaged builds.

Keys that older versions saved in `Config/DefaultGame.ini` are moved there
automatically the first time the editor starts (a warning is logged; if that
file was ever committed with keys, rotate them).

Environment variables work as a fallback:

| Vendor | Environment variable(s) |
|---|---|
| Google | `GEMINI_API_KEY`, then `GOOGLE_API_KEY` |
| FAL.ai | `FAL_KEY` |
| Replicate | `REPLICATE_API_TOKEN` |

On Windows (PowerShell, persistent for the user):

```powershell
[Environment]::SetEnvironmentVariable("GEMINI_API_KEY", "AIza...", "User")
```

Shipping games should not hold vendor keys at all: point the base-URL
overrides at your own proxy server instead. See
[Routing through your own server](docs/providers.md#routing-through-your-own-server)
for what the proxy has to handle.

### Project settings

**Edit → Project Settings → Plugins → Nano Banana / Gemini Images**:

- **Defaults**
  - `Default Vendor` — used when a request says `Auto`. `Auto` here means
    the first vendor with a key, in the order Google, FAL, Replicate.
    (Default: `Auto`.)
  - `Default Model` — used when a request says `Default`. (Default:
    `Nano Banana 3`.)
  - `Default Aspect`, `Default Resolution`, `Default Output Format`,
    `Default Num Images`.
  - `Default Negative Prompt` *(deprecated)* — no vendor has a native
    negative prompt; it is appended to the prompt as `Avoid: …`.
- **Vendors → Google** — optional base-URL override.
- **Vendors → Fal** — tick `Always Use Queue` for slow jobs (4K/8K, many
  references) so the sync attempt is skipped.
- **Vendors → Replicate** — leave `Prefer Sync Wait` on for the
  lowest-latency path. The version-hash fields are optional; official models
  are called through `/v1/models/{owner}/{name}/predictions` and need none.
- **Output**
  - `Output Directory` — where saved images go. Default: `Saved/NanoBanana`
    (relative to the project directory).
  - `Save Debug Request Response` — dumps each request/response JSON to
    `Saved/NanoBanana/Debug/`.
- **Behavior**
  - `Request Timeout Seconds` — timeout for each HTTP request (sync calls,
    queue submit, polls, downloads).
  - `Max Poll Seconds` — total time spent polling a queued job.

---

## Try it

### From the editor

`Tools → Generate from Viewport (Nano Banana)` → type a prompt → pick a
vendor and model → **Generate**. If PIE is running, the game viewport is
sent as a reference image; otherwise it's a text-only generation. **Cancel**
stops a running request, and closing the window cancels it too. Outputs land
in `Saved/NanoBanana/` as `NanoBanana_<timestamp>_<id>_Result.png`.

### From Blueprint

- `Capture Viewport And Generate` — captures the viewport, sends it with
  your prompt, returns `OnCompleted(Results, CompositePath)`.
- `Generate Image` — accepts a full `Nano Banana Request` struct: prompt,
  vendor (`Auto` by default), model (`Default`), aspect (including
  `Match input image`), resolution (0.5K–8K), `Num Images` (1–8; vendors
  that return one image per call are called in parallel), thinking level,
  transparent background, and reference images (textures of any format,
  render targets or files).
- Both expose `OnProgress(Percent, Stage)`, `OnFailed(Error)`, and a
  `Cancel()` function.
- `Validate Request` checks a request without sending it; `Get Available
  Models` / `Get Model Info` expose the model registry for your own UI.
- Results carry `Image Bytes` (PNG, JPEG or WebP; see `Mime Type`), a
  transient `Texture` and the `Saved Path`. When the request had a reference
  image, a side-by-side composite is saved too.

From C++, bind the `OnProgressNative` / `OnCompletedNative` /
`OnFailedNative` delegates and call `Activate()`. The action keeps itself
alive until it finishes, including in editor tools with no game instance.

### From UMG

Create a widget that inherits from `NanoBananaWidgetBase`. Add any of these
named widgets and they'll be auto-wired:

- `PromptTextBox` — `EditableTextBox`
- `VendorCombo`, `ModelCombo` — `ComboBoxString` (auto-populated)
- `ProgressBar` — `ProgressBar`
- `ResultImage` — `Image`
- `CancelButton` — `Button`

Call `StartFromViewport` / `StartWithPrompt` (capture the viewport first)
or `GenerateFromPrompt` (text only) from your widget BP. Starting again
cancels the previous request.

---

## Modules

- **NanoBananaBridge** — vendor abstraction, settings, async action,
  HTTP/JSON utilities.
- **ViewportCapture** — async viewport-to-PNG capture, render-target
  utilities.
- **ImageComposer** — CPU-side side-by-side PNG composition.
- **UIProgress** — `NanoBananaWidgetBase` UMG glue.
- **UnrealBananaEditor** — Tools menu entry + Slate generation window
  (Editor only).

How the modules work together is described in
[docs/overview.md](docs/overview.md#what-happens-during-one-generation);
the internal design is in [docs/design.md](docs/design.md).

---

## Build the plugin standalone

From a UE 5.8 install:

```bat
Engine\Build\BatchFiles\RunUAT.bat BuildPlugin ^
  -Plugin="%CD%\UnrealBanana.uplugin" ^
  -Package="%CD%\Dist\UnrealBanana" -TargetPlatforms=Win64 -Rocket
```

Building the editor target on Windows needs the **.NET Framework 4.6+
Developer Pack / SDK** (the engine's `SwarmInterface` module requires it).

Run the tests in the editor:
`UnrealEditor.exe <Project>.uproject -ExecCmds="Automation RunTests UnrealBanana; Quit" -unattended -nullrhi`.

---

## Troubleshooting

- **"No API key configured for any vendor" / "missing API key"** — set the
  key under *Nano Banana - API Keys*, or the env var above, then restart
  the editor if you used an env var.
- **"… doesn't support resolution / aspect ratio / thinking level"** — the
  request was checked against the model and not sent. Pick another model or
  value (see the table above).
- **"Reference image N: couldn't read …"** — the reference couldn't be
  encoded. Use a render target or a file path for that image.
- **FAL "sync request didn't finish within N s"** — tick
  `Always Use Queue`, or raise `Request Timeout Seconds`. The plugin won't
  silently resubmit a job that may still be running.
- **"Gemini blocked the prompt (SAFETY)" / "finishReason IMAGE_SAFETY"** —
  the vendor refused the request; rephrase the prompt.
- **Want to inspect what was sent** — turn on `Save Debug Request Response`
  and look in `Saved/NanoBanana/Debug/`. [docs/providers.md](docs/providers.md)
  shows how each request field maps to each vendor's API.
- **Canceled, but the vendor still billed the job** — cancelling stops the
  plugin waiting; it doesn't stop a job the vendor already accepted. See
  [Usage notes → Cancelling](docs/usage.md#cancelling).

More pitfalls and tips are in [docs/usage.md](docs/usage.md).

---

## License

MIT License — Copyright (c) 2026 Kenneth Peters (Tzeentchnet). See [LICENSE](LICENSE).
