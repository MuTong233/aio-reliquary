#include "doc_rosmon_data.h"
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static bool valid_utf8(const char *s) {
    const uint8_t *p = (const uint8_t *)s;
    while (*p != '\0') {
        if (*p < 0x80U) {
            p++;
        } else if ((*p & 0xE0U) == 0xC0U) {
            if ((p[1] & 0xC0U) != 0x80U) return false;
            p += 2;
        } else if ((*p & 0xF0U) == 0xE0U) {
            if ((p[1] & 0xC0U) != 0x80U || (p[2] & 0xC0U) != 0x80U) return false;
            p += 3;
        } else if ((*p & 0xF8U) == 0xF0U) {
            if ((p[1] & 0xC0U) != 0x80U || (p[2] & 0xC0U) != 0x80U || (p[3] & 0xC0U) != 0x80U) {
                return false;
            }
            p += 4;
        } else {
            return false;
        }
    }
    return true;
}

int main(void) {
    printf("test_documents:\n");
    assert(g_rosmon_doc_count == 8U);

    for (size_t i = 0; i < g_rosmon_doc_count; i++) {
        const rosmon_doc_t *d = &g_rosmon_docs[i];
        assert(d->title_id >= STR_DOC_T0 && d->title_id <= STR_DOC_T7);
        assert(d->tag_id >= STR_DOC_S0 && d->tag_id <= STR_DOC_S7);
        for (size_t lang = 0; lang < LANG_COUNT; lang++) {
            const char *b = d->body[lang];
            assert(b != NULL);
            assert(strlen(b) > 80U);
            assert(valid_utf8(b));
        }
        printf("  doc[%zu] title_id=%d: PASS (EN=%zu B, ZH=%zu B, JA=%zu B)\n",
               i, (int)d->title_id,
               strlen(d->body[LANG_EN]),
               strlen(d->body[LANG_ZH_CN]),
               strlen(d->body[LANG_JA]));
    }
    printf("test_documents: PASS\n");
    return 0;
}
