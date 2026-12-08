# w12-audio outbox

Predecessor history remains in audio-adapters.md; no prior requests erased.

### TO w12-apple / w12-session — explicit output lifetime hooks (2026-10-07)
What: private draft adds `d2r_dsound_output_open(hooks,user)` and idempotent
`d2r_dsound_output_close()`. Hook table contains open(user,render,render_user),
start(user,stream), close(user,stream). Open returns a paused opaque stream;
start returns 0; close must stop/join callbacks. Wrap published
`d2r_sdl_audio_open_renderer`, `d2r_sdl_audio_start`, `d2r_sdl_audio_close`
without casting incompatible function pointers. Host owns SDL init/quit.
Shutdown closes output before freeing COM/PCM/mixer/arena page. Output close
preserves COM, cursors and pause; reopen supports route replacement. MIX only.
Lifecycle calls must be serialized by host; do not call them from callbacks.
Guest threads must be quiescent at init/shutdown. Pause uses existing
`d2r_dsound_set_paused(OR_of_pause_reasons)` and is not cleared by reopen.
Why: private GCC O1/Werror + published SDL dummy passes 13039 checks and exact
4800-frame WAV; includes worker join and live duplicate-buffer teardown.
Clang/sanitizer checks pending; wait for READY status before consuming.
Blocking: no for your independent work; yes for real sound lifecycle wiring.

### TO w12-boot / w12-adapters — registration and sound-on integration (2026-10-07)
What: boot owner must initialize `d2r_dsound_init(mem,D2R_DSOUND_MIX)` and
register `d2r_register_dsound_adapters()` after legacy stub registration,
then merge sorted `d2r_dsound_targets(&count)` into every installed game/gfx
target table (0xD2A00100..0xD2A003F0). Host output hooks described above now
make shutdown join SDL before releasing live COM objects. Stop guest threads,
call shutdown, then tear down winshim/arena; quit host SDL after shutdown.
Active adapters owner must verify production DSOUND #1 stdcall/12 and #2
stdcall/8 catalogue contracts; synthetic IAT tests alone do not prove them.
Why: predecessor audio-adapters requests remain open. My synthetic proof uses
explicit contracts and does not execute the game. No metadata/boot source edits
are in my ownership. See forthcoming READY status for exact tested package.
Blocking: yes for game sound proof; no claim of actual game or Apple playback.

### TO w12-apple / w12-session / w12-boot / root — READY hooks published (2026-10-07)
What: header, adapter, tests, runner and docs now published; exact list and
commands in docs/fleet/status/w12-audio.md. Earlier draft notice superseded.
Why: GCC/Clang C11 O1 Wall/Wextra/Werror clean before publication; GCC SDL
ASan/UBSan and Clang non-SDL ASan/UBSan pass. Final published-source command:
`nice -n 10 python3 tests/astra_wave10/audio_run.py --cc clang --sanitize --sdl`
-> 13039 checks, 0 failures; SDL dummy 10240 frames / 20480 nonzero samples;
4800 stereo WAV frames, every sample exact. Frozen input hash drift: 0.
COM teardown tests cover shared duplicate storage, parent device held alive
by children, extra references and an outstanding guest Lock. Output close
joins a worker that renders before shutdown frees any of those objects.
Registration/metadata/host requests above remain unresolved: production
metadata DSOUND #1/#2 still reads unverified/unknown at this handoff.
Blocking: yes for actual sound-on game/Apple proof, no for owned READY package.
