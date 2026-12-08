# crt-native — wave 10

Current task: CRT inventory and native replacements. Task 0 complete: the original Watson stop is fprintf(NULL) in the crash logger after failed read/append opens of the GameLogs file, secondary to the original Halt. Details and exact commands in outbox/crt-native.md; GDB evidence build/crt-native/boot-args.log.

Last verified: required fresh probe reached mpq_load (#15), 44,242 imports, ExitProcess(0), no frame. Frozen old probe confirmed invalid-parameter caller return=00687718, fprintf stream=00000000. Rich: linker 8.0; C/C++ product 109/110 build 50727. Ghidra FID __invoke_watson and fprintf identify Visual Studio 2005 Release.

READY TO COMMIT: none yet; implementation and metadata are being drafted under build/crt-native/.
