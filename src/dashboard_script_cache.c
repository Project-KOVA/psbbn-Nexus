/* Session cache for the XML loader's local signed modules. ReNavi open-bn
 * 2730fdb inspired reuse across pages. See licenses/ReNavi-open-bn-MIT.txt. */
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

enum { cache_limit = 320 * 1024, module_limit = 64 * 1024, entry_limit = 24 };

extern int nx_original_verify(unsigned, unsigned char *, unsigned,
                              const unsigned char *, unsigned *);
extern int nx_original_valid(const void *, int);

struct entry {
    struct entry *next;
    unsigned size, key_size, path_size, decoded, allocation;
    int version;
    /* Path, signing context, exact signed bytes, private verifier output. */
    unsigned char data[];
};

static struct entry *recent;
static unsigned used, entries;
/* Let the installed LinuxThreads runtime initialize its own mutex layout. */
static union { pthread_mutex_t mutex; unsigned long storage[32]; } gate;
static pthread_once_t once = PTHREAD_ONCE_INIT;
static int ready;

static void init_gate(void)
{
    ready = pthread_mutex_init(&gate.mutex, NULL) == 0;
}

static int local_module(const char *page, const char *path, unsigned *path_size)
{
    const char prefix[] = "/opt0/bn/script/";
    if (!page || !path ||
        (strcmp(page, "file:/opt0/bn/script/top.xml") &&
         strcmp(page, "file:/opt0/bn/script/game/game.xml")))
        return 0;
    if (strncmp(path, prefix, sizeof(prefix) - 1))
        return 0;
    size_t n = strlen(path);
    if (n > 255 || n < sizeof(prefix) + 3 || strcmp(path + n - 4, ".bnx"))
        return 0;
    *path_size = (unsigned)n + 1;
    return 1;
}

static void discard(struct entry **slot)
{
    struct entry *e = *slot;
    *slot = e->next;
    used -= e->allocation;
    --entries;
    free(e);
}

static void remove_last(void)
{
    struct entry **last = &recent;
    while ((*last)->next)
        last = &(*last)->next;
    discard(last);
}

int nx_verify_menu_script(unsigned size, unsigned char *image, unsigned key_size,
                          const unsigned char *key, unsigned *decoded,
                          const char *path, const char *page, int version)
{
    unsigned path_size;
    if (!size || size > module_limit || !image || !decoded || !key || !key_size ||
        key_size > 64 || !local_module(page, path, &path_size) ||
        pthread_once(&once, init_gate) != 0 || !ready || pthread_mutex_lock(&gate.mutex) != 0)
        return nx_original_verify(size, image, key_size, key, decoded);

    unsigned offset = path_size + key_size;
    for (struct entry **slot = &recent; *slot; slot = &(*slot)->next) {
        struct entry *e = *slot;
        if (e->path_size != path_size || e->key_size != key_size ||
            e->version != version || memcmp(e->data, path, path_size) ||
            memcmp(e->data + path_size, key, key_size))
            continue;
        if (e->size != size || memcmp(e->data + offset, image, size)) {
            discard(slot);
            break;
        }
        memcpy(image, e->data + offset + size, size);
        *decoded = e->decoded;
        *slot = e->next;
        e->next = recent;
        recent = e;
        pthread_mutex_unlock(&gate.mutex);
        return 0;
    }

    /* The verifier modifies image in place, so save its input before calling it.
     * Serialize admission to bound temporary memory even with overlapping loads. */
    unsigned allocation = sizeof(struct entry) + offset + 2 * size;
    while (entries == entry_limit || used + allocation > cache_limit)
        remove_last();
    struct entry *e = malloc(allocation);
    if (!e) {
        pthread_mutex_unlock(&gate.mutex);
        return nx_original_verify(size, image, key_size, key, decoded);
    }
    memcpy(e->data, path, path_size);
    memcpy(e->data + path_size, key, key_size);
    memcpy(e->data + offset, image, size);
    int rc = nx_original_verify(size, image, key_size, key, decoded);
    if (rc == 0 && *decoded >= 64 && *decoded <= size && nx_original_valid(image, version)) {
        memcpy(e->data + offset + size, image, size);
        e->size = size;
        e->decoded = *decoded;
        e->key_size = key_size;
        e->path_size = path_size;
        e->version = version;
        e->allocation = allocation;
        e->next = recent;
        recent = e;
        used += allocation;
        ++entries;
    } else {
        free(e);
    }
    pthread_mutex_unlock(&gate.mutex);
    return rc;
}
