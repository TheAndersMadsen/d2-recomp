/* Supplemental imports; setup is quiescent, guest pointers stay in the arena. */
#define D2R_NO_WIN32_ALIASES 1
#include "d2r/import_gap_adapters.h"
#include "d2r/winshim.h"
#include "d2r/kernel32_files_adapters.h"
#include <stdlib.h>
#include <string.h>
#define PC 0xFFFFFFFCu
/* Bounded copy, including NULL-as-optional-string semantics. Never expose an
 * arena pointer to a native string routine. All adapters free their copies. */
static int string_arg(d2r_cpu *c, uint32_t p, char **out) {
    *out = NULL;
    if (!p) return 1;
    char *s = malloc(32768);
    if (!s) { d2r_SetLastError(8); return 0; }
    for (uint32_t i = 0; i < 32768; i++) {
        if (p > UINT32_MAX - i || !d2r_mem_host_ptr(c->mem, p+i, 1)) break;
        s[i] = (char)d2r_load8(c->mem, p+i, PC);
        if (!s[i]) { *out = s; return 1; }
    }
    free(s); d2r_SetLastError(87); return 0;
}
#define BODY(name) static uint32_t a_##name(d2r_cpu *c, const uint32_t *a)
#define STR1(name, expr) BODY(name) { char *s; if (!string_arg(c,a[0],&s)) return 0; uint32_t r=(expr); free(s); return r; }
static int path_arg(d2r_cpu *c, uint32_t p, char out[D2R_K32F_MAX_PATH]) {
    char *s=NULL;
    if (!string_arg(c,p,&s)) return 0;
    uint32_t err=d2r_kernel32_files_full_path(s,out,D2R_K32F_MAX_PATH);
    free(s);
    if (err) { d2r_SetLastError(err); return 0; }
    return 1;
}
#define PATH1(name) BODY(name) { char s[D2R_K32F_MAX_PATH]; if (!path_arg(c,a[0],s)) return 0; return d2r_##name(s); }
PATH1(DeleteFileA)
PATH1(CreateDirectoryA)
PATH1(RemoveDirectoryA)
STR1(GetDriveTypeA, d2r_GetDriveTypeA(s))
STR1(GetDiskFreeSpaceA, d2r_GetDiskFreeSpaceA(c->mem,s,a[1],a[2],a[3],a[4]))
STR1(GetEnvironmentVariableA, d2r_GetEnvironmentVariableA(c->mem,s,a[1],a[2]))
BODY(SetEndOfFile) { (void)c; return d2r_SetEndOfFile(a[0]); }
BODY(GetComputerNameA) { return d2r_GetComputerNameA(c->mem,a[0],a[1]); }
static uint32_t write_text(d2r_cpu *c, uint32_t p, const char *s, uint32_t cap);
BODY(GetWindowsDirectoryA) { return write_text(c,a[0],"C:\\Windows",a[1]); }
BODY(GetTempPathA) { return write_text(c,a[1],"C:\\Temp\\",a[0]); }
#define TWO(name, expr) BODY(name) { char *s=NULL,*t=NULL; if (!string_arg(c,a[0],&s) || !string_arg(c,a[1],&t)) { free(s); free(t); return 0; } uint32_t r=(expr); free(s); free(t); return r; }
BODY(MoveFileA) {
    char s[D2R_K32F_MAX_PATH],t[D2R_K32F_MAX_PATH];
    if (!path_arg(c,a[0],s) || !path_arg(c,a[1],t)) return 0;
    return d2r_MoveFileA(s,t);
}
TWO(SetEnvironmentVariableA, d2r_SetEnvironmentVariableA(c->mem,s,t))
TWO(GetTempFileNameA, d2r_GetTempFileNameA(c->mem,s,t,a[2],a[3]))
BODY(GetPrivateProfileIntA) {
    char *s=NULL,*k=NULL,*f=NULL;
    if (!string_arg(c,a[0],&s) || !string_arg(c,a[1],&k) || !string_arg(c,a[3],&f)) { free(s); free(k); free(f); return 0; }
    uint32_t r=d2r_GetPrivateProfileIntA(c->mem,s,k,(int32_t)a[2],f);
    free(s); free(k); free(f); return r;
}
static uint32_t profile(d2r_cpu *c, const uint32_t *a, int private_file) {
    char *s=NULL,*k=NULL,*d=NULL,*f=NULL;
    if (!string_arg(c,a[0],&s) || !string_arg(c,a[1],&k) || !string_arg(c,a[2],&d) || (private_file && !string_arg(c,a[5],&f))) { free(s); free(k); free(d); free(f); return 0; }
    uint32_t r=private_file ? d2r_GetPrivateProfileStringA(c->mem,s,k,d,a[3],a[4],f) : d2r_GetProfileStringA(c->mem,s,k,d,a[3],a[4]);
    free(s); free(k); free(d); free(f); return r;
}
BODY(GetPrivateProfileStringA) { return profile(c,a,1); }
BODY(GetProfileStringA) { return profile(c,a,0); }
BODY(RtlUnwind) { (void)c; d2r_RtlUnwind(a[0],a[1],a[2],a[3]); return 0; }
BODY(GetThreadContext) { (void)c; (void)a; d2r_SetLastError(120); return 0; }
BODY(DuplicateHandle) { (void)c; (void)a; d2r_SetLastError(120); return 0; }
static uint32_t write_text(d2r_cpu *c, uint32_t p, const char *s, uint32_t cap) {
    uint32_t n=(uint32_t)strlen(s);
    if (cap <= n) return n+1;
    d2r_mem_write_proto_seed(c->mem,p,s,n+1,PC); return n;
}
BODY(GetLogicalDriveStringsA) {
    if (a[0] < 5) return 5;
    d2r_mem_write_proto_seed(c->mem,a[1],"C:\\\0",5,PC); return 4;
}
BODY(GetVolumeInformationA) {
    char *root=NULL;
    if (!string_arg(c,a[0],&root)) return 0;
    free(root);
    if ((a[1] && a[2] < 9) || (a[6] && a[7] < 5)) { d2r_SetLastError(122); return 0; }
    if (a[1]) write_text(c,a[1],"D2RECOMP",a[2]);
    if (a[3]) d2r_store32(c->mem,a[3],0x443252u,PC);
    if (a[4]) d2r_store32(c->mem,a[4],255,PC);
    if (a[5]) d2r_store32(c->mem,a[5],2,PC); /* FILE_CASE_PRESERVED_NAMES */
    if (a[6]) write_text(c,a[6],"NTFS",a[7]);
    return 1;
}
BODY(GetFullPathNameA) {
    char s[D2R_K32F_MAX_PATH];
    if (!path_arg(c,a[0],s)) return 0;
    uint32_t n=(uint32_t)strlen(s);
    if (a[1] <= n) return n+1;
    d2r_mem_write_proto_seed(c->mem,a[2],s,n+1,PC);
    if (a[3]) {
        char *part=strrchr(s,'\\');
        uint32_t ptr=(part && part[1]) ? a[2]+(uint32_t)(part+1-s) : 0;
        d2r_store32(c->mem,a[3],ptr,PC);
    }
    return n;
}
/* One reason per row (HLE_AUDIT rule 1): the justification that used to
 * live in source comments travels with the registration, where the loader
 * and every host can read it. The debugger/diagnostic rows state their
 * documented failure contract; the file/environment/profile rows state
 * which adapter state serves them. Each row also declares its body grade
 * (HLE_AUDIT P3#6): the two deliberately-unavailable rows are stubs, the
 * rest are full. */
#define ROW(n,k,r) {#n,a_##n,k,D2R_CONV_STDCALL,r,D2R_SHIM_FULL}
#define STUB_ROW(n,k,r) {#n,a_##n,k,D2R_CONV_STDCALL,r,D2R_SHIM_STUB}
#define PATH2(n,k) ROW(n,k,"guest path resolved against the files-lane root, " \
                        "then the files adapter applies it")
static const d2r_import_gap_entry table[] = {
    PATH2(DeleteFileA,1), PATH2(CreateDirectoryA,2), PATH2(RemoveDirectoryA,1),
    PATH2(MoveFileA,2),
    ROW(SetEndOfFile,1,"forwards to the files-lane SetEndOfFile state"),
    ROW(GetDriveTypeA,1,"drive-type probe answered from the files-lane state"),
    ROW(GetDiskFreeSpaceA,5,"free-space probe answered from the files-lane "
        "state"),
    ROW(GetComputerNameA,2,"fixed proto computer name from the environment "
        "state"),
    ROW(GetEnvironmentVariableA,3,"variable read from the environment block "
        "state"),
    ROW(SetEnvironmentVariableA,2,"variable written to the environment block "
        "state"),
    ROW(GetPrivateProfileIntA,4,"profile read from the arena-backed profile "
        "state"),
    ROW(GetPrivateProfileStringA,6,"profile read from the arena-backed "
        "profile state"),
    ROW(GetProfileStringA,5,"profile read from the arena-backed profile "
        "state (Win16-style alias)"),
    ROW(GetWindowsDirectoryA,2,"bring-up contract: fixed system root "
        "C:\\Windows"),
    ROW(GetTempPathA,2,"bring-up contract: fixed temp directory C:\\Temp\\"),
    ROW(GetTempFileNameA,4,"temp file names generated in the files-lane "
        "state"),
    ROW(RtlUnwind,4,"SEH unwinding does not exist in the lifted model; the "
        "body is a documented no-op"),
    STUB_ROW(GetThreadContext,2,"deliberately unavailable: no fabricated thread "
        "context; LastError 120 (ERROR_CALL_NOT_IMPLEMENTED), outputs "
        "untouched"),
    STUB_ROW(DuplicateHandle,7,"deliberately unavailable: no handle duplication "
        "across the arena boundary; LastError 120, outputs untouched"),
    ROW(GetLogicalDriveStringsA,2,"bring-up contract: single fixed drive C:\\"),
    ROW(GetVolumeInformationA,8,"bring-up contract: one fixed case-preserving "
        "NTFS volume (D2RECOMP)"),
    PATH2(GetFullPathNameA,4),
};
const d2r_import_gap_entry *d2r_import_gap_table(uint32_t *count) {
    if (count) *count=sizeof table/sizeof table[0];
    return table;
}
int d2r_register_import_gap(void) {
    uint32_t n; const d2r_import_gap_entry *t=d2r_import_gap_table(&n);
    for (uint32_t i=0;i<n;i++)
        if (d2r_register_shim_ex("KERNEL32.dll",t[i].name,t[i].fn,t[i].nargs,
                                 t[i].conv,"import_gap",t[i].reason,
                                 t[i].level)) return -1;
    return (int)n;
}
