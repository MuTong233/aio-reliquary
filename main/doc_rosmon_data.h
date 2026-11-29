#pragma once

#include "i18n.h"
#include <stddef.h>

typedef struct {
    str_id_t title_id;
    str_id_t tag_id;
    const char *body[LANG_COUNT];
} rosmon_doc_t;

extern const rosmon_doc_t g_rosmon_docs[];
extern const size_t g_rosmon_doc_count;
