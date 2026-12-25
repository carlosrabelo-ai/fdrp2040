#include "flash/flash_kv.h"

#include "flash/crc32.h"

#include <string.h>

#include "hardware/flash.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"

#define FLASH_KV_BASE_OFF (PICO_FLASH_SIZE_BYTES - FLASH_KV_REGION_SIZE)
#define FLASH_KV_SUPER_MAGIC 0x46535331u /* 'FSS1' */
#define FLASH_KV_REC_MAGIC   0x46524531u /* 'FRE1' */
#define FLASH_KV_FLAG_LIVE   0x01u
#define FLASH_KV_FLAG_TOMB   0x02u
#define FLASH_KV_ALIGN       4u

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t generation;
    uint32_t crc;
} flash_kv_super_t;

typedef struct {
    uint32_t magic;
    uint8_t flags;
    uint8_t key_len;
    uint16_t val_len;
} flash_kv_rec_hdr_t;

static uint8_t s_page[FLASH_PAGE_SIZE];
static uint32_t s_page_flash_off; /* absolute flash offset of s_page */
static uint32_t s_page_used;
static uint32_t s_append_off; /* next absolute flash offset for new bytes */
static int s_ready;

static const uint8_t *flash_ptr(uint32_t flash_off)
{
    return (const uint8_t *)(XIP_BASE + flash_off);
}

static uint32_t align_up(uint32_t n, uint32_t a)
{
    return (n + (a - 1u)) & ~(a - 1u);
}

static void __not_in_flash_func(kv_flash_erase)(uint32_t flash_off, size_t len)
{
    uint32_t ints = save_and_disable_interrupts();
    flash_range_erase(flash_off, len);
    restore_interrupts(ints);
}

static void __not_in_flash_func(kv_flash_program)(uint32_t flash_off, const uint8_t *data, size_t len)
{
    uint32_t ints = save_and_disable_interrupts();
    flash_range_program(flash_off, data, len);
    restore_interrupts(ints);
}

static void page_reset(uint32_t flash_off)
{
    memset(s_page, 0xff, sizeof(s_page));
    s_page_flash_off = flash_off;
    s_page_used = 0;
}

static flash_kv_status_t page_flush(void)
{
    if (s_page_used == 0) {
        return FLASH_KV_OK;
    }
    if ((s_page_flash_off % FLASH_PAGE_SIZE) != 0) {
        return FLASH_KV_ERR_CORRUPT;
    }
    /* Program a full page; trailing 0xFF bytes stay erased-looking. */
    kv_flash_program(s_page_flash_off, s_page, FLASH_PAGE_SIZE);
    s_append_off = s_page_flash_off + FLASH_PAGE_SIZE;
    page_reset(s_append_off);
    return FLASH_KV_OK;
}

static flash_kv_status_t page_write(const uint8_t *data, size_t len)
{
    size_t off = 0;
    while (off < len) {
        if (s_page_flash_off + s_page_used >= FLASH_KV_BASE_OFF + FLASH_KV_REGION_SIZE) {
            return FLASH_KV_ERR_NOSPC;
        }
        if (s_page_used >= FLASH_PAGE_SIZE) {
            flash_kv_status_t st = page_flush();
            if (st != FLASH_KV_OK) {
                return st;
            }
        }
        size_t space = FLASH_PAGE_SIZE - s_page_used;
        size_t n = len - off;
        if (n > space) {
            n = space;
        }
        memcpy(s_page + s_page_used, data + off, n);
        s_page_used += (uint32_t)n;
        off += n;
        if (s_page_used == FLASH_PAGE_SIZE) {
            flash_kv_status_t st = page_flush();
            if (st != FLASH_KV_OK) {
                return st;
            }
        }
    }
    return FLASH_KV_OK;
}

static uint32_t rec_payload_crc(const flash_kv_rec_hdr_t *hdr, const uint8_t *key, const uint8_t *val)
{
    /* CRC over header (without trailing crc field) + key + value. */
    uint8_t buf[sizeof(flash_kv_rec_hdr_t) + FLASH_KV_KEY_MAX + FLASH_KV_VALUE_MAX];
    size_t n = 0;
    memcpy(buf + n, hdr, sizeof(*hdr));
    n += sizeof(*hdr);
    if (hdr->key_len > 0) {
        memcpy(buf + n, key, hdr->key_len);
        n += hdr->key_len;
    }
    if (hdr->val_len > 0) {
        memcpy(buf + n, val, hdr->val_len);
        n += hdr->val_len;
    }
    return crc32(buf, n);
}

static int erased_prefix(const uint8_t *p)
{
    return p[0] == 0xff && p[1] == 0xff && p[2] == 0xff && p[3] == 0xff;
}

static uint32_t next_page_off(uint32_t off)
{
    return (off + FLASH_PAGE_SIZE - 1u) & ~((uint32_t)FLASH_PAGE_SIZE - 1u);
}

static int super_valid(void)
{
    const flash_kv_super_t *sb = (const flash_kv_super_t *)flash_ptr(FLASH_KV_BASE_OFF);
    if (sb->magic != FLASH_KV_SUPER_MAGIC || sb->version != 1u) {
        return 0;
    }
    flash_kv_super_t tmp = *sb;
    uint32_t stored = tmp.crc;
    tmp.crc = 0;
    return crc32((const uint8_t *)&tmp, sizeof(tmp)) == stored;
}

static flash_kv_status_t write_super(uint32_t generation)
{
    flash_kv_super_t sb;
    memset(&sb, 0xff, sizeof(sb));
    sb.magic = FLASH_KV_SUPER_MAGIC;
    sb.version = 1u;
    sb.generation = generation;
    sb.crc = 0;
    sb.crc = crc32((const uint8_t *)&sb, sizeof(sb));

    uint8_t page[FLASH_PAGE_SIZE];
    memset(page, 0xff, sizeof(page));
    memcpy(page, &sb, sizeof(sb));
    kv_flash_program(FLASH_KV_BASE_OFF, page, FLASH_PAGE_SIZE);
    return FLASH_KV_OK;
}

static uint32_t record_span(uint8_t key_len, uint16_t val_len)
{
    uint32_t raw = (uint32_t)sizeof(flash_kv_rec_hdr_t) + key_len + val_len + 4u;
    return align_up(raw, FLASH_KV_ALIGN);
}

/* Walk log; callback returns non-zero to stop. Latest matching key wins if scanning for one key. */
typedef int (*rec_fn)(uint32_t off, const flash_kv_rec_hdr_t *hdr, const uint8_t *key,
                      const uint8_t *val, uint32_t crc, void *ctx);

static flash_kv_status_t walk_records(rec_fn fn, void *ctx, uint32_t *end_off_out)
{
    uint32_t off = FLASH_KV_BASE_OFF + FLASH_PAGE_SIZE; /* skip superblock page */
    uint32_t end = FLASH_KV_BASE_OFF + FLASH_KV_REGION_SIZE;

    while (off + sizeof(flash_kv_rec_hdr_t) + 4u <= end) {
        const uint8_t *p = flash_ptr(off);
        /* Erased tail of a partially used page: continue on the next page.
         * An erased page-aligned start means the end of the record log. */
        if (erased_prefix(p)) {
            uint32_t next = next_page_off(off);
            if (next == off) {
                break;
            }
            off = next;
            continue;
        }

        flash_kv_rec_hdr_t hdr;
        memcpy(&hdr, p, sizeof(hdr));
        if (hdr.magic != FLASH_KV_REC_MAGIC) {
            return FLASH_KV_ERR_CORRUPT;
        }
        if (hdr.key_len == 0 || hdr.key_len > FLASH_KV_KEY_MAX || hdr.val_len > FLASH_KV_VALUE_MAX) {
            return FLASH_KV_ERR_CORRUPT;
        }

        uint32_t span = record_span(hdr.key_len, hdr.val_len);
        if (off + span > end) {
            return FLASH_KV_ERR_CORRUPT;
        }

        const uint8_t *key = p + sizeof(hdr);
        const uint8_t *val = key + hdr.key_len;
        uint32_t crc;
        memcpy(&crc, val + hdr.val_len, sizeof(crc));

        if (fn != NULL) {
            int stop = fn(off, &hdr, key, val, crc, ctx);
            if (stop) {
                if (end_off_out) {
                    *end_off_out = off;
                }
                return FLASH_KV_OK;
            }
        }

        off += span;
    }

    if (end_off_out) {
        *end_off_out = off;
    }
    return FLASH_KV_OK;
}

typedef struct {
    const char *want_key;
    uint8_t *val;
    size_t *val_len;
    flash_kv_status_t status;
    int found;
    uint32_t found_off;
} get_ctx_t;

static int get_visitor(uint32_t off, const flash_kv_rec_hdr_t *hdr, const uint8_t *key,
                       const uint8_t *val, uint32_t crc, void *vctx)
{
    get_ctx_t *ctx = (get_ctx_t *)vctx;
    size_t klen = strlen(ctx->want_key);
    if (hdr->key_len != klen || memcmp(key, ctx->want_key, klen) != 0) {
        return 0;
    }

    uint32_t expect = rec_payload_crc(hdr, key, val);
    if (expect != crc) {
        ctx->status = FLASH_KV_ERR_CORRUPT;
        ctx->found = 1;
        return 0; /* keep scanning; a newer valid/live record may follow */
    }

    if (hdr->flags & FLASH_KV_FLAG_TOMB) {
        ctx->found = 0;
        ctx->status = FLASH_KV_ERR_NOT_FOUND;
        ctx->found_off = off;
        return 0; /* keep scanning; later live may appear (should not) */
    }

    if (!(hdr->flags & FLASH_KV_FLAG_LIVE)) {
        return 0;
    }

    if (ctx->val != NULL && ctx->val_len != NULL) {
        if (*ctx->val_len < hdr->val_len) {
            *ctx->val_len = hdr->val_len;
            ctx->status = FLASH_KV_ERR_PARAM;
            ctx->found = 1;
            return 1;
        }
        memcpy(ctx->val, val, hdr->val_len);
        *ctx->val_len = hdr->val_len;
    } else if (ctx->val_len != NULL) {
        *ctx->val_len = hdr->val_len;
    }

    ctx->status = FLASH_KV_OK;
    ctx->found = 1;
    ctx->found_off = off;
    return 0; /* continue so the latest record wins */
}

static flash_kv_status_t append_record(uint8_t flags, const char *key, const uint8_t *val, uint16_t val_len)
{
    size_t key_len = strlen(key);
    if (key_len == 0 || key_len > FLASH_KV_KEY_MAX || val_len > FLASH_KV_VALUE_MAX) {
        return FLASH_KV_ERR_PARAM;
    }
    if (val_len > 0 && val == NULL) {
        return FLASH_KV_ERR_PARAM;
    }

    flash_kv_rec_hdr_t hdr;
    hdr.magic = FLASH_KV_REC_MAGIC;
    hdr.flags = flags;
    hdr.key_len = (uint8_t)key_len;
    hdr.val_len = val_len;

    uint32_t crc = rec_payload_crc(&hdr, (const uint8_t *)key, val);
    uint32_t span = record_span(hdr.key_len, hdr.val_len);

    /* Ensure append cursor is synced into the page buffer. */
    if (s_append_off != s_page_flash_off + s_page_used) {
        /* Reload page under construction from flash if needed. */
        if ((s_append_off % FLASH_PAGE_SIZE) == 0) {
            page_reset(s_append_off);
        } else {
            uint32_t page_off = s_append_off & ~(FLASH_PAGE_SIZE - 1u);
            memcpy(s_page, flash_ptr(page_off), FLASH_PAGE_SIZE);
            s_page_flash_off = page_off;
            s_page_used = s_append_off - page_off;
        }
    }

    if (s_append_off + span > FLASH_KV_BASE_OFF + FLASH_KV_REGION_SIZE) {
        return FLASH_KV_ERR_NOSPC;
    }

    uint8_t raw[sizeof(flash_kv_rec_hdr_t) + FLASH_KV_KEY_MAX + FLASH_KV_VALUE_MAX + 4u + FLASH_KV_ALIGN];
    memset(raw, 0xff, sizeof(raw));
    size_t n = 0;
    memcpy(raw + n, &hdr, sizeof(hdr));
    n += sizeof(hdr);
    memcpy(raw + n, key, key_len);
    n += key_len;
    if (val_len > 0) {
        memcpy(raw + n, val, val_len);
        n += val_len;
    }
    memcpy(raw + n, &crc, sizeof(crc));
    n += sizeof(crc);
    n = align_up((uint32_t)n, FLASH_KV_ALIGN);

    flash_kv_status_t st = page_write(raw, n);
    if (st != FLASH_KV_OK) {
        return st;
    }
    /* Keep partial page in RAM until full; s_append_off tracks logical end. */
    s_append_off = s_page_flash_off + s_page_used;
    return FLASH_KV_OK;
}

static flash_kv_status_t compact(void)
{
    typedef struct {
        char key[FLASH_KV_KEY_MAX + 1];
        uint8_t val[FLASH_KV_VALUE_MAX];
        uint16_t val_len;
        int live;
    } entry_t;

    entry_t entries[32];
    memset(entries, 0, sizeof(entries));
    size_t nent = 0;

    uint32_t off = FLASH_KV_BASE_OFF + FLASH_PAGE_SIZE;
    uint32_t end = FLASH_KV_BASE_OFF + FLASH_KV_REGION_SIZE;

    while (off + sizeof(flash_kv_rec_hdr_t) + 4u <= end) {
        const uint8_t *p = flash_ptr(off);
        if (erased_prefix(p)) {
            uint32_t next = next_page_off(off);
            if (next == off) {
                break;
            }
            off = next;
            continue;
        }
        flash_kv_rec_hdr_t hdr;
        memcpy(&hdr, p, sizeof(hdr));
        if (hdr.magic != FLASH_KV_REC_MAGIC || hdr.key_len == 0 || hdr.key_len > FLASH_KV_KEY_MAX ||
            hdr.val_len > FLASH_KV_VALUE_MAX) {
            break;
        }
        uint32_t span = record_span(hdr.key_len, hdr.val_len);
        if (off + span > end) {
            break;
        }
        const uint8_t *key = p + sizeof(hdr);
        const uint8_t *val = key + hdr.key_len;
        uint32_t crc;
        memcpy(&crc, val + hdr.val_len, sizeof(crc));
        if (rec_payload_crc(&hdr, key, val) != crc) {
            off += span;
            continue;
        }

        size_t idx = nent;
        for (size_t i = 0; i < nent; i++) {
            if (strlen(entries[i].key) == hdr.key_len &&
                memcmp(entries[i].key, key, hdr.key_len) == 0) {
                idx = i;
                break;
            }
        }
        if (idx == nent) {
            if (nent >= sizeof(entries) / sizeof(entries[0])) {
                return FLASH_KV_ERR_NOSPC;
            }
            nent++;
        }
        memcpy(entries[idx].key, key, hdr.key_len);
        entries[idx].key[hdr.key_len] = '\0';
        if (hdr.flags & FLASH_KV_FLAG_TOMB) {
            entries[idx].live = 0;
            entries[idx].val_len = 0;
        } else if (hdr.flags & FLASH_KV_FLAG_LIVE) {
            memcpy(entries[idx].val, val, hdr.val_len);
            entries[idx].val_len = hdr.val_len;
            entries[idx].live = 1;
        }

        off += span;
    }

    const flash_kv_super_t *sb = (const flash_kv_super_t *)flash_ptr(FLASH_KV_BASE_OFF);
    uint32_t gen = super_valid() ? sb->generation + 1u : 1u;

    kv_flash_erase(FLASH_KV_BASE_OFF, FLASH_KV_REGION_SIZE);
    write_super(gen);
    page_reset(FLASH_KV_BASE_OFF + FLASH_PAGE_SIZE);
    s_append_off = FLASH_KV_BASE_OFF + FLASH_PAGE_SIZE;

    for (size_t i = 0; i < nent; i++) {
        if (!entries[i].live) {
            continue;
        }
        flash_kv_status_t st =
            append_record(FLASH_KV_FLAG_LIVE, entries[i].key, entries[i].val, entries[i].val_len);
        if (st != FLASH_KV_OK) {
            return st;
        }
    }
    return page_flush();
}

flash_kv_status_t flash_kv_format(void)
{
    kv_flash_erase(FLASH_KV_BASE_OFF, FLASH_KV_REGION_SIZE);
    write_super(1u);
    page_reset(FLASH_KV_BASE_OFF + FLASH_PAGE_SIZE);
    s_append_off = FLASH_KV_BASE_OFF + FLASH_PAGE_SIZE;
    s_ready = 1;
    return FLASH_KV_OK;
}

void flash_kv_init(void)
{
    if (!super_valid()) {
        flash_kv_format();
        return;
    }

    uint32_t end_off = FLASH_KV_BASE_OFF + FLASH_PAGE_SIZE;
    flash_kv_status_t st = walk_records(NULL, NULL, &end_off);
    if (st == FLASH_KV_ERR_CORRUPT) {
        flash_kv_format();
        return;
    }

    s_append_off = end_off;
    if ((s_append_off % FLASH_PAGE_SIZE) == 0) {
        page_reset(s_append_off);
    } else {
        uint32_t page_off = s_append_off & ~(FLASH_PAGE_SIZE - 1u);
        memcpy(s_page, flash_ptr(page_off), FLASH_PAGE_SIZE);
        s_page_flash_off = page_off;
        s_page_used = s_append_off - page_off;
    }
    s_ready = 1;
}

flash_kv_status_t flash_kv_get(const char *key, uint8_t *val, size_t *val_len)
{
    if (!s_ready || key == NULL || val_len == NULL) {
        return FLASH_KV_ERR_PARAM;
    }
    if (strlen(key) == 0 || strlen(key) > FLASH_KV_KEY_MAX) {
        return FLASH_KV_ERR_PARAM;
    }

    /* Flush pending page so CRC reads see committed + buffered data via flash_ptr.
     * Unflushed RAM page is also visible through a hybrid read path: scan flash then page.
     * Simplest correct approach: flush before get. */
    if (s_page_used > 0) {
        flash_kv_status_t st = page_flush();
        if (st != FLASH_KV_OK) {
            return st;
        }
    }

    get_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.want_key = key;
    ctx.val = val;
    ctx.val_len = val_len;
    ctx.status = FLASH_KV_ERR_NOT_FOUND;

    flash_kv_status_t st = walk_records(get_visitor, &ctx, NULL);
    if (st != FLASH_KV_OK) {
        return st;
    }
    if (ctx.status == FLASH_KV_ERR_CORRUPT) {
        return FLASH_KV_ERR_CORRUPT;
    }
    return ctx.found ? ctx.status : FLASH_KV_ERR_NOT_FOUND;
}

flash_kv_status_t flash_kv_set(const char *key, const uint8_t *val, size_t val_len)
{
    if (!s_ready || key == NULL) {
        return FLASH_KV_ERR_PARAM;
    }
    if (val_len > FLASH_KV_VALUE_MAX) {
        return FLASH_KV_ERR_PARAM;
    }

    flash_kv_status_t st = append_record(FLASH_KV_FLAG_LIVE, key, val, (uint16_t)val_len);
    if (st == FLASH_KV_ERR_NOSPC) {
        st = compact();
        if (st != FLASH_KV_OK) {
            return st;
        }
        st = append_record(FLASH_KV_FLAG_LIVE, key, val, (uint16_t)val_len);
    }
    return st;
}

flash_kv_status_t flash_kv_delete(const char *key)
{
    if (!s_ready || key == NULL) {
        return FLASH_KV_ERR_PARAM;
    }

    uint8_t tmp[FLASH_KV_VALUE_MAX];
    size_t tmp_len = sizeof(tmp);
    flash_kv_status_t st = flash_kv_get(key, tmp, &tmp_len);
    if (st != FLASH_KV_OK) {
        return st;
    }

    st = append_record(FLASH_KV_FLAG_TOMB, key, NULL, 0);
    if (st == FLASH_KV_ERR_NOSPC) {
        st = compact();
        if (st != FLASH_KV_OK) {
            return st;
        }
        /* Compaction drops tombstoned keys; no extra record needed. */
        return FLASH_KV_OK;
    }
    return st;
}
