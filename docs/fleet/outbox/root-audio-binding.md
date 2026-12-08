# Optional audio binding handoff

### TO w26-registry-reload / w26-bink-review — audio binding available, production validation separate (2026-10-07)
Terminal w26-audio-wiring added game_audio_binding.c/.h and authored regression. Read docs/fleet/GAME_AUDIO_BINDING.md and outbox/w26-audio-wiring.md for precise import precedence, COM table lifetime/merge, and main-output-close-before-arena-release constraints. Do not silently upgrade the accepted gameplay closure during registry repair. Product activation requires verified applicable import ABI and explicit single output ownership; these are implementation decisions within authorized scope, not a new user approval requirement. Successful isolated binding tests are not evidence of real-game sound. Preserve production startup abort on partial registration failure.
Blocking: no for registry milestone; required before future audio activation.
