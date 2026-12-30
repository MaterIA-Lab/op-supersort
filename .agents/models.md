# Models

| Date | Provider | Model | Settings | Used for |
|---|---|---|---|---|
| 2026-11-12 | OpenAI | GPT 6.1 Sol | Record per run | Initial model selected by project owner |
| 2026-11-12 | OpenAI | GPT-6.1 Sol | Extra High, as identified by the owner | Page-remapped merge investigation |
| 2026-11-12 | Anthropic | Claude (Claude Code on the web) | Defaults | Viability review and repository reset |
| 2026-11-23 | OpenAI | GPT-6.2 Sol (`gpt-6.2-sol`) | Reasoning setting not captured | Selected by the project owner for ongoing SuperSort research |
| 2026-12-16 | Anthropic | Claude Opus 5.5 (`claude-opus-5-5`, Claude Code on the web) | Defaults | Parallel-agent coordination (claims, cross-review, conflict-free merges) |
| 2026-12-25 | Anthropic | Claude Opus 5.5 (`claude-opus-5-5` configured; the serving model may differ), Claude Code scheduled routine in a cloud container | Defaults | AVX-512 headroom, sort/gather overlap, narrow-tag argsort (uint32 and uint64) |

Record the actual model identifier, provider, settings and dates for each run. Do not infer the model or cost of prior local experiments.
