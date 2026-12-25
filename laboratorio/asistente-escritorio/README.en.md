# BlueSalamanca

[Español](README.md) · [Changelog](CHANGELOG.md) · [Latency audit](BRIDGE-AUDIT.md) · [License](../../LICENSE)

**Status: INCONCLUSIVE for the original goal.** The aim was to ask a Dot by chat or voice to see and operate any Windows application while the user continued working. This project did not achieve that. It demonstrated a narrower workflow: a local application sends a test image and request; the Dot returns an observation or a proposal; the user decides whether the local application may perform that action.

## What the lab does

| Target | What the application shares and can do |
|---|---|
| **Notepad** | Opens a new test Notepad, not an existing document. It can send a one-shot image for a question. Separate confirmation permits one test line in an empty editor or a request to close an empty Notepad, never discarding edits. |
| **Calculator** | The user opens Windows Calculator in Standard mode. A visual question shares **only the display**. The only permitted action proposal is changing 0 to 7: request a proposal, then confirm it in the main panel. If the target cannot be verified, nothing is pressed. |
| **Built-in canvas** | The user draws first. They can send the canvas image and request a stroke. The proposal is a preview; confirming paints one line. Taking back control stops the stroke without undoing pixels already painted. This does not control Paint. |

A visual question cannot authorize an action. Proposals expire and the target is checked again. There is no continuous video, microphone input, general desktop capture, or second system mouse. Optional Windows text-to-speech **reads** responses locally; it does not listen for commands.

## Build and test

This is a **source-only** package for Windows x64. It does not include binaries, the Bridge, services, or credentials. Building requires MSVC with C++ tools and a Windows SDK supporting Windows Graphics Capture and UI Automation.

If you received a ZIP and a reference SHA-256 through a trusted channel, verify the ZIP **before** extracting and building. For a Git checkout, verify that it is the revision you intended to evaluate; a moving branch is not a version identifier.

1. Open **x64 Native Tools Command Prompt for Visual Studio**, change to the root of this copy, and run `Compilar.cmd`.
2. Before running the built EXE, you can obtain its SHA-256 in PowerShell with `Get-FileHash -Algorithm SHA256 -LiteralPath .\BlueSalamanca.exe` at the project root. Comparison against a trusted reference detects changes; a hash alone does not establish provenance, and separate builds need not be identical.
3. In the same command prompt, run `start "" /wait .\BlueSalamanca.exe --selftest`, then `echo %ERRORLEVEL%`. The expected exit code is 0. The tests do not need the four integration programs or a live Dot session. They do not open the GUI, inject input, or exercise the real provider.
4. **Interactive lab only:** after building, run `.\Inicializar-Lab.ps1` from PowerShell at the project root. It copies the executable to one local workspace at `%LOCALAPPDATA%\BlueSalamancaLab`, and stops if that destination already exists or cannot be verified. Never delete a directory or receipt to bypass a block. Close other lab versions before testing: this build cannot exclude private versions using another directory.

A live query requires a compatible Bridge already installed, connected and authorized by its owner. Set the following environment variables **only for that process or session** to absolute local file paths. They are paths, not keys:

| Variable | Required file |
|---|---|
| `BLUESALAMANCA_PYTHON` | Python interpreter |
| `BLUESALAMANCA_BRIDGE_SCRIPT` | Bridge CLI script |
| `BLUESALAMANCA_CODEX_EXE` | Codex CLI executable |
| `BLUESALAMANCA_GIT_EXE` | Git executable |

Run `& "$env:LOCALAPPDATA\BlueSalamancaLab\BlueSalamanca.exe"` in the same PowerShell session where you set the tool paths.

**Suggested first check:** open Calculator in Standard mode and clear it to 0. Select it in the panel, enter two made-up digits, open the companion chat, and ask what number is visible. Authorize only that crop. The answer should match without changing the display. The action test for 7 is not required to check the read-only path.

## Evidence and limits

Windows prototype trials observed successive images reaching the Dot through the Bridge, a visual text answer, confirmed Notepad write and close operations, and a real pixel-changing stroke on the test canvas. These results do not demonstrate universal desktop control. Some requests in that setup took approximately **19–107 s**. This is neither a latency guarantee nor a measure of model inference time.

The original V0.13.4 build passed **438/438** automated checks with simulated Bridge and providers; some tests use real local pixels, files, pipes and threads. These were not 438 end-to-end desktop trials.

**Verification of this distribution:** MSVC x64 build: exit code 0. The resulting executable passed 441/441 checks with `--selftest` (213 core, 77 canvas, 128 integration, 5 pipe and 18 effect checks), exit code 0. The run used no GUI, UI Automation, capture, audio, network or live Bridge.

Use **made-up test data only**. When you authorize an image, it is sent through the Bridge and can also be retained as local evidence. Do not upload captures, traces, lab state, or configuration. If an action might already have been issued and the provider does not respond, the panel keeps the session blocked: it cannot retract that action or confirm its outcome. Do not repeat an uncertain order.
