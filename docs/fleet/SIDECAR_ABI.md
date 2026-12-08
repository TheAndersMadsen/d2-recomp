# SIDECAR_ABI.md — codec sidecar export manifests (binkw32 / SmackW32 / ijl11)

Owner: `glm2-sidecar-abi` (wave 44). The ABI manifest the `glm2-sidecar-load` lane binds
against. Ground truth: `tools/recomp/pe.py` over the read-only shipping images;
`tests/glm_wave2/sidecar_abi_test.py` re-derives every table — manifest of record
only while that suite is green.

## Evidence classes
- **FACT** — ordinal/name/RVA/forwarder: parsed from the export directory of the
  `priv/game/1.14d/{binkw32,ijl11,SmackW32}.dll` + 1.14b twins `priv/game/1.14b/PC/`
  (read-only; no Blizzard bytes). No forwarders exist in any of the six images, so
  every RVA below is a real code address (suite-asserted).
- **FACT** — `*` = Game.exe 1.14d statically imports it (binkw32/smackw32 by decorated
  name, ijl11 by ordinal). The 18 starred exports are the **must-implement subset**;
  no frozen boot evidence references any other export.
- **NAME-INFERENCE** — semantics beyond the identifier are Bink/Smacker/Rad and
  Intel-JPL naming-convention readings, never behavior-derived. Non-imported
  ordinals are **TRAP** rows (binding optional; trap loudly if ever called).
- Calling convention/stack bytes stay UNVERIFIED — `@N` is name evidence only; the
  contracts catalogue refuses binds until verified (SIDECAR_LOADING.md §2, G5).

## Native replacement mapping (ARCHITECTURE.md §3) — starred rows take the DLL strategy
| strategy | applies to | evidence class |
|---|---|---|
| FFmpeg-API-equivalent | binkw32.dll, SmackW32.dll | NAME-INFERENCE + IAT-import FACT |
| libjpeg-turbo-equivalent | ijl11.dll | NAME-INFERENCE + IAT-import FACT |
| trap-unused | every unstarred row | absence-of-import FACT |

## Counts and cross-version ordinal stability (1.14d → 1.14b)
| DLL | 1.14d exports | 1.14b exports | ordinal→name map |
|---|---:|---:|---|
| binkw32.dll | 68 | 68 | EXACT |
| SmackW32.dll | 61 | 61 | EXACT |
| ijl11.dll | 6 | 6 | EXACT |
Per-export RVAs differ across versions (expected — binding is by name/ordinal,
never sidecar VAs); the map equality is suite-asserted. All 135×2 exports are
named, none forwarded. Image fingerprints (sha256-16) land per run in
`build/glm2-sidecar-abi/<run>/report.json`.

## Must-implement subset = Game.exe 1.14d IAT (18 exports)

binkw32.dll (9, FFmpeg-API-equivalent): #16 _BinkClose@4 · #18 _BinkCopyToBuffer@28 · #19 _BinkDDSurfaceType@4 · #20 _BinkDoFrame@4 · #33 _BinkNextFrame@4 · #34 _BinkOpen@8 · #35 _BinkOpenDirectSound@4 · #47 _BinkSetSoundSystem@8 · #51 _BinkWait@4

smackw32.dll (6, FFmpeg-API-equivalent): #29 _SmackClose@4 · #33 _SmackDoFrame@4 · #38 _SmackNextFrame@4 · #39 _SmackOpen@12 · #52 _SmackToBuffer@28 · #57 _SmackWait@4

ijl11.dll (3, libjpeg-turbo-equivalent, imported **by ordinal only**): #2 ijlInit · #3 ijlFree · #5 ijlWrite

Parity: `audio_stub_adapters.c` registers exactly the 9+6 names; `ordinal_bindings.c` carries
ijl11 #2/#3/#5 as PENDING failure stubs — must-implement set == currently-stubbed set.

## Manifests — 1.14d; cell = `ordinal[*] name RVA`; `*` = Game.exe imports
### binkw32.dll — 68 exports, ordinals 1–68, all named, no forwarders
| ordinal · name · RVA | ordinal · name · RVA | ordinal · name · RVA |
|---|---|---|
| 1 _BinkBufferBlit@12 0x71e0 | 2 _BinkBufferCheckWinPos@12 0x5cd0 | 3 _BinkBufferClear@8 0x7810 |
| 4 _BinkBufferClose@4 0x6f90 | 5 _BinkBufferGetDescription@4 0x7680 | 6 _BinkBufferGetError@0 0x7800 |
| 7 _BinkBufferLock@4 0x7040 | 8 _BinkBufferOpen@16 0x5f70 | 9 _BinkBufferSetDirectDraw@8 0x55b0 |
| 10 _BinkBufferSetHWND@8 0x7670 | 11 _BinkBufferSetOffset@12 0x5d80 | 12 _BinkBufferSetResolution@12 0x5cb0 |
| 13 _BinkBufferSetScale@12 0x7560 | 14 _BinkBufferUnlock@4 0x7170 | 15 _BinkCheckCursor@20 0x5bd0 |
| 16* _BinkClose@4 0x9940 | 17 _BinkCloseTrack@4 0xa7b0 | 18* _BinkCopyToBuffer@28 0x8b80 |
| 19* _BinkDDSurfaceType@4 0x7860 | 20* _BinkDoFrame@4 0x9240 | 21 _BinkGetError@0 0x7aa0 |
| 22 _BinkGetKeyFrame@12 0x97a0 | 23 _BinkGetRealtime@12 0x9e20 | 24 _BinkGetRects@8 0x9f50 |
| 25 _BinkGetSummary@8 0x9c70 | 26 _BinkGetTrackData@8 0xa7e0 | 27 _BinkGetTrackID@8 0xa6b0 |
| 28 _BinkGetTrackMaxSize@8 0xa690 | 29 _BinkGetTrackType@8 0xa670 | 30 _BinkGoto@12 0x9880 |
| 31 _BinkIsSoftwareCursor@8 0x58a0 | 32 _BinkLogoAddress@0 0xa660 | 33* _BinkNextFrame@4 0x9720 |
| 34* _BinkOpen@8 0x7b50 | 35* _BinkOpenDirectSound@4 0x1bec0 | 36 _BinkOpenMiles@4 0x1a510 |
| 37 _BinkOpenTrack@8 0xa6d0 | 38 _BinkPause@8 0x9be0 | 39 _BinkRestoreCursor@4 0x5c80 |
| 40 _BinkService@4 0xa5e0 | 41 _BinkSetError@4 0x7a70 | 42 _BinkSetFrameRate@8 0x7b00 |
| 43 _BinkSetIOSize@4 0x7b20 | 44 _BinkSetPan@8 0xa630 | 45 _BinkSetSimulate@4 0x7b30 |
| 46 _BinkSetSoundOnOff@8 0xa920 | 47* _BinkSetSoundSystem@8 0x7ab0 | 48 _BinkSetSoundTrack@4 0x7b40 |
| 49 _BinkSetVideoOnOff@8 0xa900 | 50 _BinkSetVolume@8 0xa600 | 51* _BinkWait@4 0x9a10 |
| 52 _ExpandBink@56 0x5440 | 53 _ExpandBundleSizes@8 0x2510 | 54 _ExpandPlane@44 0x2610 |
| 55 _YUV_blit_16bpp@48 0xef60 | 56 _YUV_blit_16bpp_mask@48 0x11200 | 57 _YUV_blit_24bpp@48 0xe1d0 |
| 58 _YUV_blit_24bpp_mask@48 0x111b0 | 59 _YUV_blit_32bpp@48 0xbea0 | 60 _YUV_blit_32bpp_mask@48 0x10a60 |
| 61 _YUV_blit_UYVY@48 0x10720 | 62 _YUV_blit_UYVY_mask@48 0x112a0 | 63 _YUV_blit_YUY2@48 0xfae0 |
| 64 _YUV_blit_YUY2_mask@48 0x11250 | 65 _YUV_blit_YV12@52 0x107b0 | 66 _YUV_init@4 0xab20 |
| 67 _radfree@4 0x1050 | 68 _radmalloc@4 0x1000 |  |

NAME-INFERENCE groups: #1–15 BinkBuffer window/overlay API (DD pair #9/#19);
#16–51 core playback lifecycle; #52–54 Rad `Expand*` decompression; #55–66
YUV→RGB blit kernels (`16/24/32bpp·UYVY·YUY2·YV12[/_mask]`); #67–68
radmalloc/radfree plug points. Trap-unused except the nine starred.
### SmackW32.dll — 61 exports, ordinals 1–61, all named, no forwarders
| ordinal · name · RVA | ordinal · name · RVA | ordinal · name · RVA |
|---|---|---|
| 1 _CopyData@20 0x1060 | 2 _SmackBlit@44 0xaf80 | 3 _SmackBlitClear@32 0xb380 |
| 4 _SmackBlitClose@4 0xb480 | 5 _SmackBlitMask@52 0xb2a0 | 6 _SmackBlitMerge@52 0xb310 |
| 7 _SmackBlitOpen@4 0xa860 | 8 _SmackBlitSetFlags@8 0xad80 | 9 _SmackBlitSetPalette@12 0xab90 |
| 10 _SmackBlitString@8 0xade0 | 11 _SmackBlitTrans@48 0xb230 | 12 _SmackBufferBlit@32 0x1f60 |
| 13 _SmackBufferClear@8 0x3cf0 | 14 _SmackBufferClose@4 0x3750 | 15 _SmackBufferCopyPalette@12 0x3b80 |
| 16 _SmackBufferEndMultipleBlits@4 0x33c0 | 17 _SmackBufferFocused@4 0x3410 | 18 _SmackBufferFromScreen@16 0x3960 |
| 19 _SmackBufferNewPalette@12 0x3460 | 20 _SmackBufferOpen@24 0x12f0 | 21 _SmackBufferSetPalette@4 0x38a0 |
| 22 _SmackBufferStartMultipleBlits@4 0x3370 | 23 _SmackBufferString@8 0x10a0 | 24 _SmackBufferToBuffer@32 0xb4a0 |
| 25 _SmackBufferToBufferMask@40 0xb6a0 | 26 _SmackBufferToBufferMerge@40 0xb7c0 | 27 _SmackBufferToBufferTrans@36 0xb5a0 |
| 28 _SmackCheckCursor@20 0x42b0 | 29* _SmackClose@4 0x5b20 | 30 _SmackColorRemap@16 0x6e20 |
| 31 _SmackColorTrans@8 0x6de0 | 32 _SmackDDSurfaceType@4 0x3e70 | 33* _SmackDoFrame@4 0x5c70 |
| 34 _SmackFrameRate@4 0x58c0 | 35 _SmackGetTrackData@12 0x7070 | 36 _SmackGoto@8 0x7170 |
| 37 _SmackIsSoftwareCursor@8 0x3f90 | 38* _SmackNextFrame@4 0x6440 | 39* _SmackOpen@12 0x43a0 |
| 40 _SmackRestoreCursor@4 0x4370 | 41 _SmackSetSystemRes@4 0x3d60 | 42 _SmackSimulate@4 0x58b0 |
| 43 _SmackSoundCheck@0 0x7710 | 44 _SmackSoundInTrack@8 0x7620 | 45 _SmackSoundOnOff@8 0x58f0 |
| 46 _SmackSoundSetDirectSoundHWND@4 0x8d50 | 47 _SmackSoundUseDW@12 0x8090 | 48 _SmackSoundUseDirectSound@4 0x94a0 |
| 49 _SmackSoundUseMSS@4 0x78d0 | 50 _SmackSoundUseWin@0 0x8720 | 51 _SmackSummary@8 0x61f0 |
| 52* _SmackToBuffer@28 0x6b00 | 53 _SmackToBufferRect@8 0x71c0 | 54 _SmackToScreen@28 0x64e0 |
| 55 _SmackUseMMX@4 0x78c0 | 56 _SmackVolumePan@16 0x7680 | 57* _SmackWait@4 0x7720 |
| 58 _TimerFunc@20 0x8e20 | 59 _ailcallback@4 0x9490 | 60 _radfree@4 0x1040 |
| 61 _radmalloc@4 0x1000 |  |  |

NAME-INFERENCE groups: #2–11 `SmackBlit*` surface-blit family; #12–27
`SmackBuffer*` offscreen-buffer family; #29–42/#51–57 core playback;
#43–50/#56 sound plug points (MSS/DirectSound/Win/DW); #58–59 timer/Miles
callbacks; #1/#60–61 Rad utility/allocator plug points. Trap-unused except
the six starred.
### ijl11.dll — 6 exports, ordinals 1–6, all named, no forwarders
| ordinal · name · RVA | ordinal · name · RVA | ordinal · name · RVA |
|---|---|---|
| 1 ijlGetLibVersion 0x19fb0 | 2* ijlInit 0x187d0 | 3* ijlFree 0x18ba0 |
| 4 ijlRead 0x19260 | 5* ijlWrite 0x19870 | 6 ijlErrorStr 0x19fc0 |

NAME-INFERENCE: #2/#3/#5 (imported, ordinal-only) are a JPEG encode/capture
lifecycle (`ijlInit`→`ijlWrite`→`ijlFree`) → libjpeg-turbo-equivalent; #4
`ijlRead` (decode) is NOT imported — trap; #1/#6 version/error helpers —
trap-unused. Identities only; conv/stack bytes need contracts-lane
verification before any bind.

## Honesty limits
Static evidence only — no call-frequency or behavioral proof; a trap-unused export may
still run in untested paths. Semantic labels are name-derived; the contracts lane owns
ABI verification (`metadata/win32-import-contracts.json`). RVAs are file-relative load
addresses, not callable runtime VAs (SIDECAR_LOADING.md G6); this doc never authorizes
mapping sidecar files as guest images (SIDECAR_LOADING.md §2, "bind, don't load").
