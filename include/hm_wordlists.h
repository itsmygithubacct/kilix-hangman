#ifndef HM_WORDLISTS_H
#define HM_WORDLISTS_H

#include <stddef.h>

typedef struct hm_pack {
    const char *name;
    const char *blurb;
    const char *const *words;
    size_t count;
} hm_pack;

extern const hm_pack hm_packs[];
extern const unsigned hm_pack_count;

#endif
