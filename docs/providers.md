# How the plugin connects to the providers

Each vendor has its own provider class under
[Source/NanoBananaBridge/Private/Providers/](../Source/NanoBananaBridge/Private/Providers).
The async action picks one with `FProviderFactory::Make(Vendor, Model)`,
hands it a validated request, the vendor's model id, the encoded reference
images and the API key, and waits for one success or failure callback.

| Vendor | Provider class | Used for |
|---|---|---|
| Google | `FGoogleInteractionsProvider` | Nano Banana 3 and 2.1 (the registry marks them as served by the Interactions API). |
| Google | `FGoogleGeminiProvider` | Nano Banana 2, 2 Lite, Pro, legacy, and Custom model ids (`generateContent`). |
| FAL.ai | `FFalAiProvider` | Every model on FAL. |
| Replicate | `FReplicateProvider` | Every model on Replicate. |

All HTTP goes through Unreal's `HttpModule`. Nothing is sent until the
request has passed validation, so a request a vendor can't accept fails
locally with a clear message instead of a vendor error.

## Behaviour shared by every vendor

- **API key lookup.** Per-user setting (*Project Settings → Plugins →
  Nano Banana - API Keys*), then a legacy key in `DefaultGame.ini` (with a
  warning), then the environment variable: `GEMINI_API_KEY` or
  `GOOGLE_API_KEY`, `FAL_KEY`, `REPLICATE_API_TOKEN`. The key is only ever
  sent in a header, never in a URL.
- **Timeouts.** Every HTTP request (submit, each poll, result fetch, each
  download) has its own timeout, `Request Timeout Seconds` (at least 5 s;
  default 60 s).
- **Polling.** When a vendor answers "still running", the plugin polls with
  backoff: first poll right away, then 1 s, growing ×1.5 up to 5 s between
  polls, until the job ends or `Max Poll Seconds` (at least 10 s; default
  240 s) have passed.
- **Downloads.** FAL and Replicate return image URLs. They are downloaded in
  parallel, each with a timeout, and **without** the API key: result URLs are
  public CDN links. `data:` URIs are decoded locally.
- **Several images.** Google and Replicate return one image per call, FAL up
  to 4. A larger `Num Images` is split into parallel calls. With a non-zero
  seed, call *k* uses `Seed + k` so results differ but stay reproducible.
- **Negative prompt.** No vendor has one. A deprecated `NegativePrompt` is
  appended to the prompt as `Avoid: …` for all vendors.
- **Cancellation.** `Cancel()` aborts the in-flight request, the poll loop
  and any downloads, and no further callbacks fire. It does **not** ask the
  vendor to stop a job it has already accepted (see
  [Usage notes](usage.md#cancelling)).
- **Base URL overrides.** Each vendor's base URL can be changed in Project
  Settings, for example to route requests through your own proxy.

## How request fields are sent

| Request field | Google `generateContent` | Google Interactions | FAL | Replicate |
|---|---|---|---|---|
| Prompt | `contents[0].parts[0].text` | `input[]` item `{type: "text"}` | `prompt` | `input.prompt` |
| Reference images | `parts[].inlineData` (base64 + MIME type) | `input[]` items `{type: "image", data, mime_type}` | `image_urls[]` as data URIs, sent to the `/edit` endpoint | `input.image_input[]` as data URIs |
| Aspect ratio | `generationConfig.imageConfig.aspectRatio` | `response_format.aspect_ratio` | `aspect_ratio` (`auto` for *Match input image*) | `input.aspect_ratio` (`match_input_image` for *Match input image*) |
| Resolution | `imageConfig.imageSize` | `response_format.image_size` | `resolution` | `input.resolution` |
| Output format | not sent; Google's format is kept | `response_format.mime_type`: PNG or JPEG (WebP is rejected) | `output_format`: png, jpeg or webp | `input.output_format`: png or jpg (WebP is rejected) |
| Thinking level | `generationConfig.thinkingConfig.thinkingLevel` | `generation_config.thinking_level` | `thinking_level` | `input.thinking_level` |
| Seed | `generationConfig.seed`, only for models where Google documents it | not sent (logged) | `seed` | not sent (logged) |
| Transparent background | rejected by validation | `response_format.background: "transparent"` (forces PNG) | rejected by validation | `input.transparent_background` |
| Images per call | 1 | 1 | `num_images` (1–4) | 1 |

Fields left at *Auto* or *Default* are not sent, so the vendor's own default
applies. Resolution is never sent for the legacy model, which has a fixed
output size.

## Google Gemini

Get a key at <https://aistudio.google.com/apikey>. The default base URL is
`https://generativelanguage.googleapis.com/v1beta`; change it with
**Vendors → Google → Base Url Override**.

### `generateContent` (Nano Banana 2, 2 Lite, Pro, legacy, Custom)

```
POST {base}/models/{modelId}:generateContent
x-goog-api-key: <key>
Content-Type: application/json
```

The body asks for `responseModalities: ["TEXT", "IMAGE"]`, and the images
come back inline as base64 in the response. Parts marked as `thought` are
skipped. The answer arrives in a single response; there is no polling.

If no image comes back, the error says why:

- `Gemini blocked the prompt (<blockReason>)`: the prompt was refused.
- `Gemini returned no image (finishReason <reason>)`: for example
  `IMAGE_SAFETY`.
- `Gemini answered with text instead of an image: …`: the model replied in
  text; rephrase the prompt as an image request.

### Interactions API (Nano Banana 3, Nano Banana 2.1)

```
POST {base}/interactions
x-goog-api-key: <key>
Api-Revision: 2026-05-20
Content-Type: application/json
```

The request carries `model`, an `input` list (text first, then images), a
`response_format` block for image settings and, when set, a
`generation_config.thinking_level`. The `Api-Revision` header pins the
schema the plugin is written against.

Most responses arrive complete. If the interaction is `in_progress`, the
plugin polls `GET {base}/interactions/{id}`. Images are read from
`model_output` steps; draft images in `thought` steps are ignored, and SVG
output is skipped for now. An interaction that ends `incomplete` but still
contains images is treated as a success, with a warning in the log.
Statuses such as `requires_action` are reported as failures; the plugin
sends no tools, so they should not occur.

## FAL.ai

Get a key at <https://fal.ai/dashboard> (**Keys → Add key**).

```
Authorization: Key <key>
Content-Type: application/json
```

### Endpoints

FAL publishes text-to-image and edit as separate endpoints. The plugin uses
the edit endpoint (`…/edit`) whenever the request has reference images,
including a viewport capture. Newer models live under `google/`
(`google/nano-banana-3`), older ones under `fal-ai/` (`fal-ai/nano-banana-2`).

| Mode | Default base URL | Request |
|---|---|---|
| Sync | `https://fal.run` | `POST {base}/{slug}`; the response contains the result. |
| Queue | `https://queue.fal.run` | `POST {base}/{slug}` returns `request_id`, `status_url`, `response_url`. The plugin polls `status_url` until `COMPLETED`, then fetches `response_url`. |

The results are image URLs in `images[].url`, which are then downloaded.

### Sync first, queue when it is safe

By default the plugin tries sync, and switches to the queue only when FAL
certainly did not run the job:

| Sync outcome | What the plugin does |
|---|---|
| 2xx | Uses the result. |
| 4xx | Fails with FAL's error detail (bad input, bad key, no credit). |
| 5xx, or the connection couldn't be made | Resubmits the same body to the queue. |
| Timed out waiting for the response | Fails. The job may still be running and billed, so it is **not** resubmitted. |

For slow jobs (4K or 8K, many references) tick **Vendors → Fal → Always Use
Queue** so the sync attempt is skipped. The sync and queue base URLs can be
overridden separately.

## Replicate

Get a token at <https://replicate.com/account/api-tokens>. The default base
URL is `https://api.replicate.com/v1`.

```
Authorization: Bearer <token>
Content-Type: application/json
Prefer: wait            (when "Prefer Sync Wait" is on, the default)
```

### Endpoints

| Case | Request |
|---|---|
| Official model (the usual case) | `POST {base}/models/{owner}/{name}/predictions` with `{"input": {…}}` |
| Pinned version (the `Version Hash` settings, or a Custom id written `owner/model:version`) | `POST {base}/predictions` with `{"version": "<hash>", "input": {…}}` |

Version hashes can only be pinned for Nano Banana (legacy) and Nano Banana
Pro in settings; other models always use the model endpoint, which runs the
latest version.

### Waiting for the result

With `Prefer: wait`, Replicate holds the connection and often returns a
finished prediction straight away. Otherwise, or if it is still running, the
plugin polls `urls.get` from the response (or `{base}/predictions/{id}`)
until the status is `succeeded`, `failed` or `canceled`. `output` can be a
single URL or a list; each is downloaded.

If you leave the aspect ratio on *Auto*, Replicate applies the model's own
default, which for Nano Banana 3 is to match the input image.

## Debugging what was sent

Turn on **Output → Save Debug Request Response**. For each generation the
plugin writes `<runId>_request.json` (the first call's body) and
`<runId>_response.json` (the last response) to `<Output Directory>/Debug/`.
The files contain your prompt and the base64 reference images but not API
keys. The log category `LogNanoBanana` records which vendor, model id and
number of calls were used.

## Routing through your own server

A shipped game should not contain vendor keys. Point the base URL override
for your vendor at a server you control, and have that server add the real
key and forward the request to the vendor. Two things to know:

- The plugin still refuses to send a request when it has no key for the
  vendor. Give the game a placeholder value through the environment variable
  and have the proxy ignore or replace the auth header.
- The proxy must keep the vendor's request and response format. For FAL and
  Replicate it also has to pass through (or rewrite) the status and result
  URLs that the vendor returns, because the plugin polls and downloads from
  those URLs directly.
