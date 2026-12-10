# Unreal Banana documentation

Unreal Banana is an Unreal Engine 5.8 plugin that generates and edits images
with Google's Nano Banana models, using Google Gemini, FAL.ai or Replicate as
the backend. These pages explain what the plugin does, how it talks to each
vendor, and what to watch for when you use it.

| Page | Read it when you want to know… |
|---|---|
| [Overview](overview.md) | What the plugin does, what it is made of, and what happens during one generation. |
| [Providers](providers.md) | How each vendor is called: endpoints, authentication, request fields, polling, downloads, and errors. |
| [Usage notes](usage.md) | Practical guidance: picking a vendor and model, reference images, output files, cancellation, cost, security, and common pitfalls. |
| [Design](design.md) | Internals for contributors: provider interface, model registry, data flow, sequence diagram, how to add a vendor or model. |
| [Roadmap](roadmap.md) | Planned milestones and their status, plus the [2026-12-09 audit](roadmap.md#audit-2026-12-09): the vendor landscape the model table is based on, and every finding with its fix. |

Elsewhere in the repository:

- [README](../README.md): install, API keys, settings, and quick start.
- [Changelog](../Changelog.md): what changed in each version.
- [AGENTS.md](../AGENTS.md): contributor guidelines.

> **Status.** Version 0.3.0 is unreleased. Request builders are covered by
> unit tests, but the v0.3.0 request shapes have not yet been checked against
> the live vendor APIs (see the [Changelog](../Changelog.md)). If a vendor
> rejects a request, turn on `Save Debug Request Response` and compare the
> dumped JSON with the vendor's current docs.
