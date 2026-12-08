/* Authored protected-page regression. Reuse the existing synthetic PE/IAT
 * fixture and stdcall checks; its historical main is not executed here.
 * Link the same sources as kernel32_files_test.c; argv[1] is a private parent.
 * No game inputs. Mapping/protection changes are serialized in this test. */
#define main d2r_w17_inherited_fixture_main
#include "../claude_wave4/kernel32_files_test.c"
#undef main

static void noaccess(void) {
    CHECK(d2r_GetLastError() == D2R_ERROR_NOACCESS);
    CHECK(nmem_traps == 0 && ncpu_traps == 0);
}

static void preflight_cases(void) {
    static const uint8_t bytes[] = "abcdefgh";
    CHECK(host_write("probe.bin", bytes, 8) == 0);
    uint32_t h = CALL(I_CreateFileA, gstr(S_PATH, "C:\\probe.bin"),
                      D2R_GENERIC_READ | D2R_GENERIC_WRITE, 0, 0,
                      D2R_OPEN_EXISTING, 0, 0);
    CHECK(h != D2R_INVALID_HANDLE);
    /* First regression: readable RO destination used to consume four bytes,
     * return success, and invoke the guarded-store trap. */
    uint32_t result = CALL(I_ReadFile, h, RO_PAGE, 4, OUT32, 0);
    uint32_t error = d2r_GetLastError();
    uint32_t position = CALL(I_SetFilePointer, h, 0, 0, D2R_FILE_CURRENT);
    printf("protected read: result=%u error=%u traps=%d cursor=%u count=%u\n",
           result, error, nmem_traps, position, rd32(OUT32));
    CHECK(result == 0 && error == D2R_ERROR_NOACCESS);
    CHECK(nmem_traps == 0 && position == 0 && rd32(OUT32) == 0);
    /* Restore only the fixture cursor so a negative control stays bounded. */
    CHECK(CALL(I_SetFilePointer, h, 0, 0, D2R_FILE_BEGIN) == 0);
    nmem_traps = 0;
    static const uint32_t bad[] = {
        RO_PAGE, RO_PAGE - 2u, UNMAPPED, UINT32_MAX - 1u, 0
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        CHECK(CALL(I_ReadFile, h, bad[i], 4, OUT32, 0) == 0);
        noaccess();
        CHECK(rd32(OUT32) == 0);
        CHECK(CALL(I_SetFilePointer, h, 0, 0, D2R_FILE_CURRENT) == 0);
    }
    /* Count outputs and in/out seek high word must fail before host I/O. */
    for (size_t i = 0; i + 1 < sizeof bad / sizeof bad[0]; i++) {
        CHECK(CALL(I_ReadFile, h, BUF, 4, bad[i], 0) == 0);
        noaccess();
        CHECK(CALL(I_WriteFile, h, BUF, 4, bad[i], 0) == 0);
        noaccess();
        CHECK(CALL(I_SetFilePointer, h, 4, bad[i], D2R_FILE_BEGIN) == UINT32_MAX);
        noaccess();
        CHECK(CALL(I_GetFileSize, h, bad[i]) == UINT32_MAX);
        noaccess();
        CHECK(CALL(I_GetCurrentDirectoryA, 260, bad[i]) == 0);
        noaccess();
        CHECK(CALL(I_SetFilePointer, h, 0, 0, D2R_FILE_CURRENT) == 0);
    }
    /* Rejected writes left file contents and size intact. */
    CHECK(CALL(I_ReadFile, h, BUF, 8, OUT32, 0) == 1);
    CHECK(rd32(OUT32) == 8 && memcmp(host(BUF, 8), bytes, 8) == 0);
    CHECK(CALL(I_GetFileSize, h, 0) == 8);
    CHECK(CALL(I_SetFilePointer, h, 0, 0, D2R_FILE_BEGIN) == 0);
    /* Exact RW endpoint succeeds; mixed RW/RO range fails even at EOF. */
    CHECK(CALL(I_ReadFile, h, RO_PAGE - 4u, 4, OUT32, 0) == 1);
    CHECK(memcmp(host(RO_PAGE - 4u, 4), bytes, 4) == 0);
    CHECK(CALL(I_ReadFile, h, BUF, UINT32_MAX, OUT32, 0) == 0);
    noaccess();
    CHECK(CALL(I_SetFilePointer, h, 0, 0, D2R_FILE_CURRENT) == 4);
    CHECK(CALL(I_SetFilePointer, h, 0, 0, D2R_FILE_END) == 8);
    CHECK(CALL(I_ReadFile, h, RO_PAGE - 2u, 4, OUT32, 0) == 0);
    noaccess();
    CHECK(CALL(I_ReadFile, h, 0, 0, OUT32, 0) == 1 && rd32(OUT32) == 0);
    CHECK(CALL(I_WriteFile, h, 0, 0, OUT32, 0) == 1 && rd32(OUT32) == 0);
    /* Input buffers remain readable-only; optional outputs remain optional. */
    CHECK(CALL(I_SetFilePointer, h, 0, 0, D2R_FILE_BEGIN) == 0);
    CHECK(CALL(I_WriteFile, h, RO_PAGE, 1, 0, 0) == 1);
    CHECK(CALL(I_ReadFile, h, BUF, 1, 0, 0) == 1);
    CHECK(CALL(I_GetFileSize, h, RO_PAGE - 4u) == 8);
    CHECK(rd32(RO_PAGE - 4u) == 0);
    CHECK(CALL(I_GetCurrentDirectoryA, 0, RO_PAGE) == 4);
    CHECK(CALL(I_CloseHandle, h) == 1);

    /* Last address of the 32-bit arena is valid; wraparound is not. */
    CHECK(d2r_mem_map(mem, 0xFFFFF000u, 0x1000u,
                      D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    CHECK(CALL(I_GetCurrentDirectoryA, 4, UINT32_MAX - 3u) == 3);
    CHECK(memcmp(host(UINT32_MAX - 3u, 4), "C:\\", 4) == 0);
    CHECK(CALL(I_GetCurrentDirectoryA, 4, UINT32_MAX - 2u) == 0);
    noaccess();

    CHECK(host_write("one.dat", bytes, 1) == 0);
    CHECK(host_write("two.dat", bytes, 1) == 0);
    uint32_t pattern = gstr(S_PATH, "C:\\*.dat");
    CHECK(CALL(I_FindFirstFileA, pattern, RO_PAGE) == D2R_INVALID_HANDLE);
    noaccess();
    h = CALL(I_FindFirstFileA, pattern, FD);
    CHECK(h != D2R_INVALID_HANDLE);
    char first[260];
    memcpy(first, host(FD + 44u, 260), sizeof first);
    CHECK(CALL(I_FindNextFileA, h, RO_PAGE) == 0);
    noaccess();
    CHECK(CALL(I_FindNextFileA, h, FD) == 1);
    CHECK(strcmp(first, (const char *)host(FD + 44u, 260)) != 0);
    CHECK(CALL(I_FindNextFileA, h, FD) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_NO_MORE_FILES);
    CHECK(CALL(I_FindClose, h) == 1);
    CHECK(nmem_traps == 0 && ncpu_traps == 0);
}

int main(int argc, char **argv) {
    const char *parent = argc > 1 ? argv[1] : "build/w17-file-preflight";
    snprintf(g_root, sizeof g_root, "%s/run-%ld", parent, (long)getpid());
    if (mkdirs(g_root) != 0) return 2;
    d2r_file_set_root(g_root);
    d2r_cpu_set_trap(cpu_trap, NULL);
    d2r_pe_reset_thunk_region();
    mem = d2r_mem_reserve();
    if (!mem) return 2;
    d2r_mem_set_trap(mem, mem_trap, NULL);
    d2r_pe_image *img = NULL;
    CHECK(d2r_pe_load(mem, pe, build_pe(), 0, &img) == 0 && img);
    if (!img) return 2;
    d2r_dispatch_init(mem, NULL, 0);
    CHECK(d2r_dispatch_add_image(img) == 0);
    install_contracts();
    CHECK(d2r_thread_setup_main(&cpu, mem) == 0);
    CHECK(d2r_mem_map(mem, DATA, 0x11000u,
                      D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    CHECK(d2r_mem_protect(mem, RO_PAGE, 0x1000u, D2R_PROT_READ) == 0);
    d2r_kernel32_files_reset();
    test_registration();
    preflight_cases();
    host_rm("probe.bin"); host_rm("one.dat"); host_rm("two.dat"); host_rm("");
    d2r_registry_reset();
    d2r_mem_destroy(mem);
    printf("file_access_test: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
