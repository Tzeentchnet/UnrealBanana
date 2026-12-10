# Usage notes

Practical guidance for using the plugin day to day. For install, keys and
the full settings list, see the [README](../README.md).

## Choosing a vendor and model

- **Start with Google and the default model.** A Gemini key from AI Studio
  is the quickest to set up, and *Default* resolves to Nano Banana 3.
- **Leave `Vendor` on *Auto*** unless you have a reason to pin one. *Auto*
  uses **Default Vendor** from Project Settings, or the first vendor with a
  key, in the order Google, FAL, Replicate. Adding a Google key later
  silently changes which vendor *Auto* picks, so set **Default Vendor** if
  you need a stable choice.
- **Use FAL for batches.** It returns up to 4 images per call; the other
  vendors need one call per image.
- **Use Nano Banana 3 for 8K, transparency, Medium thinking or many
  references.** Use Nano Banana 2 for quick 0.5K previews; it is the only
  model with that size.
- **Check before you send.** `Validate Request` (Blueprint) or
  `UNanoBananaModelLibrary::ValidateRequest` (C++) resolves *Auto* and
  *Default* and returns the same error the async action would, without
  making any HTTP call. Use it to grey out options in your UI.
- **Custom models skip the checks.** With `Model = Custom` only vendor-level
  rules are checked; the vendor itself rejects anything else.

## Writing prompts

- Describe the result, not the steps: "the same room at night, warm lamp
  light, rain on the window" works better than "change the lighting".
- With a reference image, say what to keep: "keep the camera angle and the
  furniture layout".
- Don't rely on `NegativePrompt`. No vendor supports one; it is appended as
  `Avoid: …`, and you can write that sentence into the prompt yourself.
- A refusal (`blocked the prompt`, `IMAGE_SAFETY`) comes from the vendor.
  Rephrase; there is no setting in the plugin to change it.

## Reference images

- Fill in **one** of `Texture`, `Render Target` or `File Path` per reference.
  If more than one is set, the texture is used first, then the render
  target, then the file.
- Any `UTexture2D` works, including compressed ones. In the editor the
  source art is used; at runtime a compressed texture is copied on the GPU
  and read back. Render targets are read back the same way. Both briefly
  stall the game thread, so avoid sending large textures every frame.
- `File Path` must be an absolute path to a PNG, JPEG or WebP file.
- A reference that can't be read fails the whole request and names its
  index. It is never silently left out.
- The viewport capture from `Capture Viewport And Generate` counts as a
  reference and is always first. That matters for the reference limit (3 on
  the legacy model, 14 on the others), for *Match input image*, and for the
  composite, which pairs the first reference with the first result.
- References are sent inside the request as base64. Large or numerous
  references make requests big and slow; resize source images to roughly
  the output resolution first.

## Viewport capture

- Capture needs a game viewport: a running game or a PIE session. In the
  editor window, start PIE first if you want the viewport sent; otherwise
  the prompt is sent alone.
- `bShowUI` controls whether HUD and widgets are included in the capture.
  The editor window always captures without UI.
- The capture waits for the next rendered frame and gives up after about
  5 seconds, for example when the game is paused in a way that stops
  rendering.
- The capture is saved as `NanoBanana_<runId>_Input.png` in the output
  directory, next to the results.

## Output files and results

- Files go to **Output Directory** (default `Saved/NanoBanana`, relative to
  the project), named `NanoBanana_<timestamp>_<id>_Result.<ext>`, or
  `…_Result_01`, `…_Result_02` … for several images. The extension matches
  the format the vendor actually returned, which is not always the one you
  asked for (Google `generateContent` ignores the output-format setting).
- Check `Mime Type` on each result before treating `Image Bytes` as PNG.
- `Texture` is a transient texture. Store it in a `UPROPERTY` (or a Blueprint
  variable) if you need it to outlive the completion event, or it may be
  garbage-collected. To make a permanent asset, import the saved file.
- When the request had a reference image and `bAlsoSaveComposite` is on, a
  side-by-side `…_Composite.png` (first reference | first result) is saved
  and its path passed to `OnCompleted`.
- `Saved/` is usually ignored by source control. Choose another output
  directory if results should be committed.

## Several images per request

- `Num Images` (1–8) larger than one call allows is split into parallel
  calls. Each call is billed separately and counts against vendor rate
  limits.
- If one call fails, the rest are cancelled and the whole request fails with
  a message prefixed `[call k/N]`. Images from calls that already finished
  are discarded.
- With a seed set, call *k* uses `Seed + k`. Seeds are only sent to FAL and
  to Google models that document one; elsewhere results aren't reproducible.

## Cancelling

- `Cancel()` on the async action (or `Cancel Generation` on a
  `NanoBananaWidgetBase`) stops the request on your side and fires
  `OnFailed("Canceled")`. **Cancel** in the editor window and closing the
  window do the same.
- Starting a new request from a `NanoBananaWidgetBase`, or destroying the
  widget, cancels the running request quietly: your `OnFailed` event does
  not fire.
- The plugin does not tell the vendor to stop. A job the vendor has already
  accepted (a FAL queue job, a Replicate prediction) may still run to the
  end and be billed.

## Timeouts and slow jobs

- **Request Timeout Seconds** applies to each HTTP request; **Max Poll
  Seconds** caps the total time spent waiting on a queued job.
- High resolutions and many references are slow. On FAL, turn on **Always
  Use Queue** rather than only raising the timeout: if a sync request times
  out, the plugin fails instead of resubmitting, because the job may still
  be running.
- On Replicate, a long-running prediction is polled until **Max Poll
  Seconds**; raise it for 8K work.

## Blueprint, C++ and UMG

- In Blueprint, keep the node's return value if you want to call `Cancel()`
  or check `Is Running` later.
- In C++, bind the `…Native` delegates before calling `Activate()`. The
  action keeps itself alive until it finishes, including in editor tools
  that have no game instance. All delegates fire on the game thread.
- `NanoBananaWidgetBase`: every bound widget is optional. The vendor and
  model lists are filled from the model registry. Starting a new request
  cancels the previous one, and destroying the widget cancels it without
  firing your Blueprint events.

## Keys and security

- Keys set in Project Settings are stored per user in
  `Saved/Config/…/EditorPerProjectUserSettings.ini`, which is neither
  committed nor packaged. Environment variables are the alternative; restart
  the editor after setting one.
- If an older version saved keys in `Config/DefaultGame.ini`, the editor
  moves them out on start and logs a warning. If that file was ever
  committed, rotate the keys.
- Don't ship keys in a game. Route requests through your own server with the
  base URL overrides; see
  [Routing through your own server](providers.md#routing-through-your-own-server).
- Debug dumps contain prompts and reference images (but not keys). Don't
  share them if your references are confidential.

## Known limitations

- `Optional Mask` (inpainting) is not wired to any vendor yet; setting it
  fails validation. It is planned for v0.4 ([Roadmap](roadmap.md)).
- Upscaling, layered SVG output and multi-turn editing sessions on Nano
  Banana 3 are not available yet.
- Transparent backgrounds work only with Nano Banana 3 on Google or
  Replicate, and need PNG output.
- The v0.3.0 request shapes have not yet been verified against the live
  vendor APIs.
