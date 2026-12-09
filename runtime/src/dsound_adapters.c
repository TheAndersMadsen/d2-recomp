/* Portable DirectSound subset for the game's software stereo fallback.
 * API contracts and limitations: docs/reversing/adapters/AUDIO.md. */
#include "d2r/dsound_adapters.h"
#include "d2r/dispatch.h"
#include "d2r/winshim.h"
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#define OK 0u
#define INVALID 0x80070057u
#define NOINTERFACE 0x80004002u
#define NOMEM 0x8007000Eu
#define NOAGG 0x80040110u
#define NODRIVER 0x88780078u
#define CONTROL 0x8878001Eu
#define INVALIDCALL 0x88780032u
#define PRIORITY 0x88780046u
#define BADFORMAT 0x88780064u
#define INITIALIZED 0x88780082u
#define UNSUPPORTED 0x80004001u
#define PRIMARY 1u
#define HARDWARE 4u
#define SOFTWARE 8u
#define CTRL3D 0x10u
#define FREQUENCY 0x20u
#define PAN 0x40u
#define VOLUME 0x80u
#define NOTIFY 0x100u
#define CHUNK 256u
#define MAX_BYTES (16u * 1024u * 1024u)
#define DEV_TABLE (D2R_DSOUND_REGION + 0x800u)
#define BUF_TABLE (D2R_DSOUND_REGION + 0x840u)
#define DESCRIPTION (D2R_DSOUND_REGION + 0x900u)
#define MODULE (D2R_DSOUND_REGION + 0x940u)
#define PC D2R_DSOUND_REGION

typedef struct format {
    uint16_t channels, bits, align;
    uint32_t rate;
} format;
typedef struct storage {
    uint32_t guest, bytes, refs;
    uint8_t *pcm;
    uint32_t lock_owner, offset, n1, n2;
} storage;
typedef struct object {
    uint32_t guest, refs, flags, level, parent;
    int device, playing, looping;
    format fmt;
    storage *data;
    int32_t volume, pan;
    uint32_t frequency;
    uint64_t pos; /* 32.32 source frames; never derived from wall time */
    int16_t scratch[CHUNK * 2];
} object;
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static d2r_memory *memory;
static d2r_mixer *mixer;
static d2r_dsound_mode mode;
static int paused, retiring;
/* Record ownership BEFORE allocating guest memory. Failed releases remain
 * reachable even after COM Release or creation rollback discards the object. */
typedef struct guest_allocation {
    uint32_t address;
    struct guest_allocation *next;
} guest_allocation;
static guest_allocation *allocations;
/* Lifecycle is serialized by the host, separately from render/COM locking.
 * Never hold mutex while joining a renderer: it may be waiting for mutex. */
static d2r_dsound_output_hooks output_hooks;
static void *output_stream, *output_user, *output_pause_stream;
static d2r_dsound_output_pause_fn output_pause_fn;
static object objects[D2R_DSOUND_MAX_BUFFERS + 16];

/* Auxiliary 48 kHz stereo S16 ring (~2.0 s) mixed directly in render(). */
#define D2R_DSOUND_AUX_CAP (48000u * 2u)
static pthread_mutex_t aux_mutex = PTHREAD_MUTEX_INITIALIZER;
static int16_t  aux_ring[D2R_DSOUND_AUX_CAP * 2u];
static uint32_t aux_rpos, aux_wpos, aux_count;
static const uint8_t iid_unknown[16] = {0,0,0,0,0,0,0,0,0xc0,0,0,0,0,0,0,0x46};
static const uint8_t iid_device[16] = {0x83,0xfa,0x9a,0x27,0x81,0x49,0xce,0x11,0xa5,0x21,0,0x20,0xaf,0x0b,0xe5,0x60};
static const uint8_t iid_buffer[16] = {0x85,0xfa,0x9a,0x27,0x81,0x49,0xce,0x11,0xa5,0x21,0,0x20,0xaf,0x0b,0xe5,0x60};
static uint32_t rd(uint32_t a) { return d2r_load32(memory, a, PC); }
static void wr(uint32_t a, uint32_t v) { d2r_store32(memory, a, v, PC); }
static int valid(uint32_t a, uint32_t n) {
    return a && n && d2r_mem_is_mapped(memory, a, n);
}
static uint32_t alloc_guest(uint32_t n) {
    guest_allocation *record = malloc(sizeof *record);
    if (!record) return 0;
    uint32_t address = d2r_VirtualAlloc(memory, 0, n,
        D2R_MEM_RESERVE | D2R_MEM_COMMIT, D2R_PAGE_READWRITE);
    if (!address) { free(record); return 0; }
    record->address = address; record->next = allocations;
    allocations = record;
    return address;
}
static void free_guest(uint32_t a) {
    /* Shutdown drains the ledger once after dropping the native objects. */
    if (!a || retiring) return;
    guest_allocation **link = &allocations;
    while (*link && (*link)->address != a) link = &(*link)->next;
    if (*link && d2r_VirtualFree(memory, a, 0, D2R_MEM_RELEASE)) {
        guest_allocation *record = *link;
        *link = record->next; free(record);
    }
}
static object *find(uint32_t guest) {
    for (size_t i = 0; i < sizeof objects / sizeof objects[0]; ++i)
        if (objects[i].refs && objects[i].guest == guest) return &objects[i];
    return NULL;
}
static object *new_object(int device) {
    for (size_t i = 0; i < sizeof objects / sizeof objects[0]; ++i) {
        object *o = &objects[i];
        if (o->refs) continue;
        uint32_t guest = alloc_guest(4);
        if (!guest) return NULL;
        memset(o, 0, sizeof *o);
        o->guest = guest; o->refs = 1; o->device = device; o->level = 1;
        wr(guest, device ? DEV_TABLE : BUF_TABLE);
        return o;
    }
    return NULL;
}
static void release(object *o) {
    if (--o->refs) return;
    uint32_t parent = o->parent;
    if (o->data) {
        storage *s = o->data;
        if (s->lock_owner == o->guest) s->lock_owner = 0;
        if (!--s->refs) { free_guest(s->guest); free(s->pcm); free(s); }
    }
    free_guest(o->guest);
    memset(o, 0, sizeof *o);
    object *p = find(parent);
    if (p) release(p);
}
static int read_format(uint32_t a, format *f) {
    if (!valid(a, 16)) return 0;
    if (d2r_load16(memory, a, PC) != 1) return 0;
    f->channels = d2r_load16(memory, a + 2, PC);
    f->rate = rd(a + 4);
    f->align = d2r_load16(memory, a + 12, PC);
    f->bits = d2r_load16(memory, a + 14, PC);
    return (f->channels == 1 || f->channels == 2) &&
        (f->bits == 8 || f->bits == 16) && f->rate >= 100 &&
        f->rate <= 200000 && f->align == f->channels * (f->bits / 8) &&
        rd(a + 8) == f->rate * f->align;
}
static void write_format(uint32_t a, format f) {
    d2r_store16(memory, a, 1, PC);
    d2r_store16(memory, a+2, f.channels, PC);
    wr(a+4, f.rate); wr(a+8, f.rate*f.align);
    d2r_store16(memory, a+12, f.align, PC);
    d2r_store16(memory, a+14, f.bits, PC);
    d2r_store16(memory, a+16, 0, PC);
}
static uint32_t cursor(object *o) {
    return (uint32_t)(o->pos >> 32) * o->fmt.align;
}
static uint32_t write_cursor(object *o) {
    uint32_t p = cursor(o);
    if (!o->playing || (o->flags & PRIMARY)) return p;
    uint32_t frames = o->data->bytes / o->fmt.align;
    uint32_t lead = o->frequency / 100; /* conservative 10 ms write lead */
    if (lead >= frames) lead = frames - 1;
    return (p + lead * o->fmt.align) % o->data->bytes;
}
static uint32_t create_buffer(object *dev, const uint32_t *a) {
    if (!valid(a[2], 4)) return INVALID;
    wr(a[2], 0);
    if (a[3]) return NOAGG;
    if (!valid(a[1], 20)) return INVALID;
    uint32_t size = rd(a[1]), flags = rd(a[1]+4), bytes = rd(a[1]+8);
    if ((size != 20 && size != 36) || !valid(a[1], size) || rd(a[1]+12)) return INVALID;
    if ((flags & HARDWARE) && (flags & SOFTWARE)) return INVALID;
    /* Force the game's tested two-dimensional fallback. No fake EAX/3D caps. */
    if (flags & (CTRL3D | NOTIFY | HARDWARE)) return CONTROL;
    format f = {2, 16, 4, 22050};
    if (flags & PRIMARY) {
        if (bytes || rd(a[1]+16)) return INVALID;
        for (size_t i=0; i<sizeof objects/sizeof objects[0]; ++i)
            if (objects[i].refs && objects[i].parent == dev->guest &&
                (objects[i].flags & PRIMARY)) {
                objects[i].refs++; wr(a[2], objects[i].guest); return OK;
            }
        bytes = 65536;
    } else {
        if (!read_format(rd(a[1]+16), &f)) return BADFORMAT;
        if (bytes < f.align || bytes > MAX_BYTES || bytes % f.align) return INVALID;
    }
    object *o = new_object(0);
    if (!o) return NOMEM;
    storage *s = calloc(1, sizeof *s);
    if (s) {
        s->pcm = malloc(bytes); s->guest = alloc_guest(bytes);
        s->bytes = bytes; s->refs = 1;
    }
    if (!s || !s->pcm || !s->guest) {
        if (s) { free_guest(s->guest); free(s->pcm); free(s); }
        release(o); return NOMEM;
    }
    memset(s->pcm, f.bits == 8 ? 128 : 0, bytes);
    /* Guest buffer contents become audible only after Unlock. */
    o->data=s; o->fmt=f; o->frequency=f.rate; o->flags=(flags & ~HARDWARE) | SOFTWARE;
    o->parent=dev->guest; dev->refs++;
    wr(a[2], o->guest);
    return OK;
}
static uint32_t query(object *o, const uint32_t *a) {
    if (!valid(a[2],4)) return INVALID;
    wr(a[2],0);
    if (!valid(a[1],16)) return INVALID;
    uint8_t iid[16];
    for (unsigned i=0; i<16; ++i) iid[i]=d2r_load8(memory,a[1]+i,PC);
    if (memcmp(iid,iid_unknown,16) && memcmp(iid,o->device ? iid_device : iid_buffer,16))
        return NOINTERFACE;
    o->refs++; wr(a[2],o->guest); return OK;
}
static uint32_t lock_buffer(object *o, const uint32_t *a) {
    storage *s=o->data;
    if (o->flags & PRIMARY) return PRIORITY; /* primary writes not supported */
    if (!valid(a[3],4) || !valid(a[4],4) ||
        (a[5] && !valid(a[5],4)) || (a[6] && !valid(a[6],4)) ||
        (!!a[5] != !!a[6]) || (a[7] & ~3u)) return INVALID;
    if (s->lock_owner) return INVALIDCALL;
    uint32_t off=(a[7]&1) ? write_cursor(o) : a[1];
    uint32_t n=(a[7]&2) ? s->bytes : a[2];
    if (off >= s->bytes || n > s->bytes) return INVALID;
    uint32_t n1=n < s->bytes-off ? n : s->bytes-off;
    uint32_t n2=a[5] ? n-n1 : 0;
    s->lock_owner=o->guest; s->offset=off; s->n1=n1; s->n2=n2;
    wr(a[3],s->guest+off); wr(a[4],n1);
    if (a[5]) { wr(a[5],n2 ? s->guest : 0); wr(a[6],n2); }
    return OK;
}
static uint32_t unlock_buffer(object *o, const uint32_t *a) {
    storage *s=o->data;
    if (s->lock_owner != o->guest || a[1] != s->guest+s->offset ||
        a[2] > s->n1 || a[4] > s->n2 ||
        a[3] != (s->n2 ? s->guest : 0)) return INVALID;
    /* Copy under adapter mutex; render reads only this stable native shadow. */
    for (uint32_t i=0;i<a[2];++i) s->pcm[s->offset+i]=d2r_load8(memory,a[1]+i,PC);
    for (uint32_t i=0;i<a[4];++i) s->pcm[i]=d2r_load8(memory,a[3]+i,PC);
    s->lock_owner=0; return OK;
}
static uint32_t device_call(object *o, unsigned slot, const uint32_t *a) {
    switch (slot) {
    case 3: return create_buffer(o,a);
    case 4:
        if (!valid(a[1],96) || rd(a[1]) != 96) return INVALID;
        for (unsigned i=4;i<96;i+=4) wr(a[1]+i,0);
        wr(a[1]+4,0xf); /* mono/stereo + 8/16-bit primary; no hardware/3D */
        wr(a[1]+8,100); wr(a[1]+12,200000); wr(a[1]+20,1); return OK;
    case 5: {
        if (!valid(a[2],4)) return INVALID;
        wr(a[2],0);
        object *src=find(a[1]);
        if (!src || src->device || src->parent != o->guest) return INVALID;
        if (src->flags & PRIMARY) return INVALIDCALL;
        object *dst=new_object(0);
        if (!dst) return NOMEM;
        dst->flags=src->flags; dst->fmt=src->fmt; dst->frequency=src->fmt.rate;
        dst->parent=o->guest; o->refs++; dst->data=src->data; dst->data->refs++;
        wr(a[2],dst->guest); return OK;
    }
    case 6:
        if (!a[1] || a[2]<1 || a[2]>4) return INVALID;
        if (a[2]==4) return UNSUPPORTED;
        o->level=a[2]; return OK;
    case 7: return o->level >= 2 ? OK : PRIORITY;
    case 8: if (!valid(a[1],4)) return INVALID; wr(a[1],4); return OK; /* stereo */
    case 9: return a[1]==4 ? OK : UNSUPPORTED;
    case 10: return INITIALIZED;
    default: return INVALIDCALL;
    }
}
static uint32_t buffer_call(object *o, unsigned slot, const uint32_t *a) {
    switch (slot) {
    case 3:
        if (!valid(a[1],20) || rd(a[1]) != 20) return INVALID;
        wr(a[1]+4,o->flags); wr(a[1]+8,o->data->bytes);
        wr(a[1]+12,0); wr(a[1]+16,0); return OK;
    case 4:
        if ((a[1] && !valid(a[1],4)) || (a[2] && !valid(a[2],4))) return INVALID;
        if (a[1]) wr(a[1],cursor(o));
        if (a[2]) wr(a[2],write_cursor(o));
        return OK;
    case 5:
        if ((a[3] && !valid(a[3],4)) || (!a[1] && !a[3])) return INVALID;
        if (a[1] && (a[2]<18 || !valid(a[1],18))) return INVALID;
        if (a[3]) wr(a[3],18);
        if (a[1]) write_format(a[1],o->fmt);
        return OK;
    case 6: case 7: case 8:
        if (!valid(a[1],4)) return INVALID;
        if (!(o->flags & (slot==6 ? VOLUME : slot==7 ? PAN : FREQUENCY))) return CONTROL;
        wr(a[1],slot==6 ? (uint32_t)o->volume : slot==7 ? (uint32_t)o->pan : o->frequency);
        return OK;
    case 9:
        if (!valid(a[1],4)) return INVALID;
        wr(a[1],o->playing ? 1u | (o->looping ? 4u : 0u) : 0); return OK;
    case 10: return INITIALIZED;
    case 11: return lock_buffer(o,a);
    case 12:
        if (a[1] || a[2] || (a[3]&~1u)) return INVALID;
        if ((o->flags&PRIMARY) && !(a[3]&1)) return INVALID;
        o->looping=(a[3]&1)!=0; o->playing=1; return OK;
    case 13:
        if (o->flags&PRIMARY) return INVALIDCALL;
        if (a[1]>=o->data->bytes) return INVALID;
        o->pos=(uint64_t)(a[1]/o->fmt.align)<<32; return OK;
    case 14: {
        if (!(o->flags&PRIMARY)) return INVALIDCALL;
        object *p=find(o->parent);
        if (!p || p->level<2) return PRIORITY;
        format f;
        if (!read_format(a[1],&f)) return BADFORMAT;
        o->fmt=f; o->frequency=f.rate; o->pos=0; return OK;
    }
    case 15:
        if (!(o->flags&VOLUME)) return CONTROL;
        if ((int32_t)a[1]>0 || (int32_t)a[1]<-10000) return INVALID;
        o->volume=(int32_t)a[1]; return OK;
    case 16:
        if (!(o->flags&PAN)) return CONTROL;
        if ((int32_t)a[1]>10000 || (int32_t)a[1]<-10000) return INVALID;
        o->pan=(int32_t)a[1]; return OK;
    case 17:
        if (!(o->flags&FREQUENCY)) return CONTROL;
        if (a[1] && (a[1]<100 || a[1]>200000)) return INVALID;
        o->frequency=a[1] ? a[1] : o->fmt.rate; return OK;
    case 18: o->playing=0; return OK;
    case 19: return unlock_buffer(o,a);
    case 20: return OK; /* software buffers cannot be lost */
    default: return INVALIDCALL;
    }
}
static uint32_t method(d2r_cpu *c, int device, unsigned slot, const uint32_t *a) {
    pthread_mutex_lock(&mutex);
    object *o=memory && !retiring && c->mem==memory ? find(a[0]) : NULL;
    uint32_t result=INVALID;
    if (o && o->device==device) {
        if (slot==0) result=query(o,a);
        else if (slot==1) result=++o->refs;
        else if (slot==2) { result=o->refs-1; release(o); }
        else result=device ? device_call(o,slot,a) : buffer_call(o,slot,a);
    }
    pthread_mutex_unlock(&mutex);
    return result;
}
static uint32_t create(d2r_cpu *c,const uint32_t *a) {
    pthread_mutex_lock(&mutex);
    uint32_t r=INVALID;
    if (memory && !retiring && c->mem==memory && valid(a[1],4)) {
        wr(a[1],0);
        if (a[2]) r=NOAGG;
        else if (a[0] && !valid(a[0],16)) r=INVALID;
        else if (mode==D2R_DSOUND_DISABLED) r=NODRIVER;
        else {
            /* Only default device and DSDEVID_DefaultPlayback are exposed. */
            int supported=!a[0];
            if (a[0]) {
                static const uint8_t def[16]={0,0,0xf0,0xde,0x6d,0x9c,0xed,0x47,0xaa,0xf1,0x4d,0xda,0x8f,0x2b,0x5c,3};
                uint8_t g[16], zero[16]={0};
                for (unsigned i=0;i<16;++i) g[i]=d2r_load8(memory,a[0]+i,PC);
                supported=!memcmp(g,def,16) || !memcmp(g,zero,16);
            }
            if (!supported) r=NODRIVER;
            else { object *o=new_object(1); r=o ? OK : NOMEM; if(o) wr(a[1],o->guest); }
        }
    }
    pthread_mutex_unlock(&mutex);
    return r;
}
static uint32_t enumerate(d2r_cpu *c,const uint32_t *a) {
    if (!a[0]) return INVALID;
    pthread_mutex_lock(&mutex);
    int available=memory && !retiring && c->mem==memory && mode!=D2R_DSOUND_DISABLED;
    pthread_mutex_unlock(&mutex);
    if (!available) return NODRIVER;
    uint32_t args[4]={0,DESCRIPTION,MODULE,a[1]};
    (void)d2r_call_guest(c,a[0],args,4); /* one default software device */
    return OK;
}
static void frame(d2r_cpu *c,uint32_t n,uint32_t (*fn)(d2r_cpu *,const uint32_t *)) {
    uint32_t esp=(uint32_t)d2r_reg_get(c,D2R_REG_ESP,4), a[8]={0};
    uint32_t ret=d2r_load32(c->mem,esp,PC);
    for (uint32_t i=0;i<n;++i) a[i]=d2r_load32(c->mem,esp+4+4*i,PC);
    uint32_t result=fn(c,a);
    d2r_reg_put(c,D2R_REG_EAX,4,result);
    d2r_reg_put(c,D2R_REG_ESP,4,esp+4+4*n);
    d2r_reg_put(c,D2R_REG_EIP,4,ret);
}
#define METHODS(X) \
 X(d,1,0,3) X(d,1,1,1) X(d,1,2,1) X(d,1,3,4) X(d,1,4,2) \
 X(d,1,5,3) X(d,1,6,3) X(d,1,7,1) X(d,1,8,2) X(d,1,9,2) X(d,1,10,2) \
 X(b,0,0,3) X(b,0,1,1) X(b,0,2,1) X(b,0,3,2) X(b,0,4,3) \
 X(b,0,5,4) X(b,0,6,2) X(b,0,7,2) X(b,0,8,2) X(b,0,9,2) \
 X(b,0,10,3) X(b,0,11,8) X(b,0,12,4) X(b,0,13,2) X(b,0,14,2) \
 X(b,0,15,2) X(b,0,16,2) X(b,0,17,2) X(b,0,18,1) X(b,0,19,5) X(b,0,20,1)
#define WRAPPER(p,d,s,n) \
 static uint32_t p##s(d2r_cpu *c,const uint32_t *a) {return method(c,d,s,a);} \
 static void entry_##p##s(d2r_cpu *c) {frame(c,n,p##s);}
METHODS(WRAPPER)
#undef WRAPPER
static void entry_create(d2r_cpu *c) { frame(c,3,create); }
static void entry_enumerate(d2r_cpu *c) { frame(c,2,enumerate); }
#define METHOD_VA(d,s) (D2R_DSOUND_REGION+0x200u+(uint32_t)((d)?(s):11+(s))*16u)
#define TARGET(p,d,s,n) {METHOD_VA(d,s),entry_##p##s},
static const d2r_target targets[]={
    {D2R_DSOUND_CREATE_VA,entry_create},{D2R_DSOUND_ENUMERATE_VA,entry_enumerate},
    METHODS(TARGET)
};
#undef TARGET
const d2r_target *d2r_dsound_targets(uint32_t *count) {
    if (count) *count=(uint32_t)(sizeof targets/sizeof targets[0]);
    return targets;
}
int d2r_register_dsound_adapters(void) {
    int r=0;
    r |= d2r_register_shim_ex("dsound.dll","DirectSoundCreate",create,3,D2R_CONV_STDCALL,
                              "dsound",
                              "native DirectSoundCreate COM adapter (opt-in "
                              "media lane; guest addresses are data "
                              "identities, no guest code generated)",
                              D2R_SHIM_FULL);
    r |= d2r_register_shim_ex("dsound.dll","DirectSoundEnumerateA",enumerate,2,D2R_CONV_STDCALL,
                              "dsound",
                              "native DirectSoundEnumerateA adapter: one "
                              "device row, guest buffer bounds-checked",
                              D2R_SHIM_FULL);
    r |= d2r_register_shim_ordinal_ex("dsound.dll",1,create,3,D2R_CONV_STDCALL,
                              "dsound",
                              "native DirectSoundCreate on the verified "
                              "ordinal #1 (same body as the name row)",
                              D2R_SHIM_FULL);
    r |= d2r_register_shim_ordinal_ex("dsound.dll",2,enumerate,2,D2R_CONV_STDCALL,
                              "dsound",
                              "native DirectSoundEnumerateA on the verified "
                              "ordinal #2 (same body as the name row)",
                              D2R_SHIM_FULL);
    return r ? -1 : 0;
}
int d2r_dsound_init(d2r_memory *mem,d2r_dsound_mode requested) {
    if (!mem || requested<D2R_DSOUND_MIX || requested>D2R_DSOUND_DISABLED) return -1;
    pthread_mutex_lock(&mutex);
    if (memory || !d2r_mem_is_free(mem,D2R_DSOUND_REGION,4096)) {
        pthread_mutex_unlock(&mutex); return -1;
    }
    d2r_mixer *m=d2r_mixer_create(D2R_DSOUND_MAX_BUFFERS+16);
    if (!m || d2r_mem_map(mem,D2R_DSOUND_REGION,4096,D2R_PROT_READ|D2R_PROT_WRITE)) {
        d2r_mixer_destroy(m); pthread_mutex_unlock(&mutex); return -1;
    }
    memory=mem; mixer=m; mode=requested; paused=0; retiring=0;
    for (unsigned i=0;i<11;++i) wr(DEV_TABLE+4*i,METHOD_VA(1,i));
    for (unsigned i=0;i<21;++i) wr(BUF_TABLE+4*i,METHOD_VA(0,i));
    static const char desc[]="D2R native software audio", module[]="d2r_audio";
    for (unsigned i=0;i<sizeof desc;++i) d2r_store8(mem,DESCRIPTION+i,(uint8_t)desc[i],PC);
    for (unsigned i=0;i<sizeof module;++i) d2r_store8(mem,MODULE+i,(uint8_t)module[i],PC);
    pthread_mutex_unlock(&mutex); return 0;
}
int d2r_dsound_output_open(const d2r_dsound_output_hooks *hooks, void *user) {
    if (!hooks || !hooks->open || !hooks->start || !hooks->close)
        return -1;
    pthread_mutex_lock(&mutex);
    int ready=memory && !retiring && mode==D2R_DSOUND_MIX && !output_stream;
    pthread_mutex_unlock(&mutex);
    if (!ready) return -1;
    d2r_dsound_output_hooks h=*hooks;
    void *stream=h.open(user,d2r_dsound_render_callback,NULL);
    if (!stream) return -1;
    if (h.start(user,stream)) { h.close(user,stream); return -1; }
    pthread_mutex_lock(&mutex);
    output_hooks=h; output_user=user; output_stream=stream;
    d2r_dsound_output_pause_fn pfn=(output_pause_stream==stream) ? output_pause_fn : NULL;
    int is_paused=paused;
    pthread_mutex_unlock(&mutex);
    if (is_paused && pfn) pfn(user, stream, 1);
    return 0;
}
void d2r_dsound_output_set_pause_hook(void *stream, d2r_dsound_output_pause_fn fn) {
    pthread_mutex_lock(&mutex);
    output_pause_stream=stream;
    output_pause_fn=fn;
    pthread_mutex_unlock(&mutex);
}
void d2r_dsound_output_close(void) {
    pthread_mutex_lock(&mutex);
    void *stream=output_stream;
    void *user=output_user;
    void (*close_fn)(void *, void *)=output_hooks.close;
    output_stream=NULL; output_user=NULL;
    output_pause_stream=NULL; output_pause_fn=NULL;
    memset(&output_hooks,0,sizeof output_hooks);
    pthread_mutex_unlock(&mutex);
    if (!stream || !close_fn) return;
    close_fn(user,stream);
}
int d2r_dsound_try_shutdown(void) {
    /* Preserve the output hook contract: final callbacks can still render
     * live objects until close has joined them. Lifecycle is host-serialized. */
    d2r_dsound_output_close();
    d2r_dsound_aux_flush();
    pthread_mutex_lock(&mutex);
    if (memory) {
        retiring=1;
        for (size_t i=0;i<sizeof objects/sizeof objects[0];++i)
            if (objects[i].refs && !objects[i].device) {
                objects[i].refs=1; release(&objects[i]);
            }
        for (size_t i=0;i<sizeof objects/sizeof objects[0];++i)
            if (objects[i].refs) { objects[i].refs=1; release(&objects[i]); }
        d2r_mixer_destroy(mixer); mixer=NULL;
        guest_allocation **link = &allocations;
        while (*link) {
            guest_allocation *record = *link;
            if (d2r_VirtualFree(memory, record->address, 0, D2R_MEM_RELEASE)) {
                *link = record->next; free(record);
            } else link = &record->next;
        }
        /* Keep the fixed page until all object/PCM allocations are gone. */
        if (!allocations && !d2r_mem_unmap(memory,D2R_DSOUND_REGION,4096)) {
            memory=NULL; retiring=0;
        }
    }
    int complete = memory == NULL;
    pthread_mutex_unlock(&mutex);
    return complete;
}
void d2r_dsound_shutdown(void) {
    (void)d2r_dsound_try_shutdown();
}
static int32_t sample(object *o,uint32_t frame_index,unsigned channel) {
    uint32_t i=frame_index*o->fmt.align+channel*(o->fmt.bits/8);
    if (o->fmt.bits==8) return ((int32_t)o->data->pcm[i]-128)*256;
    uint32_t v=o->data->pcm[i] | ((uint32_t)o->data->pcm[i+1]<<8);
    return v>=32768 ? (int32_t)v-65536 : (int32_t)v;
}
static void prepare(object *o,uint32_t frames) {
    uint32_t count=o->data->bytes/o->fmt.align;
    uint64_t end=(uint64_t)count<<32;
    uint64_t step=((uint64_t)o->frequency<<32)/D2R_MIXER_RATE;
    memset(o->scratch,0,sizeof o->scratch);
    for (uint32_t n=0;n<frames && o->playing;++n) {
        uint32_t i=(uint32_t)(o->pos>>32), next=i+1;
        if (next==count) next=o->looping ? 0 : i;
        uint32_t frac=(uint32_t)o->pos;
        for (unsigned c=0;c<o->fmt.channels;++c) {
            int32_t s=sample(o,i,c), t=sample(o,next,c);
            int64_t v=(int64_t)s*4294967296LL+(int64_t)(t-s)*frac;
            o->scratch[n*o->fmt.channels+c]=(int16_t)(v/4294967296LL);
        }
        o->pos+=step;
        if (o->pos>=end) {
            if (o->looping) o->pos%=end;
            else {o->playing=0; o->pos=0;}
        }
    }
}
static void aux_mix_into(float *out, uint32_t frames) {
    pthread_mutex_lock(&aux_mutex);
    uint32_t n = aux_count < frames ? aux_count : frames;
    for (uint32_t i = 0; i < n; ++i) {
        uint32_t idx = (aux_rpos + i) % D2R_DSOUND_AUX_CAP;
        float l = (float)aux_ring[idx * 2u + 0u] * (1.0f / 32768.0f);
        float r = (float)aux_ring[idx * 2u + 1u] * (1.0f / 32768.0f);
        float ol = out[i * 2u + 0u] + l;
        float orv = out[i * 2u + 1u] + r;
        if (ol > 1.0f) ol = 1.0f; else if (ol < -1.0f) ol = -1.0f;
        if (orv > 1.0f) orv = 1.0f; else if (orv < -1.0f) orv = -1.0f;
        out[i * 2u + 0u] = ol;
        out[i * 2u + 1u] = orv;
    }
    aux_rpos = (aux_rpos + n) % D2R_DSOUND_AUX_CAP;
    aux_count -= n;
    pthread_mutex_unlock(&aux_mutex);
}

uint32_t d2r_dsound_aux_push_s16(const int16_t *interleaved_stereo, uint32_t frames) {
    if (!interleaved_stereo || !frames) return 0u;
    pthread_mutex_lock(&aux_mutex);
    uint32_t avail = D2R_DSOUND_AUX_CAP - aux_count;
    uint32_t push = frames < avail ? frames : avail;
    for (uint32_t i = 0; i < push; ++i) {
        uint32_t idx = (aux_wpos + i) % D2R_DSOUND_AUX_CAP;
        aux_ring[idx * 2u + 0u] = interleaved_stereo[i * 2u + 0u];
        aux_ring[idx * 2u + 1u] = interleaved_stereo[i * 2u + 1u];
    }
    aux_wpos = (aux_wpos + push) % D2R_DSOUND_AUX_CAP;
    aux_count += push;
    pthread_mutex_unlock(&aux_mutex);
    return push;
}

void d2r_dsound_aux_flush(void) {
    pthread_mutex_lock(&aux_mutex);
    aux_rpos = 0u;
    aux_wpos = 0u;
    aux_count = 0u;
    pthread_mutex_unlock(&aux_mutex);
}

uint32_t d2r_dsound_aux_queued_frames(void) {
    pthread_mutex_lock(&aux_mutex);
    uint32_t q = aux_count;
    pthread_mutex_unlock(&aux_mutex);
    return q;
}

void d2r_dsound_render(float *out,uint32_t frames) {
    if (!out || !frames) return;
    pthread_mutex_lock(&mutex);
    if (retiring || paused) {
        memset(out,0,(size_t)frames*2*sizeof *out);
        pthread_mutex_unlock(&mutex);
        return;
    }
    if (!memory) {
        memset(out,0,(size_t)frames*2*sizeof *out);
    } else {
        uint32_t done=0;
        while (done<frames) {
            uint32_t chunk=frames-done;
            if (chunk>CHUNK) chunk=CHUNK;
            for (size_t i=0;i<sizeof objects/sizeof objects[0];++i) {
                object *o=&objects[i];
                if (!o->refs || o->device || !o->playing) continue;
                if (o->flags&PRIMARY) {
                    uint64_t end=(uint64_t)(o->data->bytes/o->fmt.align)<<32;
                    o->pos=(o->pos+chunk*(((uint64_t)o->frequency<<32)/D2R_MIXER_RATE))%end;
                    continue;
                }
                prepare(o,chunk);
                d2r_mixer_voice_opts opts={0};
                opts.sample.samples=o->scratch; opts.sample.frame_count=chunk;
                opts.sample.channels=o->fmt.channels; opts.sample.sample_rate=D2R_MIXER_RATE;
                opts.volume_cdb=o->volume; opts.pan=o->pan;
                /* Dedicated pool is larger than the maximum number of objects;
                 * every submitted voice expires in exactly this render pass. */
                (void)d2r_mixer_play(mixer,&opts,NULL);
            }
            d2r_mixer_render(mixer,out+(size_t)done*2,chunk);
            done+=chunk;
        }
    }
    int silent = (mode == D2R_DSOUND_SILENT);
    pthread_mutex_unlock(&mutex);
    if (silent) {
        memset(out,0,(size_t)frames*2*sizeof *out);
    } else {
        aux_mix_into(out, frames);
    }
}
void d2r_dsound_render_callback(void *user,float *out,uint32_t frames) {
    (void)user; d2r_dsound_render(out,frames);
}

void d2r_dsound_set_paused(int value) {
    pthread_mutex_lock(&mutex);
    int next=value!=0;
    int changed=(paused!=next);
    paused=next;
    d2r_dsound_output_pause_fn pfn=(output_stream && output_pause_stream==output_stream)
        ? output_pause_fn : NULL;
    void *user=output_user;
    void *stream=output_stream;
    pthread_mutex_unlock(&mutex);
    if (changed && pfn) pfn(user, stream, next);
}
