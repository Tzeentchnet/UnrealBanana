# Overview

## What the plugin does

Unreal Banana sends a text prompt, plus any reference images, to a Nano
Banana image model and gives you back the generated images. You can use it
in three ways:

- **Editor window.** `Tools → Generate from Viewport (Nano Banana)`. When a
  Play-In-Editor (PIE) session is running, the game viewport is captured and
  sent as a reference image. Without PIE, the prompt is sent alone.
- **Blueprint or C++.** The async nodes `Generate Image` and
  `Capture Viewport And Generate` return the images, a texture for each, and
  the paths of the saved files.
- **UMG.** Subclass `NanoBananaWidgetBase` and add widgets with the expected
  names; the prompt box, vendor and model lists, progress bar, result image
  and cancel button are wired up for you.

Typical uses are restyling a scene from the current camera, making concept
variations from a prompt, and editing an existing texture or render target
with an instruction ("make it night", "add snow").

The same model can be reached through three vendors:

| Vendor | You pay | Best for |
|---|---|---|
| **Google Gemini** | Google, per image | First-time setup. Images come back inside the response, so there is nothing to download. |
| **FAL.ai** | FAL, per image | Several images in one call (up to 4), and a job queue for slow, high-resolution requests. No transparent backgrounds. |
| **Replicate** | Replicate, per second of GPU time | Pinning an exact model version. |

Transparent backgrounds work with Nano Banana 3 on Google and on Replicate.

You only need a key for the vendors you use. See [Providers](providers.md)
for how each one is called.

## Models

The plugin ships a model registry (`FNanoBananaModelRegistry`): one row per
model with its id on each vendor and what it supports. The UI lists, request
validation and request builders all read from it.

| Model | Max resolution | Max references | Thinking levels | Transparency | Vendors |
|---|---|---|---|---|---|
| **Nano Banana 3** *(default)* | 8K | 14 | Minimal, Medium, High | Yes | Google (Interactions API), FAL, Replicate |
| Nano Banana 2.1 | 4K | 14 | Minimal, Medium, High | No | Google (Interactions API), FAL, Replicate |
| Nano Banana 2 Lite | 4K | 14 | — | No | Google, Replicate |
| Nano Banana 2 | 4K (also 0.5K) | 14 | Minimal, High | No | Google, FAL, Replicate |
| Nano Banana Pro | 4K | 14 | High | No | Google, FAL, Replicate |
| Nano Banana *(legacy)* | fixed ~1K | 3 | — | No | Google, FAL, Replicate |

Notes:

- `Medium` thinking is documented only on Google; FAL and Replicate reject it.
- Nano Banana 3, 2.1, 2 and 2 Lite accept the extra-wide aspect ratios (4:1,
  1:4, 8:1, 1:8). Pro and legacy accept the standard set (1:1 to 21:9).
- Some Nano Banana 2.1 and 2 Lite capabilities are best guesses until the
  vendors document them; they are marked "unverified" in
  [NanoBananaModelRegistry.cpp](../Source/NanoBananaBridge/Private/NanoBananaModelRegistry.cpp).
- **Custom** sends `CustomModelId` to the vendor unchanged and skips the
  per-model checks, so you can target a model the registry doesn't list yet.

In Blueprint, `Get Available Models`, `Get Models For Vendor` and
`Get Model Info` return the registry rows for your own UI.

## Modules

| Module | Type | Responsibility |
|---|---|---|
| `NanoBananaBridge` | Runtime | Request and result types, settings, model registry, the async action, and the three vendor providers. |
| `ViewportCapture` | Runtime | Captures the game viewport to PNG; reads render targets to PNG. |
| `ImageComposer` | Runtime | Builds the side-by-side "reference \| result" PNG. |
| `UIProgress` | Runtime | `NanoBananaWidgetBase`, the UMG base class. |
| `UnrealBananaEditor` | Editor | The Tools menu entry and the Slate generation window. |

## What happens during one generation

1. **Build the request.** Your code, the widget or the editor window fills in
   an `FNanoBananaRequest`: prompt, vendor, model, aspect ratio, resolution,
   number of images, output format, thinking level, transparency and
   reference images.
2. **Resolve defaults.** `Auto` vendor becomes the Project Settings default,
   or the first vendor with a key (Google, then FAL, then Replicate).
   `Default` model becomes the Project Settings default (Nano Banana 3 unless
   changed).
3. **Validate.** The request is checked against the model's registry row and
   the vendor's input schema. Anything unsupported (8K on Nano Banana Pro,
   WebP on Replicate, too many references) fails here with a readable
   message. No HTTP request is made.
4. **Capture (optional).** `Capture Viewport And Generate` screenshots the
   game viewport, saves it as `…_Input.png`, and puts it first in the
   reference list.
5. **Encode references.** Each texture, render target or file is encoded
   once. If one can't be read, the request fails and names it.
6. **Split into calls.** If you asked for more images than the vendor returns
   per call (1 on Google and Replicate, 4 on FAL), the request is split into
   parallel calls.
7. **Call the vendor.** Each call goes to a provider for the chosen vendor.
   See [Providers](providers.md).
8. **Save and return.** The images are saved under the output directory, a
   transient `UTexture2D` is made for each, and, when there was a reference
   image, a side-by-side composite is saved. `OnCompleted` fires with the
   results. If any call fails, the others are cancelled and `OnFailed` fires
   once.

Progress is reported through `OnProgress(Percent, Stage)` throughout. Every
callback runs on the game thread.

For the internal design (provider interface, lifetimes, how to add a vendor
or a model), see [design.md](design.md).
