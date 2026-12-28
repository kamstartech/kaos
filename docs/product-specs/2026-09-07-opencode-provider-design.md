# OpenCode Provider — Design Spec

**Date:** 2026-09-07
**Status:** Design approved by Jimmy (pending final spec review)
**Scope:** Kaos Agent (`packages/apps/KaosAgent`, package `com.kaos.agent`)

## Goal

Add **OpenCode** (`opencode serve`, https://github.com/anomalyco/opencode) as a selectable AI provider in the Kaos Agent settings dropdown, with a model picker dynamically populated from the server's available models. First entry in a user-extendable provider list.

## Background / API grounding (verified against source, 2026-09-07)

- `opencode serve` runs an HTTP server (default `127.0.0.1:4096`) exposing a custom REST API (OpenAPI 3.1 at `/doc`). There is **no OpenAI-compatible `/v1/chat/completions` endpoint** — a dedicated provider class is required; the existing `GenericRestProvider` cannot be reused.
- Auth: HTTP Basic auth when `OPENCODE_SERVER_PASSWORD` is set (username `opencode`, overridable via `OPENCODE_SERVER_USERNAME`). No auth header when no password is configured.
- Message send: `POST /session/:id/message`, body (per `PromptInput` schema in `packages/opencode/src/session/prompt.ts`):
  - `parts`: `[{type:"text", text:"..."}]` (text parts only needed)
  - `system`: optional string, system-prompt override for this message
  - `model`: optional `{providerID, modelID}` (e.g. `anthropic/claude-sonnet-4-20250514`)
  - `tools`: **deprecated** (permissions moved onto the session) — OpenCode cannot consume Kaos Agent's native tool schemas, and does not return OpenAI-style `tool_calls`.
  - Response: `{info, parts}` — text extracted from completed text parts.
- Sessions: `POST /session` (creates in the server's current project), `DELETE /session/:id`. Server keeps its own per-session history.
- Model listing: `GET /config/providers` → `{ providers: Provider[], default: {providerID: modelID} }`; `Provider` carries a `models` array.

## Decisions (confirmed with Jimmy)

1. **Tool loop = LLM gateway mode.** OpenCode is a pure model backend; its built-in coding tools are unused. Kaos Agent keeps its own tool loop (`run_shell_command`, `recall_past_conversation`, …) via a text-mode protocol: tool catalog embedded in the system prompt; the model replies with a fenced JSON block parsed into `FunctionCall`s.
2. **Per-call sessions.** Each provider call: create session → send message → delete session (in `finally`). Matches the `AiProvider` full-history-per-call contract; no server-side history drift or clutter.
3. **Dynamic model picker, no free-text fallback for OpenCode.** When provider = `opencode`, the model field is a `ListPreference` populated from `GET /config/providers`; server unreachable → picker disabled with "Start `opencode serve` (and check the endpoint URL) to load models".

## Design

### 1. Dropdown entry

`res/values/arrays.xml`: add name `OpenCode (opencode serve)`, value `opencode`, to `provider_names`/`provider_values`. Default provider stays `openclaw`. The `ListPreference` (`ai_provider_type`) already exists — no new UI structure.

### 2. `OpenCodeProvider` — `gateway/providers/OpenCodeProvider.kt`

Implements `AiProvider`. Config from SharedPreferences (passed in by the factory):
- endpoint URL (base of `opencode serve`, e.g. `http://127.0.0.1:4096` or LAN address)
- API key = `OPENCODE_SERVER_PASSWORD` → Basic auth header (username `opencode`); omitted if empty
- model = `providerID/modelID` string, sent as `{providerID, modelID}` split on first `/`; empty model = omit `model` field (server default)

Methods:
- `sendMessage(prompt)`: single-turn — create session, POST one text part, extract reply, delete session.
- `sendConversation(messages)`: system messages concatenated into the body `system` field; user/assistant/tool messages serialized into one text part as `[role] content` lines (tool messages tagged `[tool result for <name>]`). Reply text returned.
- `sendConversationWithTools(messages, tools)`: same serialization, plus system prompt augmentation: full tool catalog (name, description, params JSON) + strict protocol instruction — *to call a tool, reply with only a fenced JSON block* `{"tool_calls":[{"id","name","arguments":{}}]}`. Parses the block into `FunctionCall`s and returns `ToolResponse(toolCalls=…)`. Unparseable reply → `ToolResponse(content=reply)` (loop terminates with the answer).
- Session lifecycle `POST /session` → `POST /session/:id/message` → `DELETE /session/:id` in `finally`.
- HTTP via the same low-level approach as the existing providers (HttpURLConnection). Read timeout 180s. JSON via `org.json` (matches existing code).
- Errors: connect failure → `Error: cannot connect to OpenCode server at <url> — is 'opencode serve' running?`; 401 → auth mismatch message; other HTTP errors include status code.

### 3. `ProviderFactory` extraction

The provider `when()`-block is currently duplicated in `KaosAgentService.createProvider()` and `KaosAgentInteractionSession`. Extract a single `gateway/ProviderFactory.kt` (`create(context, type, endpoint, key, model): AiProvider`) used by both; add the `opencode` branch there — one place, not two.

### 4. Settings: dynamic model picker + hints

`res/xml/preferences.xml`:
- Keep existing `EditTextPreference ai_model_name` (shown for non-OpenCode providers).
- Add `ListPreference ai_model_name_opencode`, **same `app:key="ai_model_name"`** (both prefs read/write one storage key; visibility toggles, stored value never lost on provider switch). Entries/entryValues set at runtime.
- `dialogMessage` hints on endpoint/key/model prefs documenting the OpenCode mapping (endpoint = serve URL; key = `OPENCODE_SERVER_PASSWORD`; model = auto-loaded).

`KaosAgentSettingsFragment`:
- On `ai_provider_type` change (and on screen load when OpenCode is active): if `opencode`, fetch `GET <endpoint>/config/providers` off the main thread, flatten all providers' models to entries `Model Name (providerID/modelID)` / values `providerID/modelID`, enable the ListPreference, preselect server default when stored value empty/absent. Fetch failure → ListPreference disabled, summary "Start `opencode serve` (and check the endpoint URL) to load models". Non-OpenCode providers → show EditText, hide ListPreference.

### 5. Out of scope

- OpenCode's own tools/permissions/agent loop (unused in gateway mode).
- Dynamic model listing for other providers.
- OpenClaw provider implementation (separate task).
- Per-provider default endpoint auto-fill.

## Testing

1. `soong_ui.bash --make-mode KaosAgent` builds clean.
2. Hot-deploy APK+odex+vdex, reboot, service healthy.
3. `opencode serve` on PC; `adb reverse tcp:4096 tcp:4096` so the phone reaches it via `http://127.0.0.1:4096`.
4. Settings: select OpenCode → model dropdown populates; pick a model.
5. Functional: plain chat through the overlay; then a prompt that forces a tool call (e.g. "what's my battery level" → `get_device_info`) verifying the text-mode tool protocol round-trips.

## Error handling summary

| Condition | Behavior |
|---|---|
| Server down / wrong URL | Tool/chat result: "cannot connect … is 'opencode serve' running?" |
| 401 | "OpenCode auth failed — check API key (OPENCODE_SERVER_PASSWORD)" |
| Tool-block JSON parse fail | Treated as plain answer, loop ends |
| Model list fetch fail | Picker disabled with guidance message |
| Stored model invalid for server | Server-side error surfaced in chat result |
