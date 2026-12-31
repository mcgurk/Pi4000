/* SPDX-License-Identifier: MIT */
#include "cd32.h"
#include "cd32_eeprom.h"
#include "bm_fat.h"

static struct cd32_eeprom nv;
static uint8_t shadow[1024];
static uint32_t seq, saved, serial;
static unsigned slot, read_logs, nack_logs, unchecked;
static uint64_t deadline;
static const char *const paths[] = {"amiga/dat/cd32-a.nvr", "amiga/dat/cd32-b.nvr"};

/* Portable disk format: magic, BE generation, 1024 bytes, BE CRC32. */
struct record { uint8_t magic[4], id[4], data[1024], crc[4]; };
static struct record image, check;

static void encode(uint8_t *p, uint32_t v)
{
    for (int i = 3; i >= 0; --i, v >>= 8) p[i] = v;
}

static int read_slot(unsigned i, struct record *r)
{
    bm_file_t f;
    if (bm_fat_find(paths[i], &f)) return 0;
    if (f.is_dir || f.size != sizeof *r) return -1;
    if (bm_fat_read(&f, r, sizeof *r) != sizeof *r) return -2;
    if (memcmp(r->magic, "NVR1", 4) || cd32_be32(r->crc) != cd32_crc((const uint8_t *)r, sizeof *r-4))
        return -1;
    return 1;
}

void cd32_nv_load(void)
{
    memset(&nv, 0, sizeof nv);
    /* A wall-clock busy interval loses subsequent pages on fast guests.
     * Acknowledge immediately until a guest-time clock is available. */
    nv.write_us = 0;
    memset(nv.bytes, 0xff, sizeof nv.bytes);
    ee_reset(&nv);
    serial = saved = seq = 0;
    deadline = 0;
    slot = 1;
    unchecked = 0;
    int valid = 0;
    for (unsigned i = 0; i < 2; i++) {
        int ok = read_slot(i, &image);
        if (ok == 0 || ok == -2) unchecked |= 1u << i;
        if (ok < 0) cd32_event("NV invalid", 0, i, 0, 0);
        if (ok != 1) continue;
        uint32_t id = cd32_be32(image.id);
        if (!valid || (int32_t)(id - serial) > 0) {
            valid = 1;
            serial = id;
            slot = i;
            memcpy(nv.bytes, image.data, sizeof nv.bytes);
        }
    }
    cd32_event(valid ? "NV loaded" : "NV erased", 0, serial, 1024, cd32_crc(nv.bytes, 1024));
}

void cd32_nv_reset(void)
{
    ee_reset(&nv);
    read_logs = nack_logs = 0;
}

/* Guest CPU only. Publish the last completed page transaction, without
 * making the serial bus wait for a filesystem operation on core 2. */
uint32_t cd32_nv_io(unsigned off, unsigned n, int write, uint32_t value, uint64_t now)
{
    uint32_t before = nv.generation;
    enum ee_phase phase = nv.phase;
    unsigned old_lines = nv.lines, mask = nv.mask;
    unsigned base = nv.pos & ~15u;
    uint32_t result = ee_port(&nv, off, n, write, value, now);
    if (cd32_trace && phase == EE_DATA && nv.bits == 8 && (nv.lines & 128) && write &&
        nv.mask && nv.phase == EE_DATA && !(old_lines & 128)) {
        unsigned a = base + ((nv.pos - 1u) & 15);
        unsigned v = nv.page[a & 15];
        if (nv.bytes[a] != v)
            cd32_event("NV delta", cd32_fault_pc, a, 1, (nv.bytes[a] << 8) | v);
    }
    if (cd32_trace && phase == EE_CONTROL && nv.phase != EE_CONTROL) {
        if (nv.phase == EE_SEND && read_logs < 80) {
            read_logs++;
            cd32_event("NV read", cd32_fault_pc, nv.pos, 1, nv.bytes[nv.pos]);
        } else if (nv.phase == EE_IDLE && nack_logs < 32) {
            nack_logs++;
            cd32_event("NV NACK", cd32_fault_pc, nv.pos, 0, now < nv.ready);
        }
    }
    if (before != nv.generation) {
        __atomic_add_fetch(&seq, 1, __ATOMIC_SEQ_CST);
        for (unsigned i = 0; i < 1024; i++)
            __atomic_store_n(&shadow[i], nv.bytes[i], __ATOMIC_RELAXED);
        __atomic_add_fetch(&seq, 1, __ATOMIC_RELEASE);
        if (cd32_trace) {
            cd32_event("NV mask", cd32_fault_pc, base, 0, mask);
            for (unsigned i = 0; i < 16; i += 4)
                if (mask & (15u << i))
                    cd32_event("NV page", cd32_fault_pc, base+i, 4, cd32_be32(nv.bytes+base+i));
        }
        cd32_event("NV STOP", cd32_fault_pc, base, 0, nv.generation);
    }
    return result;
}

/* Core 2 only. Never truncate the active generation. A torn alternate
 * record is ignored at boot. Verify before advancing the active slot. */
void cd32_nv_service(uint64_t now, int force)
{
    uint32_t version = __atomic_load_n(&seq, __ATOMIC_ACQUIRE);
    if (version == saved || (version & 1) || (!force && now < deadline)) return;
    deadline = now + 1000000;
    for (unsigned i = 0; i < 1024; i++)
        image.data[i] = __atomic_load_n(&shadow[i], __ATOMIC_RELAXED);
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    if (version != __atomic_load_n(&seq, __ATOMIC_ACQUIRE)) return;
    memcpy(image.magic, "NVR1", 4);
    encode(image.id, serial + 1);
    encode(image.crc, cd32_crc((const uint8_t *)&image, sizeof image-4));
    unsigned dest = slot ^ 1;
    bm_file_t f;
    /* FAT lookup cannot distinguish absence from a directory I/O error.
     * Never truncate a previously unseen record. A cold boot can recover it. */
    int missing = bm_fat_find(paths[dest], &f);
    if (!missing && (unchecked & (1u << dest))) {
        cd32_event("NV slot unread at boot", 0, dest, 0, serial);
        deadline = now + 5000000;
        return;
    }
    int create_error = missing && bm_fat_create("amiga/dat", paths[dest] + sizeof("amiga/dat/") - 1, 0, &f);
    if (!create_error) unchecked &= ~(1u << dest);
    if (create_error || f.is_dir || bm_fat_rewrite(&f, &image, sizeof image) ||
        read_slot(dest, &check) != 1 || memcmp(&image, &check, sizeof image)) {
        cd32_event("NV save failed", 0, dest, 0, serial);
        deadline = now + 5000000;
        return;
    }
    slot = dest;
    saved = version;
    cd32_event("NV saved", 0, ++serial, 1024, cd32_crc(image.data, 1024));
}
