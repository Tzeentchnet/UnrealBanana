# Repository Guidelines

This repository is an Unreal Engine **5.8** plugin (`EngineVersion` 5.8.0, version in `UnrealBanana.uplugin`) made of several C++ modules. It generates and edits images with the Nano Banana model family through Google Gemini, FAL.ai or Replicate. Use this guide to find your way around the code, build it locally, and contribute.

## Project Structure & Module Organization
- Root: `UnrealBanana.uplugin` (plugin metadata and version), `README.md`, `Changelog.md`, `LICENSE`.
- Config: `Config/DefaultUnrealBanana.ini` (CoreRedirects for renamed types/properties), `Config/FilterPlugin.ini` (extra files to package).
- Docs: `docs/` (`README.md` index, `overview.md`, `providers.md`, `usage.md`, `design.md`, `roadmap.md`). The roadmap also holds the latest audit; finding ids (C1, H2, M4, …) are cited in the Changelog.
- Source: `Source/<Module>/{Public,Private,*.Build.cs}`
  - Runtime modules: `NanoBananaBridge`, `ViewportCapture`, `ImageComposer`, `UIProgress`.
  - Editor module: `UnrealBananaEditor` (Tools menu + Slate window `SGenerateFromViewportWindow`, loads `PostEngineInit`).
- Inside `NanoBananaBridge`:
  - `Public/`: `NanoBananaTypes.h` (request/result types, enums), `NanoBananaModelRegistry.h` (model table, `Auto`/`Default` resolution, `ValidateRequest`), `NanoBananaSettings.h`, `NanoBananaBridgeAsyncAction.h`, `NanoBananaLog.h`.
  - `Private/Providers/`: `IImageGenProvider.h`, `ProviderFactory`, and `Google/` (`GoogleGeminiProvider` for `generateContent`, `GoogleInteractionsProvider` for the Interactions API), `Fal/`, `Replicate/`.
  - `Private/Http/`: shared helpers (`Base64Image`, `JsonResponseScanner`, `PollLoop`, `ImageDownloader`).
  - `Private/Tests/`: registry, settings, and `Providers/` request-builder tests.
- Public headers are exported from `Public/`; implementation and tests live in `Private/`.

## Build, Test, and Development Commands
- Build the distributable plugin (Windows, from a UE 5.8 install):
  - `Engine\Build\BatchFiles\RunUAT.bat BuildPlugin -Plugin="%CD%\UnrealBanana.uplugin" -Package="%CD%\Dist\UnrealBanana" -TargetPlatforms=Win64 -Rocket`
  - The editor target needs the .NET Framework 4.6+ Developer Pack (the engine's `SwarmInterface` requires it).
  - A clean build has no warnings; keep it that way across Editor, Game Development and Shipping.
  - Release builds ship without debug info (about 2 MB zipped instead of about 120 MB). `BuildPlugin` doesn't forward UnrealBuildTool arguments, so set it in `%APPDATA%\Unreal Engine\UnrealBuildTool\BuildConfiguration.xml` for the build only, then restore the file:
    ```xml
    <Configuration xmlns="https://www.unrealengine.com/BuildConfiguration">
        <BuildConfiguration>
            <DebugInfo>None</DebugInfo>
        </BuildConfiguration>
    </Configuration>
    ```
    `DebugInfo` replaces `bDisableDebugInfo`, which UE 5.8 marks as deprecated. v0.3.0 was built with `<bDisableDebugInfo>true</bDisableDebugInfo>`; use that if `DebugInfo` isn't recognised.
  - The linker still writes small `.pdb` stubs to `Binaries/Win64`; delete them before zipping.
  - Release zips go in `Dist/` (git-ignored): `UnrealBanana-v<Version>-UE5.8-Win64.zip` (the packaged `Dist/UnrealBanana` folder) and `UnrealBanana-v<Version>-source.zip` (`git archive --format=zip --prefix=UnrealBanana/ -o Dist/UnrealBanana-v<Version>-source.zip v<Version>`).
  - `Config/FilterPlugin.ini` lists the extra files `BuildPlugin` packages (`Config/`, `docs/`, README, Changelog, LICENSE). Add any new top-level file the plugin needs at runtime there.
- Use in a game project: copy this repo to `<Project>/Plugins/UnrealBanana` and open the project; UnrealBuildTool compiles the modules on launch.
- Regenerate project files: right-click the `.uproject` → *Generate Visual Studio project files* (or `GenerateProjectFiles.bat` in a source-built Engine root).

## Coding Style & Naming Conventions
- Language: C++ (UE style). Indent with 4 spaces; no tabs.
- Class prefixes: `U` UObject, `A` Actor, `S` Slate, `F` struct/class, `I` interface, `E` enum.
- Functions/Types: PascalCase; variables: camelCase; booleans: `bIsEnabled`.
- File names match the primary type (e.g., `ViewportCaptureLibrary.h/.cpp`).
- Public API goes in `Public/`; keep `Private/` types out of public headers.
- Prefer `TArray`, `TSharedPtr`, and `UE_LOG(LogNanoBanana, ...)` (declared in `NanoBananaLog.h`); don't use `LogTemp`.
- Guard editor-only code with `WITH_EDITOR` / `WITH_EDITORONLY_DATA` in runtime modules.
- If available, run clang-format before committing: `clang-format -i <files>` (the repo has no `.clang-format`; don't reformat untouched code).

## Architecture Rules
- Models are data. **Adding a model** means a registry row in `NanoBananaModelRegistry.cpp` plus a test; it needs provider code only if it adds a new input/capability. Record where the vendor ids came from in the roadmap's vendor landscape.
- **Adding a vendor**: follow the steps in `docs/design.md` (Provider architecture): enum value, registry ids, `IImageGenProvider` implementation, `ProviderFactory` wiring, settings/key fields, request-builder tests.
- `UNanoBananaBridgeAsyncAction` stays vendor-blind; vendor HTTP and JSON shapes live in providers only.
- Request builders are static and pure (no HTTP, no settings reads) so tests can assert the exact JSON.
- Each provider `Submit()` calls exactly one of `OnSuccess` / `OnFailure`. Validate requests with the registry before any HTTP call.

## Compatibility
- Blueprint-facing renames need a CoreRedirect in `Config/DefaultUnrealBanana.ini`.
- Append new `UENUM` values at the end; don't rename, reorder or remove existing ones (saved Blueprints and config reference them).
- Note breaking or behaviour changes under *Breaking / behaviour changes* in `Changelog.md`.

## Testing Guidelines
- Framework: Unreal Automation Tests (`IMPLEMENT_SIMPLE_AUTOMATION_TEST`; spec style is also fine), guarded by `#if WITH_DEV_AUTOMATION_TESTS`.
- Location: `Source/<Module>/Private/Tests/` (e.g., `Tests/Providers/Providers_RequestBuilder_Tests.cpp`).
- Naming: class `F<Module>_<Feature>_Test` (or `_Spec`); pretty name `UnrealBanana.<Area>.<Feature>`, e.g. `UnrealBanana.Providers.Fal.BuildRequestJson`, `UnrealBanana.Registry.Validation`.
- Run in editor: `UnrealEditor.exe <Project>.uproject -ExecCmds="Automation RunTests UnrealBanana; Quit" -unattended -nullrhi`. All tests must pass.
- Cover public `Library` functions, registry rows/validation, provider request builders and response parsers, and module startup/shutdown paths.
- Tests don't hit live vendor APIs. Request shapes are only as good as the vendor docs they were written from; don't claim live verification you didn't do.

## Documentation
- Keep docs in step with code: endpoint or field changes → `docs/providers.md`; architecture → `docs/design.md`; user-facing settings/behaviour → `README.md` and `docs/usage.md`; milestone status → `docs/roadmap.md`.
- Every user-visible change gets a `Changelog.md` entry under the current version, citing audit ids where relevant.

## Commit & Pull Request Guidelines
- Commits: concise, imperative subject; scope prefix when helpful (e.g., `ViewportCapture: fix capture size clamp`).
- PRs: include description, rationale, test plan, and screenshots/video for UI or editor changes.
- Link related issues; keep PRs focused to one module when possible.
- Bump `Version` / `VersionName` in `UnrealBanana.uplugin` when adding features or finishing a milestone.

## Security & Configuration Tips
- Never commit API keys. Keys live in per-user `UNanoBananaUserSettings` (Project Settings → Plugins → *Nano Banana - API Keys*, stored in `Saved/Config/.../EditorPerProjectUserSettings.ini`), with env-var fallbacks: `GEMINI_API_KEY` / `GOOGLE_API_KEY`, `FAL_KEY`, `REPLICATE_API_TOKEN`.
- `UNanoBananaSettings` (*Nano Banana / Gemini Images*, `DefaultGame.ini`) holds shared defaults and base-URL overrides only — never keys. Shipping games should call a server-side proxy via the base-URL overrides.
- Never send auth headers to result-download CDNs (`ImageDownloader` handles this).
- Validate external I/O and guard async work in `NanoBananaBridge`. Providers derive from `TSharedFromThis` and capture `TWeakPtr` in HTTP callbacks so cancel/teardown can't leave dangling callbacks.

## Agent-Specific Notes
- Scope: entire repo. Preserve module boundaries and file layout.
- Avoid broad refactors; keep patches surgical and consistent with existing patterns.
- You usually can't build or run Unreal here. Say so instead of claiming a change compiles or tests pass.
