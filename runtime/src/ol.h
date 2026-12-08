/*
 * ol.h - Clean-room Linux x86-64 ELF64 + SysV AMD64 runtime for Fields of Mistria.
 *
 * Host stubs operate directly on Cranelift's `SeCpu *` (zero register-sync copy).
 */
#pragma once
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- exact C ABI matching jit/src/cpu.rs ---- */
#define SE_OK 0
#define SE_TARGET 2
#define SE_TAIL_PENDING 4
#define SE_RETURN_PREDICTION_CAP64 256

typedef struct {
    uint64_t base, size;
    uint8_t *data;
    int32_t writable, _pad;
} SeRegion;

typedef struct {
    uint64_t guest_return, guest_rsp_after;
    void *host_continuation;
} SeReturnPrediction64;

typedef struct SeCpu SeCpu;
typedef int32_t (*SeDispatchFn64)(SeCpu *, uint64_t);
typedef int32_t (*SeNtFn64)(SeCpu *);
typedef int32_t (*SeCpuidFn64)(void *, uint32_t, uint32_t, uint32_t *);
typedef int32_t (*SeXgetbvFn64)(void *, uint32_t, uint64_t *);

struct SeCpu {
    uint64_t r[16];          /* 0:rax 1:rcx 2:rdx 3:rbx 4:rsp 5:rbp 6:rsi 7:rdi 8..15:r8..r15 */
    uint64_t rip;
    uint64_t flags;
    uint64_t defined_flags;
    uint8_t  xmm[16][16];
    SeRegion *regions;
    size_t   region_count;
    uint64_t steps;
    uint64_t step_limit;
    int32_t  error;
    int32_t  _pad0;
    SeDispatchFn64 dispatch;
    uint32_t call_depth;
    uint32_t call_limit;
    uint64_t fs_base;        /* offset 464 (named gs_base in cpu.rs; used for Linux x86-64 FS:) */
    void    *platform_context;
    SeCpuidFn64  cpuid;
    SeXgetbvFn64 xgetbv;
    uint32_t last_error;
    uint32_t mxcsr;
    void    *execution_context;
    void    *safepoint;
    SeReturnPrediction64 return_predictions[SE_RETURN_PREDICTION_CAP64];
    uint32_t return_prediction_depth;
    uint32_t return_prediction_overflow;
    uint64_t return_prediction_hits;
    uint64_t return_prediction_misses;
    void    *region_gate;
    size_t  *region_count_shared;
};

#ifndef __cplusplus
_Static_assert(sizeof(SeCpu) == 6704, "SeCpu size mismatch with jit/src/cpu.rs");
_Static_assert(offsetof(SeCpu, rip) == 128, "SeCpu.rip offset mismatch");
_Static_assert(offsetof(SeCpu, xmm) == 152, "SeCpu.xmm offset mismatch");
_Static_assert(offsetof(SeCpu, dispatch) == 448, "SeCpu.dispatch offset mismatch");
_Static_assert(offsetof(SeCpu, fs_base) == 464, "SeCpu.fs_base offset mismatch");
_Static_assert(offsetof(SeCpu, mxcsr) == 500, "SeCpu.mxcsr offset mismatch");
#endif

/* Register indices in SeCpu.r[] */
enum {
    R_RAX = 0, R_RCX = 1, R_RDX = 2, R_RBX = 3,
    R_RSP = 4, R_RBP = 5, R_RSI = 6, R_RDI = 7,
    R_R8  = 8, R_R9  = 9, R_R10 = 10, R_R11 = 11,
    R_R12 = 12, R_R13 = 13, R_R14 = 14, R_R15 = 15
};

/* ---- System V AMD64 ABI argument & return helpers ----
 * Note: At stub entry, [rsp] holds the guest return address; stack args start at [rsp+8].
 * se_dispatch_bridge pops [rsp] (+8) and sets c->rip = ret_addr after the stub returns. */
static inline uint64_t ol_arg(const SeCpu *c, int i)
{
    switch (i) {
    case 0: return c->r[R_RDI];
    case 1: return c->r[R_RSI];
    case 2: return c->r[R_RDX];
    case 3: return c->r[R_RCX];
    case 4: return c->r[R_R8];
    case 5: return c->r[R_R9];
    default: {
        uint64_t v = 0;
        memcpy(&v, (const void *)(uintptr_t)(c->r[R_RSP] + 8ull + (uint64_t)(i - 6) * 8ull), 8);
        return v;
    }
    }
}

static inline float ol_argf(const SeCpu *c, int i)
{
    float v = 0.0f;
    if (i < 8) {
        memcpy(&v, c->xmm[i], 4);
    } else {
        memcpy(&v, (const void *)(uintptr_t)(c->r[R_RSP] + 8ull + (uint64_t)(i - 8) * 8ull), 4);
    }
    return v;
}

static inline double ol_argd(const SeCpu *c, int i)
{
    double v = 0.0;
    if (i < 8) {
        memcpy(&v, c->xmm[i], 8);
    } else {
        memcpy(&v, (const void *)(uintptr_t)(c->r[R_RSP] + 8ull + (uint64_t)(i - 8) * 8ull), 8);
    }
    return v;
}

#define A(i)   ol_arg(c, (i))
#define AP(i)  ((void *)(uintptr_t)ol_arg(c, (i)))
#define AS(i)  ((const char *)(uintptr_t)ol_arg(c, (i)))
#define AI(i)  ((int32_t)ol_arg(c, (i)))
#define AU(i)  ((uint32_t)ol_arg(c, (i)))
#define AL(i)  ((int64_t)ol_arg(c, (i)))
#define AF(i)  ol_argf(c, (i))
#define AD(i)  ol_argd(c, (i))

#define RET(v)   do { c->r[R_RAX] = (uint64_t)(v); return; } while (0)
#define RETV()   do { return; } while (0)
#define RETF(v)  do { float _f = (float)(v); memset(c->xmm[0], 0, 16); memcpy(c->xmm[0], &_f, 4); return; } while (0)
#define RETD(v)  do { double _d = (double)(v); memset(c->xmm[0], 0, 16); memcpy(c->xmm[0], &_d, 8); return; } while (0)

/* ---- HLE sentinel space ---- */
#define OL_HLE_BASE     0xE5E30000ULL
#define OL_HLE_STRIDE   16ULL
#define OL_HLE_SLOTS    16384u
#define OL_HLE_VA(idx)  (OL_HLE_BASE + (uint64_t)(idx) * OL_HLE_STRIDE)
#define OL_IS_HLE(va)   (((uint64_t)(va) - OL_HLE_BASE) < (uint64_t)OL_HLE_SLOTS * OL_HLE_STRIDE)

typedef void (*ol_fn)(SeCpu *c);
typedef struct { const char *name; ol_fn fn; } ol_export_t;

void     ol_register(const ol_export_t *tab);
ol_fn    ol_find_export(const char *name);
void     ol_register_data(const char *name, void *addr);
void    *ol_find_data(const char *name);
uint64_t ol_find_guest_sym(const char *name);
void    *ol_tls_get_addr_impl(uint64_t mod_id, uint64_t offset);
uint64_t ol_hostfn(const char *name, ol_fn fn);
const char *ol_hostfn_name(uint64_t va);
const char *ol_current_hostfn(void);

/* ---- ELF image & JIT ---- */
extern uint64_t ol_image_base, ol_image_size, ol_code_lo, ol_code_hi, ol_entry;
extern char ol_gamedir[1024];   /* directory containing FieldsOfMistria, assets.zip, libfmod*.so.14 */
extern char ol_userdir[1024];   /* writable directory for saves, config, jit_cache, logs */
extern int  ol_trace;
extern int  ol_gles_mode;
extern volatile uint64_t ol_swap_frames;

int  ol_load_fom_modules(const char *gamedir);
void ol_run_so_inits(void);
void ol_run_exe_inits(SeCpu *c, int argc, uint64_t argv_va, uint64_t envp_va);
int  ol_run(int argc, char **argv);
void ol_thread_stack_info(void **addr_out, size_t *size_out);
int  ol_dl_iterate_phdr_guest(SeCpu *c, uint64_t cb_va, uint64_t data_va);

/* Host -> guest SysV AMD64 call (allocates thread SeCpu + guest stack if needed). */
SeCpu   *ol_thread_cpu(void);
void     ol_thread_attach(SeCpu *c);
void     ol_thread_detach(void);
uint64_t ol_call(SeCpu *c, uint64_t target, int n_int, ...);
uint64_t ol_callv(SeCpu *c, uint64_t target, int n_int, const uint64_t *iargs, int n_fp, const double *fargs);

/* Symbol lookup & logging */
const char *ol_sym_name(uint64_t va, uint64_t *off_out);
void ol_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void ol_fatal(SeCpu *c, const char *fmt, ...) __attribute__((format(printf, 2, 3), noreturn));
void ol_backtrace(SeCpu *c);
void ol_dump_threads(void);

/* Subsystem registration */
void ol_register_libc(void);
void ol_register_sdl3(void);
void ol_register_gl(void);
void ol_register_fmod_steam(void);
uint64_t ol_gl_get_proc(const char *name);
uint64_t ol_gl_get_thunk_lazy(const char *name);

/* Android virtual input & lifecycle helpers (implemented in sdl3_bridge.c / fmod_steam_bridge.c) */
void fom_audio_set_paused(int paused);
void fom_inject_key(int scancode, int keycode, int down);
void fom_inject_gamepad_button(int button, int down);
void fom_inject_gamepad_axis(int axis, int16_t value);
void fom_inject_touch_mouse(float norm_x, float norm_y, int button, int state);
void fom_inject_wheel(int delta);

/* Rust JIT exports (libfomjit.a) */
extern void    w64_jit_set_log_hook(void *log_fn);
extern void    w64_jit_skip_va(uint64_t va);
extern int32_t ol_jit_init_elf(uint64_t image_base, const uint8_t *image_bytes, size_t image_size,
                               uint64_t code_lo, uint64_t code_hi,
                               const uint64_t *func_ranges_lo_hi, size_t func_range_count,
                               const char *cache_dir);
extern int32_t ol_jit_add_elf(uint64_t image_base, const uint8_t *image_bytes, size_t image_size,
                              uint64_t code_lo, uint64_t code_hi,
                              const uint64_t *func_ranges_lo_hi, size_t func_range_count);
extern int32_t w64_jit_call(SeCpu *c, uint64_t target);
extern void    w64_jit_stats(uint64_t *compiled_out, uint64_t *cached_out);

#ifdef __cplusplus
}
#endif
