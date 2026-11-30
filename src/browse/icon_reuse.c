/* SPDX-License-Identifier: MIT */
#define MODEL_SLOTS 3
#define PATH_BYTES 256
#define CACHE_BYTES (768 * 1024)

struct icon_model {
    unsigned char *data;
    int size;
    unsigned modified, created;
    char path[PATH_BYTES];
};

struct icon_job {
    unsigned count;
    int bytes;
    int pending_size;
    struct icon_model models[MODEL_SLOTS];
};

/* The trampoline reserves 896 bytes and clears these first three words. */
typedef char icon_job_stack_limit[sizeof(struct icon_job) <= 896 ? 1 : -1];

extern int nx_icon_stock_read(int fd, void *data, int bytes);
extern void *nx_icon_alloc(unsigned bytes);
extern void nx_icon_free(void *data);

static void copy_bytes(void *dest, const void *source, unsigned size)
{
    unsigned char *out = dest;
    const unsigned char *in = source;
    while (size--)
        *out++ = *in++;
}

int nx_icon_read(int fd, void *data, int bytes, struct icon_job *job,
                 const char *path, const unsigned *guest_stat)
{
    /* Seconds fields in the pinned o32 BBlstat layout. */
    unsigned modified = guest_stat[64 / 4], created = guest_stat[72 / 4];
    unsigned len = 0;
    while (len < PATH_BYTES && path[len])
        ++len;
    if (len < PATH_BYTES) {
        for (unsigned i = 0; i < job->count; ++i) {
            const struct icon_model *model = &job->models[i];
            if (model->size != bytes || model->modified != modified || model->created != created)
                continue;
            unsigned j = 0;
            while (j < len && model->path[j] == path[j])
                ++j;
            if (j == len && model->path[j] == '\0') {
                copy_bytes(data, model->data, bytes);
                return bytes;
            }
        }
    }

    int result = nx_icon_stock_read(fd, data, bytes);
    if (result == bytes && bytes > 0 && bytes <= CACHE_BYTES - job->bytes &&
        len < PATH_BYTES && job->count < MODEL_SLOTS) {
        struct icon_model *model = &job->models[job->count];
        model->modified = modified;
        model->created = created;
        copy_bytes(model->path, path, len + 1);
        job->pending_size = bytes;
    }
    return result;
}

int nx_icon_finish_model(int result, struct icon_job *job, unsigned char **data)
{
    int bytes = job->pending_size;
    job->pending_size = 0;
    /* The stock helpers must finish closing and validating before reuse. */
    if (bytes > 0 && result == bytes) {
        unsigned char *snapshot = nx_icon_alloc(bytes);
        if (snapshot) {
            struct icon_model *model = &job->models[job->count++];
            copy_bytes(snapshot, *data, bytes);
            model->data = snapshot;
            model->size = bytes;
            job->bytes += bytes;
        }
    }
    return result;
}

int nx_icon_finish_job(int result, struct icon_job *job)
{
    for (unsigned i = 0; i < job->count; ++i)
        nx_icon_free(job->models[i].data);
    return result;
}
