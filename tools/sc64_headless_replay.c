/* SPDX-License-Identifier: GPL-3.0-or-later
 * Port-free mGBA 0.10.5 backend for the controller replay tools.
 * Build against the matching private libmgba.a with USE_DEBUGGERS enabled.
 * The line protocol exposes only reads, writes, hardware breakpoints, continue
 * and the 64-bit emulated cycle clock. --physical disables guest writes and
 * exposes bounded button input and breakpoint-stepped update batches. Optional SRAM files are imported only
 * before boot and exported only to an explicitly configured new output file.
 * The last rendered 240x160 frame is likewise written as a binary PPM only to
 * an explicitly configured new --frame-output file, at most once per process.
 * It never modifies the ROM file or accepts SRAM bus-write commands.
 * With -DSC64_HEADLESS_PROFILE (a local benchmark build, never the shared
 * runner) P1/P0 start and stop exact per-PC cycle accounting, PS resets the
 * lowest observed stack pointers and PD dumps both, ending with END.
 * Frame accounting (same local build): PA<start>,<end>,<cat> marks the
 * halfword PCs in [start,end) as anchors of category 1..63. Each stepped
 * instruction's cycles go to the category of the last anchor PC executed,
 * or to category 0 before any anchor, or to category 64 in IRQ mode. PG
 * prints and resets the per-category counters. PX<mask> excludes anchor
 * categories (bit = category, 1..63) from the per-PC profile. PH prints
 * FNV-1a hashes of the displayed frame (pixels), and of the Mode 4 page
 * that DISPCNT selects plus the palette. PC1 also keeps per-PC cycles for
 * each category 0..31 (IRQ counts as 31) in the whole 256 KiB ROM and IWRAM; PDC dumps them
 * as "category pc cycles" lines ending with END. PR<lo>,<hi>,<id> maps a
 * code range to id 1..4095; PF then prints "FUNCS c0 c1 ... cN", the
 * profiled (not excluded) cycles of each id since the last PF, id 0 being
 * code outside every range, and resets them. */
#include <mgba/core/core.h>
#include <mgba/core/log.h>
#include <mgba/core/timing.h>
#include <mgba/debugger/debugger.h>
#include <mgba-util/vfs.h>
#ifdef SC64_HEADLESS_PROFILE
#include <mgba/internal/arm/arm.h>
#endif
#include <fcntl.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static color_t pixels[256 * 256];
static int stopped;
static uint32_t stop_address;
static void log_stderr(struct mLogger *l, int category, enum mLogLevel level,
                       const char *format, va_list args) {
    (void) l; (void) category; (void) level;
    vfprintf(stderr, format, args); fputc('\n', stderr);
}
static void entered(struct mDebugger *d, enum mDebuggerEntryReason reason,
                    struct mDebuggerEntryInfo *info) {
    (void) d;
    if (reason == DEBUGGER_ENTER_BREAKPOINT && info) {
        stopped = 1; stop_address = info->address;
    } else stopped = -1;
}
static int hexval(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}
/* No signs, whitespace, empty fields or arithmetic wrap. */
static int number(const char **cursor, unsigned base, uint32_t *out) {
    const char *p = *cursor; uint32_t n = 0; int digit, count = 0;
    while ((digit = hexval(*p)) >= 0 && (unsigned)digit < base) {
        if (n > (UINT32_MAX - (unsigned)digit) / base) return 0;
        n = n * base + (unsigned)digit; ++p; ++count;
    }
    if (!count) return 0;
    *cursor = p; *out = n; return 1;
}
#include "sc64_headless_read_bounds.h"
#ifdef SC64_HEADLESS_PROFILE
/* Read-only: cycles of each stepped instruction go to the PC it started at. */
static int profiling;
static uint64_t *prof_rom, *prof_iwram, *prof_ewram, prof_other;
static uint32_t sp_min_sys = 0xffffffffu, sp_min_irq = 0xffffffffu;
static uint8_t *anchor_rom, *anchor_iwram;
static unsigned anchor_current;
static uint64_t anchor_cycles[65], prof_exclude;
static uint64_t *cat_rom, *cat_iwram;
/* Optional function ranges (PR): per-range self cycles, read and cleared by PF. */
static uint16_t *fn_rom, *fn_iwram;
static unsigned fn_max;
static uint64_t fn_acc[4096];
static void prof_bucket(uint32_t pc, uint64_t cycles, unsigned category) {
    if (category < 64 && (prof_exclude >> category & 1)) return;
    if (fn_rom) {
        if (pc >= 0x08000000u && pc < 0x08040000u) fn_acc[fn_rom[(pc - 0x08000000u) >> 1]] += cycles;
        else if (pc >= 0x03000000u && pc < 0x03008000u) fn_acc[fn_iwram[(pc - 0x03000000u) >> 1]] += cycles;
        else fn_acc[0] += cycles;
    }
    if (pc >= 0x08000000u && pc < 0x08040000u) prof_rom[(pc - 0x08000000u) >> 1] += cycles;
    else if (pc >= 0x03000000u && pc < 0x03008000u) prof_iwram[(pc - 0x03000000u) >> 1] += cycles;
    else if (pc >= 0x02000000u && pc < 0x02040000u) prof_ewram[(pc - 0x02000000u) >> 1] += cycles;
    else prof_other += cycles;
}
static void run_step(struct mDebugger *debugger, struct mCore *core) {
    if (!profiling) { mDebuggerRun(debugger); return; }
    struct ARMCore *cpu = core->cpu;
    uint32_t pc = (uint32_t)cpu->gprs[ARM_PC] - (cpu->executionMode == MODE_THUMB ? 2u : 4u);
    uint32_t sp = (uint32_t)cpu->gprs[ARM_SP];
    if (cpu->privilegeMode == MODE_IRQ) { if (sp < sp_min_irq) sp_min_irq = sp; }
    else if (sp < sp_min_sys) sp_min_sys = sp;
    unsigned category = anchor_current;
    if (cpu->privilegeMode == MODE_IRQ) category = 64;
    else if (anchor_rom) {
        uint8_t mark = 0;
        if (pc >= 0x08000000u && pc < 0x08040000u) mark = anchor_rom[(pc - 0x08000000u) >> 1];
        else if (pc >= 0x03000000u && pc < 0x03008000u) mark = anchor_iwram[(pc - 0x03000000u) >> 1];
        if (mark) anchor_current = category = mark;
    }
    uint64_t before = mTimingGlobalTime(core->timing);
    mDebuggerRun(debugger);
    uint64_t cycles = mTimingGlobalTime(core->timing) - before;
    anchor_cycles[category] += cycles;
    prof_bucket(pc, cycles, category);
    if (cat_rom) {
        unsigned c = category < 31 ? category : 31;
        if (pc >= 0x08000000u && pc < 0x08040000u) cat_rom[c * 0x20000u + ((pc - 0x08000000u) >> 1)] += cycles;
        else if (pc >= 0x03000000u && pc < 0x03008000u) cat_iwram[c * 0x4000u + ((pc - 0x03000000u) >> 1)] += cycles;
    }
}
static uint64_t fnv(uint64_t h, uint8_t byte) { return (h ^ byte) * UINT64_C(0x100000001b3); }
static void frame_hash(struct mCore *core) {
    uint64_t shown = UINT64_C(0xcbf29ce484222325), page = shown;
    for (unsigned y = 0; y < 160; ++y)
        for (unsigned x = 0; x < 240; ++x) {
            color_t c = pixels[y * 256 + x];
            for (unsigned b = 0; b < sizeof c; ++b) shown = fnv(shown, (uint8_t)(c >> (8 * b)));
        }
    uint32_t dispcnt = core->rawRead16(core, 0x04000000u, -1);
    uint32_t base = (dispcnt & 16u) ? 0x0600a000u : 0x06000000u;
    for (uint32_t i = 0; i < 38400u; ++i) page = fnv(page, (uint8_t)core->rawRead8(core, base + i, -1));
    for (uint32_t i = 0; i < 512u; ++i) page = fnv(page, (uint8_t)core->rawRead8(core, 0x05000000u + i, -1));
    printf("HASH %016" PRIx64 " %016" PRIx64 " %04" PRIx32 "\n", shown, page, dispcnt);
}
static void prof_dump(void) {
    for (uint32_t i = 0; i < 0x20000u; ++i) if (prof_rom[i]) printf("%08x %" PRIu64 "\n", 0x08000000u + 2*i, prof_rom[i]);
    for (uint32_t i = 0; i < 0x4000u; ++i) if (prof_iwram[i]) printf("%08x %" PRIu64 "\n", 0x03000000u + 2*i, prof_iwram[i]);
    for (uint32_t i = 0; i < 0x20000u; ++i) if (prof_ewram[i]) printf("%08x %" PRIu64 "\n", 0x02000000u + 2*i, prof_ewram[i]);
    printf("other %" PRIu64 "\nsp %08x %08x\nEND\n", prof_other, sp_min_sys, sp_min_irq);
}
#else
#define run_step(debugger, core) mDebuggerRun(debugger)
#endif
static int export_sram(struct mCore *core, const char *path) {
    void *data = NULL;
    size_t size = core->savedataClone(core, &data);
    /* These games use two 16-KiB SRAM records, not emulator save states. */
    if (!path || size != 32768 || !data) { free(data); return 0; }
    FILE *file = fopen(path, "wbx");
    if (!file) { free(data); return 0; }
    int ok = fwrite(data, 1, size, file) == size;
    if (fclose(file)) ok = 0;
    free(data);
    return ok;
}
/* Read-only: copies the frontend's own video buffer; guest state is untouched.
 * mGBA stores each pixel as XBGR8 (red in the low byte). */
static int export_frame(const char *path) {
    if (!path) return 0;
    FILE *file = fopen(path, "wbx");
    if (!file) return 0;
    int ok = fprintf(file, "P6\n240 160\n255\n") > 0;
    for (int y = 0; ok && y < 160; ++y)
        for (int x = 0; ok && x < 240; ++x) {
            color_t c = pixels[y * 256 + x];
            unsigned char rgb[3] = {c & 255, (c >> 8) & 255, (c >> 16) & 255};
            ok = fwrite(rgb, 1, 3, file) == 3;
        }
    if (fclose(file)) ok = 0;
    return ok;
}
int main(int argc, char **argv) {
    int physical = argc >= 3 && !strcmp(argv[2], "--physical");
    int options = physical ? 3 : 12;
    if (argc < options || (argc - options) % 2) return 2;
    const char *save_input = NULL, *save_output = NULL, *frame_output = NULL;
    for (int i = options; i < argc; i += 2) {
        if (!strcmp(argv[i], "--save-input") && !save_input) save_input = argv[i+1];
        else if (!strcmp(argv[i], "--save-output") && !save_output) save_output = argv[i+1];
        else if (!strcmp(argv[i], "--frame-output") && !frame_output) frame_output = argv[i+1];
        else return 2;
    }
    struct { uint32_t start, size; } allowed[5];
    for (unsigned i=0; !physical && i<5; ++i) {
        const char *a=argv[2+i*2], *b=argv[3+i*2]; uint32_t start, size;
        if (!number(&a,16,&start) || *a || !number(&b,10,&size) || *b || !size ||
            start < 0x02000000 || start >= 0x02040000 || size > 0x02040000 - start) return 2;
        allowed[i].start=start; allowed[i].size=size;
        for (unsigned j=0; j<i; ++j)
            if (start < (uint64_t)allowed[j].start + allowed[j].size && allowed[j].start < start + size) return 2;
    }
    struct mLogger logger = {.log = log_stderr};
    mLogSetDefaultLogger(&logger);
    struct mCore *core = mCoreFind(argv[1]);
    if (!core || !core->init(core)) return 3;
    mCoreInitConfig(core, "sc64-headless");
    core->setVideoBuffer(core, pixels, 256);
    if (!mCoreLoadFile(core, argv[1])) return 4;
    mCoreLoadConfig(core);
    if (save_input) {
        struct VFile *file = VFileOpen(save_input, O_RDONLY);
        if (!file) return 5;
        if (file->size(file) != 32768) { file->close(file); return 5; }
        if (!core->loadTemporarySave(core, file)) { file->close(file); return 5; }
    }
    core->reset(core);
    struct mDebugger debugger = {0};
    debugger.type = DEBUGGER_CUSTOM; debugger.entered = entered;
    mDebuggerAttach(&debugger, core);
    struct { uint32_t address; ssize_t id; } points[8];
    unsigned point_count = 0;
    char line[4096];
    puts("READY"); fflush(stdout);
    while (fgets(line, sizeof(line), stdin)) {
        size_t size=strlen(line);
        if (!size || line[size-1] != '\n') {
            int ch; while ((ch=getchar()) != '\n' && ch != EOF) {}
            puts("ERR line"); fflush(stdout); continue;
        }
        line[--size]='\0';
        const char *p=line+1; uint32_t address=0, length=0;
        if (line[0] == 'm' && number(&p,16,&address) && *p++ == ',' &&
            number(&p,10,&length) && !*p && length <= 512 && sc64_headless_read_allowed(address,length,core->romSize(core))) {
            for (unsigned i = 0; i < length; ++i)
                printf("%02x", (unsigned) core->rawRead8(core, address + i, -1) & 255);
            putchar('\n');
        } else if (sc64_headless_write_allowed(physical) && line[0] == 'M' && number(&p,16,&address) && *p++ == ',' &&
                   number(&p,10,&length) && *p++ == ':' && length && length <= 512) {
            const char *data = p-1; int valid = strlen(p) == 2u * length;
            for (unsigned i = 0; valid && i < length; ++i)
                valid = hexval(data[1 + 2*i]) >= 0 && hexval(data[2 + 2*i]) >= 0;
            int permitted=0;
            for (unsigned i=0; i<5; ++i)
                if (address >= allowed[i].start && (uint64_t)address + length <= (uint64_t)allowed[i].start + allowed[i].size) permitted=1;
            if (!valid || !permitted) puts("ERR write");
            else {
                for (unsigned i = 0; i < length; ++i)
                    core->busWrite8(core, address + i, (uint8_t) (hexval(data[1+2*i])*16 + hexval(data[2+2*i])));
                puts("OK");
            }
        } else if (physical && line[0] == 'K' && number(&p,16,&address) && !*p && address<=1023u) {
            core->setKeys(core, address);
            puts("OK");
        } else if (physical && line[0] == 'U' && number(&p,10,&length) && *p++ == ',' &&
                   number(&p,16,&address) && *p++ == ',') {
            uint32_t counter_address=0;
            int valid=number(&p,16,&counter_address) && !*p && length>0 && length<=256 &&
                !(counter_address&3u) &&
                ((counter_address>=0x02000000 && counter_address<=0x0203fffcu) ||
                 (counter_address>=0x03000000 && counter_address<=0x03007ffcu));
            int registered=0;
            for(unsigned i=0;i<point_count;i++)if(points[i].address==address)registered=1;
            if(!valid || !registered || stopped!=1 || stop_address!=address) puts("ERR step");
            else {
                uint32_t before=0;
                for(unsigned j=0;j<4;j++)before|=(uint32_t)core->rawRead8(core,counter_address+j,-1)<<(8*j);
                uint64_t start=mTimingGlobalTime(core->timing);
                unsigned completed=0,stale=0;
                while(completed<length && before!=UINT32_MAX) {
                    stopped=0;debugger.state=DEBUGGER_RUNNING;
                    while(!stopped && mTimingGlobalTime(core->timing)-start<UINT64_C(17179869184))
                        run_step(&debugger, core);
                    if(stopped!=1||stop_address!=address)break;
                    uint32_t now=0;
                    for(unsigned j=0;j<4;j++)now|=(uint32_t)core->rawRead8(core,counter_address+j,-1)<<(8*j);
                    if(now==before) {if(++stale>8)break;continue;}
                    if(now!=before+1u)break;
                    before=now;completed++;stale=0;
                }
                if(completed!=length)puts("ERR step");
                else printf("STEPS %u %" PRIu32 " %" PRIu64 "\n",completed,before,mTimingGlobalTime(core->timing));
            }
#ifdef SC64_HEADLESS_PROFILE
        } else if (!strcmp(line, "P1")) {
            if (!prof_rom) { prof_rom = calloc(0x20000u, 8); prof_iwram = calloc(0x4000u, 8); prof_ewram = calloc(0x20000u, 8); }
            else { memset(prof_rom, 0, 0x20000u*8); memset(prof_iwram, 0, 0x4000u*8); memset(prof_ewram, 0, 0x20000u*8); }
            prof_other = 0; profiling = prof_rom && prof_iwram && prof_ewram;
            puts(profiling ? "OK" : "ERR profile");
        } else if (!strcmp(line, "P0")) { profiling = 0; puts("OK");
        } else if (!strcmp(line, "PS")) { sp_min_sys = sp_min_irq = 0xffffffffu; puts("OK");
        } else if (!strcmp(line, "PD") && prof_rom) { prof_dump();
        } else if (line[0] == 'P' && line[1] == 'A') {
            const char *q = line + 2; uint32_t lo = 0, hi = 0, cat = 0;
            if (!anchor_rom) { anchor_rom = calloc(0x20000u, 1); anchor_iwram = calloc(0x4000u, 1); }
            int ok = anchor_rom && anchor_iwram && number(&q,16,&lo) && *q++ == ',' && number(&q,16,&hi) &&
                     *q++ == ',' && number(&q,10,&cat) && !*q && cat >= 1 && cat <= 63 && lo < hi && !(lo & 1);
            if (ok && lo >= 0x08000000u && hi <= 0x08040000u)
                memset(anchor_rom + ((lo - 0x08000000u) >> 1), (int)cat, (hi - lo + 1) >> 1);
            else if (ok && lo >= 0x03000000u && hi <= 0x03008000u)
                memset(anchor_iwram + ((lo - 0x03000000u) >> 1), (int)cat, (hi - lo + 1) >> 1);
            else ok = 0;
            puts(ok ? "OK" : "ERR anchor");
        } else if (!strcmp(line, "PG")) {
            printf("CATS");
            for (unsigned i = 0; i < 65; ++i) printf(" %" PRIu64, anchor_cycles[i]);
            putchar('\n');
            memset(anchor_cycles, 0, sizeof anchor_cycles);
        } else if (line[0] == 'P' && line[1] == 'X') {
            const char *q = line + 2; uint32_t lo = 0, hi = 0;
            int ok = number(&q,16,&hi) && *q++ == ',' && number(&q,16,&lo) && !*q;
            if (ok) prof_exclude = ((uint64_t)hi << 32) | lo;
            puts(ok ? "OK" : "ERR mask");
        } else if (line[0] == 'P' && line[1] == 'R') {
            const char *q = line + 2; uint32_t lo = 0, hi = 0, id = 0;
            if (!fn_rom) { fn_rom = calloc(0x20000u, 2); fn_iwram = calloc(0x4000u, 2); }
            int ok = fn_rom && fn_iwram && number(&q,16,&lo) && *q++ == ',' && number(&q,16,&hi) &&
                     *q++ == ',' && number(&q,10,&id) && !*q && id >= 1 && id < 4096 && lo < hi && !(lo & 1);
            if (ok && lo >= 0x08000000u && hi <= 0x08040000u)
                for (uint32_t a = lo; a < hi; a += 2) fn_rom[(a - 0x08000000u) >> 1] = (uint16_t)id;
            else if (ok && lo >= 0x03000000u && hi <= 0x03008000u)
                for (uint32_t a = lo; a < hi; a += 2) fn_iwram[(a - 0x03000000u) >> 1] = (uint16_t)id;
            else ok = 0;
            if (ok && id > fn_max) fn_max = id;
            puts(ok ? "OK" : "ERR range");
        } else if (!strcmp(line, "PF")) {
            printf("FUNCS");
            for (unsigned i = 0; i <= fn_max; ++i) printf(" %" PRIu64, fn_acc[i]);
            putchar('\n');
            memset(fn_acc, 0, sizeof fn_acc);
        } else if (!strcmp(line, "PH")) { frame_hash(core);
        } else if (!strcmp(line, "PC1")) {
            if (!cat_rom) { cat_rom = calloc(32u * 0x20000u, 8); cat_iwram = calloc(32u * 0x4000u, 8); }
            puts(cat_rom && cat_iwram ? "OK" : "ERR profile");
        } else if (!strcmp(line, "PDC") && cat_rom) {
            for (uint32_t c = 0; c < 32; ++c) {
                for (uint32_t i = 0; i < 0x20000u; ++i) if (cat_rom[c*0x20000u+i]) printf("%u %08x %" PRIu64 "\n", c, 0x08000000u + 2*i, cat_rom[c*0x20000u+i]);
                for (uint32_t i = 0; i < 0x4000u; ++i) if (cat_iwram[c*0x4000u+i]) printf("%u %08x %" PRIu64 "\n", c, 0x03000000u + 2*i, cat_iwram[c*0x4000u+i]);
            }
            puts("END");
#endif
        } else if (line[0] == 'Z' && number(&p,16,&address) && !*p && point_count < 8) {
            struct mBreakpoint bp = {.address=address, .segment=-1, .type=BREAKPOINT_HARDWARE};
            ssize_t id = debugger.platform->setBreakpoint(debugger.platform, &bp);
            if (id < 0) puts("ERR breakpoint");
            else { points[point_count].address=address; points[point_count++].id=id; puts("OK"); }
        } else if (line[0] == 'z' && number(&p,16,&address) && !*p) {
            unsigned i;
            for (i=0; i<point_count && points[i].address != address; ++i) {}
            if (i == point_count || !debugger.platform->clearBreakpoint(debugger.platform, points[i].id)) puts("ERR breakpoint");
            else { points[i]=points[--point_count]; puts("OK"); }
        } else if (!strcmp(line, "c")) {
            uint64_t start = mTimingGlobalTime(core->timing);
            stopped = 0; debugger.state = DEBUGGER_RUNNING;
            while (!stopped && mTimingGlobalTime(core->timing) - start < UINT64_C(17179869184))
                run_step(&debugger, core);
            if (stopped == 1) printf("STOP %08x\n", stop_address);
            else puts("ERR execution");
        } else if (!strcmp(line, "t")) printf("%" PRIu64 "\n", mTimingGlobalTime(core->timing));
        else if (!strcmp(line, "s") && save_output) {
            puts(export_sram(core, save_output) ? "OK 32768" : "ERR save");
        }
        else if (!strcmp(line, "f") && frame_output) {
            puts(export_frame(frame_output) ? "OK 240 160" : "ERR frame");
            frame_output = NULL;
        }
        else if (!strcmp(line, "q")) break;
        else puts("ERR command");
        fflush(stdout);
    }
    core->detachDebugger(core); core->unloadROM(core);
    mCoreConfigDeinit(&core->config); core->deinit(core);
    return 0;
}
