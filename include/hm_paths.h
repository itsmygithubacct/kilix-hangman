#ifndef HM_PATHS_H
#define HM_PATHS_H

#include <stdbool.h>
#include <stddef.h>

#define HM_DATA_ENV "KILIX_HANGMAN_DATA_DIR"

/* Data root: $KILIX_HANGMAN_DATA_DIR, else the source tree next to the
 * executable, else the installed share directory. */
bool hm_data_root(char *path, size_t capacity);
/* Resolve a relative data path; rejects absolute paths and dot components. */
bool hm_data_path(const char *relative, char *path, size_t capacity);

#endif
