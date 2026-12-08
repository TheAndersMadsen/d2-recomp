/* Authored synthetic PE; every supplemental adapter runs through dispatch. */
#define D2R_NO_WIN32_ALIASES 1
#include "d2r/import_gap_adapters.h"
#include "d2r/winshim.h"
#include "d2r/kernel32_files_adapters.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#define BASE 0x400000u
#define RDATA 0x2000u
static const d2r_import_gap_entry *entries;
static d2r_memory *mem;
static d2r_cpu cpu;
static d2r_pe_image *img;
static unsigned calls;
/* Standalone files-lane convention: this test owns no event handles. */
int d2r_kernel32_sync_close_handle(uint32_t h) { (void)h; return -1; }
static uint32_t invoke(const char *name, const uint32_t *a) {
    unsigned i=0; while (i<22 && strcmp(entries[i].name,name)) i++;
    assert(i<22);
    uint32_t esp=0x9000;
    d2r_reg_put(&cpu,D2R_REG_ESP,4,esp);
    d2r_store32(mem,esp,0x123456,0);
    for(unsigned j=0;j<entries[i].nargs;j++) d2r_store32(mem,esp+4+4*j,a[j],0);
    d2r_dispatch(&cpu,d2r_pe_thunk_at(img,i)->thunk_addr,0);
    assert(d2r_reg_get(&cpu,D2R_REG_ESP,4)==esp+4+4*entries[i].nargs);
    assert(d2r_reg_get(&cpu,D2R_REG_EIP,4)==0x123456);
    calls++;
    return (uint32_t)d2r_reg_get(&cpu,D2R_REG_EAX,4);
}
#define CALL(n,...) invoke(n,(uint32_t[]){__VA_ARGS__})
static void text(uint32_t p,const char *s) { d2r_mem_write_proto_seed(mem,p,s,(uint32_t)strlen(s)+1,0); }
static uint8_t pe[0x1000];
static void p16(uint32_t o, uint32_t v) { pe[o] = (uint8_t)v; pe[o + 1] = (uint8_t)(v >> 8); }
static void p32(uint32_t o, uint32_t v) { p16(o, v & 0xFFFF); p16(o + 2, v >> 16); }

static uint32_t build_pe(void) {
    memset(pe, 0, sizeof pe);
    pe[0] = 'M'; pe[1] = 'Z'; p32(0x3C, 0x40);
    memcpy(pe + 0x40, "PE\0\0", 4);
    uint32_t coff = 0x44, opt = coff + 20, sect = opt + 224;
    p16(coff, 0x014C); p16(coff + 2, 2); p16(coff + 16, 224); p16(coff + 18, 0x0102);
    p16(opt, 0x010B); p32(opt + 16, 0x1000); p32(opt + 28, BASE);
    p32(opt + 32, 0x1000); p32(opt + 36, 0x200); p16(opt + 40, 4); p16(opt + 48, 4);
    p32(opt + 56, 0x3000); p32(opt + 60, 0x400); p16(opt + 68, 3); p32(opt + 92, 16);
    p32(opt + 96 + 8, RDATA); p32(opt + 96 + 12, 0x28);          /* import dir */
    static const struct { const char *n; uint32_t va, raw, rawsz, chars; } s[2] = {
        {".text", 0x1000, 0x400, 0x200, 0x60000020u},
        {".rdata", RDATA, 0x600, 0xA00, 0x40000040u}};
    for (int i = 0; i < 2; i++) {
        uint32_t o = sect + 40u * (uint32_t)i;
        memcpy(pe + o, s[i].n, strlen(s[i].n));
        p32(o + 8, 0x1000); p32(o + 12, s[i].va); p32(o + 16, s[i].rawsz);
        p32(o + 20, s[i].raw); p32(o + 36, s[i].chars);
    }
    pe[0x400] = 0xC3;
    uint32_t r = 0x600;                       /* file offset of .rdata */
    p32(r + 0, RDATA + 0x040);                /* OriginalFirstThunk */
    p32(r + 12, RDATA + 0x1F0);               /* Name               */
    p32(r + 16, RDATA + 0x100);               /* FirstThunk (IAT)   */
    memcpy(pe + r + 0x1F0, "KERNEL32.dll", 13);
    uint32_t hn = 0x200;
    for (uint32_t i = 0; i < 22; i++) {
        p32(r + 0x040 + 4 * i, RDATA + hn);
        p32(r + 0x100 + 4 * i, RDATA + hn);
        size_t len = strlen(entries[i].name) + 1;
        memcpy(pe + r + hn + 2, entries[i].name, len);
        hn += (uint32_t)(2 + len + 1) & ~1u;
    }
    return sizeof pe;
}


int main(void) {
    uint32_t count; entries=d2r_import_gap_table(&count); assert(count==22);
    mem=d2r_mem_reserve(); assert(mem);
    assert(d2r_mem_map(mem,0x1000,0x10000,D2R_PROT_READ|D2R_PROT_WRITE)==0);
    d2r_dispatch_init(mem,NULL,0); d2r_cpu_init(&cpu,mem);
    assert(d2r_pe_load(mem,pe,build_pe(),0,&img)==0);
    assert(d2r_dispatch_add_image(img)==0);
    /* Independent SDK stack-byte expectations, in table order. */
    const int bytes[]={4,8,4,8,4,4,20,8,12,8,16,24,20,8,8,16,16,8,28,8,32,16};
    d2r_import_contract contracts[22];
    for(unsigned i=0;i<22;i++) { assert(entries[i].nargs*4==(unsigned)bytes[i]);
        contracts[i]=(d2r_import_contract){"kernel32.dll",entries[i].name,0,D2R_CONTRACT_STDCALL,bytes[i]}; }
    d2r_dispatch_set_contracts(contracts,22); assert(d2r_register_import_gap()==22);
    mkdir("build/sol-import-gap-tests/sandbox",0700);
    d2r_file_set_root("build/sol-import-gap-tests/sandbox");
    text(0x1000,"dir"); text(0x1100,"dir/file"); text(0x1200,"dir/moved");
    assert(CALL("CreateDirectoryA",0x1000,0)==1);
    uint32_t h=d2r_CreateFileA("dir/file",D2R_GENERIC_WRITE,0,D2R_CREATE_ALWAYS,0); assert(h!=0xffffffffu);
    assert(CALL("SetEndOfFile",h)==1); assert(d2r_CloseHandle(h));
    assert(CALL("MoveFileA",0x1100,0x1200)==1);
    assert(CALL("DeleteFileA",0x1200)==1);
    assert(CALL("RemoveDirectoryA",0x1000)==1);
    assert(CALL("SetEndOfFile",0xffffffffu)==0);
    assert(CALL("GetDriveTypeA",0)==3);
    assert(CALL("GetDiskFreeSpaceA",0,0x2000,0x2004,0x2008,0x200c)==1);
    assert(d2r_load32(mem,0x2004,0)==512);
    d2r_store32(mem,0x2010,32,0);
    assert(CALL("GetComputerNameA",0x2200,0x2010)==1);
    assert(strcmp(d2r_mem_host_ptr(mem,0x2200,9),"D2RECOMP")==0);
    text(0x1000,"D2R_GAP_TEST"); text(0x1100,"value");
    assert(CALL("SetEnvironmentVariableA",0x1000,0x1100)==1);
    assert(CALL("GetEnvironmentVariableA",0x1000,0x2200,32)==5);
    assert(strcmp(d2r_mem_host_ptr(mem,0x2200,6),"value")==0);
    assert(CALL("SetEnvironmentVariableA",0x1000,0)==1);
    assert(CALL("GetEnvironmentVariableA",0x1000,0x2200,32)==0);
    text(0x1000,"section"); text(0x1100,"key"); text(0x1200,"gap.ini"); text(0x1300,"fallback");
    assert(d2r_WritePrivateProfileStringA(mem,"section","key","23","gap.ini"));
    assert(CALL("GetPrivateProfileIntA",0x1000,0x1100,7,0x1200)==23);
    assert(CALL("GetPrivateProfileStringA",0x1000,0x1100,0x1300,0x2200,32,0x1200)==2);
    assert(strcmp(d2r_mem_host_ptr(mem,0x2200,3),"23")==0);
    assert(CALL("GetProfileStringA",0x1000,0x1100,0x1300,0x2200,32)==8);
    assert(CALL("GetWindowsDirectoryA",0x2200,32)==10);
    assert(CALL("GetTempPathA",32,0x2200)==8);
    assert(strcmp(d2r_mem_host_ptr(mem,0x2200,9),"C:\\Temp\\")==0);
    assert(CALL("GetTempPathA",0,0)==9);
    assert(CALL("GetWindowsDirectoryA",0,0)==11);
    text(0x1000,"."); text(0x1100,"gap");
    assert(CALL("GetTempFileNameA",0x1000,0x1100,42,0x2200)==42);
    assert(CALL("RtlUnwind",0,0,0,0)==0);
    d2r_store32(mem,0x2200,0xa5a5a5a5,0);
    assert(CALL("GetThreadContext",0,0x2200)==0 && d2r_GetLastError()==120);
    assert(CALL("DuplicateHandle",0,0,0,0x2200,0,0,0)==0 && d2r_GetLastError()==120);
    assert(d2r_load32(mem,0x2200,0)==0xa5a5a5a5);
    assert(CALL("GetLogicalDriveStringsA",0,0)==5);
    assert(CALL("GetLogicalDriveStringsA",5,0x2200)==4);
    assert(memcmp(d2r_mem_host_ptr(mem,0x2200,5),"C:\\",4)==0);
    assert(d2r_load8(mem,0x2204,0)==0);
    assert(CALL("GetVolumeInformationA",0,0x2200,32,0x2000,0x2004,0x2008,0x2400,32)==1);
    assert(strcmp(d2r_mem_host_ptr(mem,0x2400,5),"NTFS")==0);
    assert(strcmp(d2r_mem_host_ptr(mem,0x2200,9),"D2RECOMP")==0);
    assert(CALL("GetVolumeInformationA",0,0x2200,1,0,0,0,0,0)==0);
    assert(CALL("DeleteFileA",0xfffffff0u)==0 && d2r_GetLastError()==87);
    text(0x1000,"dir/../file");
    assert(CALL("GetFullPathNameA",0x1000,0,0,0)==8);
    assert(CALL("GetFullPathNameA",0x1000,32,0x2300,0x2000)==7);
    assert(strcmp(d2r_mem_host_ptr(mem,0x2300,8),"C:\\file")==0);
    assert(d2r_load32(mem,0x2000,0)==0x2303);
    assert(d2r_DeleteFileA("gap.ini"));
    d2r_dispatch_shutdown(); d2r_registry_reset(); d2r_file_set_root(NULL);
    cpu.mem=NULL; img=NULL; assert(d2r_mem_destroy(mem)==0);
    printf("import_gap: PASS 22 adapters, %u dispatcher calls, exact stdcall frames\n",calls);
    return 0;
}
