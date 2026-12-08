/* Authored SDK-contract regressions, plus explicit adapter gap policy.
 * Build exactly like kernel32_text_test.c, substituting this test source.
 * Reuses its synthetic PE/IAT/stdcall harness and all 407 baseline calls.
 * No Windows execution or full Unicode/NLS conformance is implied.
 * Primary references and limits: docs/reversing/adapters/KERNEL32_TEXT.md.
 */
static void test_text_semantics(void);
#define D2R_TEXT_EXTRA_TESTS test_text_semantics
#include "../claude_wave4/kernel32_text_test.c"

static unsigned semantic_checks;
#define EXPECT(a, b) do { semantic_checks++; CHECK_EQ(a, b); } while (0)

static void compare_semantics(void) {
    const uint32_t neg[] = {0xffffffffu, 0xfffffffeu, 0x80000000u};
    const uint16_t abc[] = {'a', 'b', 'c', 0};
    for (unsigned wide = 0; wide < 2; wide++) {
        const char *api = wide ? "CompareStringW" : "CompareStringA";
        if (wide) { gputws(S1, abc); gputws(S2, abc); }
        else { gputs(S1, "abc"); gputs(S2, "abc"); }
        for (unsigned i = 0; i < 3; i++) {
            EXPECT(gcall(api, 6, 0x409u, 0u, S1, neg[i], S2, 3u), 2);
            EXPECT(gcall(api, 6, 0x409u, 0u, S1, 3u, S2, neg[i]), 2);
        }
        const uint16_t accent[] = {0xe9, 0}, plain[] = {'e', 0}, upper[] = {'E', 0};
        if (wide) { gputws(S1, accent); gputws(S2, plain); }
        else { gputs(S1, "\xe9"); gputs(S2, "e"); }
        EXPECT(gcall(api, 6, 0x409u, 0u, S1, 1u, S2, 1u), 3);
        EXPECT(gcall(api, 6, 0x409u, 0x20u, S1, 1u, S2, 1u), 2);
        EXPECT(gcall(api, 6, 0x409u, 2u, S1, 1u, S2, 1u), 2);
        if (wide) gputws(S2, upper); else gputs(S2, "E");
        EXPECT(gcall(api, 6, 0x409u, 0x20u, S1, 1u, S2, 1u), 1);
        EXPECT(gcall(api, 6, 0x409u, 0x30u, S1, 1u, S2, 1u), 2);
    }
}

static void conversion_semantics(void) {
    const uint32_t pages[] = {1252u, 437u, 28591u, 65001u};
    const uint16_t ab[] = {'a', 'b', 0};
    for (unsigned i = 0; i < 4; i++) {
        for (unsigned sizing = 0; sizing < 2; sizing++) {
            gputs(S1, "ab"); clear_error();
            EXPECT(gcall("MultiByteToWideChar", 6, pages[i], 0u, S1, 2u, S1,
                         sizing ? 0u : 8u), 0);
            EXPECT(last_error(), 87);
            EXPECT(g32(S1) & 0xffffffu, 0x6261u);
            gputws(S1, ab); gfill(D2, 0xa5, 4); clear_error();
            EXPECT(gcall("WideCharToMultiByte", 8, pages[i], 0u, S1, 2u, S1,
                         sizing ? 0u : 8u, 0u, pages[i] == 65001u ? 0u : D2), 0);
            EXPECT(last_error(), 87);
            EXPECT(g32(S1), 0x00620061u);
            EXPECT(g32(D2), 0xa5a5a5a5u);
        }
    }
    gputs(S1, "ab"); gfill(D1, 0xcc, 16);
    EXPECT(gcall("MultiByteToWideChar", 6, 1252u, 0u, S1, (uint32_t)-1, 0u, 0u), 3);
    EXPECT(gcall("MultiByteToWideChar", 6, 1252u, 0u, S1, 2u, D1, 8u), 2);
    EXPECT(g16(D1 + 4), 0xccccu);
    clear_error();
    EXPECT(gcall("MultiByteToWideChar", 6, 1252u, 0u, S1, (uint32_t)-2, D1, 8u), 0);
    EXPECT(last_error(), 87);
    gputws(S1, ab); gfill(D1, 0xcc, 16);
    EXPECT(gcall("WideCharToMultiByte", 8, 1252u, 0u, S1, (uint32_t)-1, 0u, 0u, 0u, 0u), 3);
    EXPECT(gcall("WideCharToMultiByte", 8, 1252u, 0u, S1, 2u, D1, 8u, 0u, 0u), 2);
    EXPECT(g8(D1 + 2), 0xccu);
    clear_error();
    EXPECT(gcall("WideCharToMultiByte", 8, 1252u, 0u, S1, (uint32_t)-2, D1, 8u, 0u, 0u), 0);
    EXPECT(last_error(), 87);
    gputs(S1, "a"); clear_error();
    EXPECT(gcall("MultiByteToWideChar", 6, 932u, 0u, S1, 1u, D1, 8u), 0);
    EXPECT(last_error(), 87);
}

static void locale_semantics(void) {
    /* SNATIVEDIGITS is numeric-looking text; other S-types are controls. */
    const uint32_t strings[] = {0x13u, 0x2u, 0x10u, 0x1fu, 0x100eu};
    for (unsigned wide = 0; wide < 2; wide++) {
        const char *api = wide ? "GetLocaleInfoW" : "GetLocaleInfoA";
        for (unsigned i = 0; i < sizeof strings / sizeof strings[0]; i++) {
            for (unsigned sizing = 0; sizing < 2; sizing++) {
                gfill(D1, 0xcc, 16); clear_error();
                EXPECT(gcall(api, 4, 0x409u, 0x20000000u | strings[i], D1,
                             sizing ? 0u : 8u), 0);
                EXPECT(last_error(), 1004);
                EXPECT(g32(D1), 0xccccccccu);
            }
        }
        EXPECT(gcall(api, 4, 0x409u, 0x13u, 0u, 0u), 11);
        const uint32_t types[] = {0x1004u, 0x1u, 0xbu, 0x1011u};
        const uint32_t values[] = {1252u, 0x409u, 437u, 10000u};
        for (unsigned i = 0; i < 4; i++) {
            uint32_t units = wide ? 2u : 4u;
            EXPECT(gcall(api, 4, 0x400u, 0x20000000u | types[i], 0u, 0u), units);
            gfill(D1, 0xcc, 16);
            EXPECT(gcall(api, 4, 0x800u, 0x20000000u | types[i], D1, units), units);
            EXPECT(g32(D1), values[i]);
            EXPECT(g32(D1 + 4), 0xccccccccu);
            clear_error();
            EXPECT(gcall(api, 4, 0x409u, 0x20000000u | types[i], D1, units - 1u), 0);
            EXPECT(last_error(), 122);
        }
    }
    const char *getters[] = {"GetUserDefaultLangID", "GetSystemDefaultLangID",
                             "GetUserDefaultLCID", "GetSystemDefaultLCID"};
    for (unsigned i = 0; i < 4; i++) EXPECT(gcall(getters[i], 0), 0x409u);
}

static void composition_gap_policy(void) {
    /* Windows composes e + grave to CP1252 E8. This adapter cannot yet do
     * that: 0/120, with untouched output, is our explicit compatibility gap.
     * These assertions prove rejection, NOT Windows composition fidelity. */
    const uint16_t decomposed[] = {'e', 0x300, 0};
    const uint32_t pages[] = {1252u, 437u, 28591u};
    const uint32_t flags[] = {0x200u, 0x210u, 0x220u, 0x240u, 0x600u};
    gputws(S1, decomposed);
    for (unsigned p = 0; p < 3; p++) {
        for (unsigned f = 0; f < 5; f++) {
            for (unsigned sizing = 0; sizing < 2; sizing++) {
                gfill(D1, 0xcc, 16); gfill(D2, 0xa5, 4); clear_error();
                EXPECT(gcall("WideCharToMultiByte", 8, pages[p], flags[f], S1, 2u,
                             sizing ? 0u : D1, sizing ? 0u : 8u, 0u, D2), 0);
                EXPECT(last_error(), 120);
                EXPECT(g32(D1), 0xccccccccu);
                EXPECT(g32(D2), 0xa5a5a5a5u);
            }
        }
    }
    /* Valid on single-byte pages does not make COMPOSITECHECK valid on UTF-8. */
    clear_error();
    EXPECT(gcall("WideCharToMultiByte", 8, 65001u, 0x200u, S1, 2u, D1, 8u, 0u, 0u), 0);
    EXPECT(last_error(), 1004);
    /* Without composition the exact CP1252 table/substitution path remains. */
    EXPECT(gcall("WideCharToMultiByte", 8, 1252u, 0u, S1, 2u, D1, 8u, 0u, D2), 2);
    EXPECT(g8(D1), 'e'); EXPECT(g8(D1 + 1), '?'); EXPECT(g32(D2), 1);
    const uint16_t precomposed[] = {0xe8, 0}; gputws(S1, precomposed);
    EXPECT(gcall("WideCharToMultiByte", 8, 1252u, 0u, S1, 1u, D1, 8u, 0u, D2), 1);
    EXPECT(g8(D1), 0xe8u); EXPECT(g32(D2), 0);
}

static void test_text_semantics(void) {
    int before = failures;
    compare_semantics();
    conversion_semantics();
    locale_semantics();
    composition_gap_policy();
    EXPECT(cpu_traps, 0);
    printf("text_semantics: %u checks, %d failures\n", semantic_checks, failures - before);
}
