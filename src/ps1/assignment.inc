/* SPDX-License-Identifier: MIT. Assignment changes only the Linux system state. */
struct set_search {
    struct nx_exfat *volume;
    struct nx_ps1_request request;
    struct nx_ps1_set_choice choice;
    const char *after;
    unsigned char saved[32];
    int have_saved;
};

static int set_hex(const char *text, unsigned char digest[32])
{
    unsigned i;
    if (strlen(text) != 64) return 0;
    for (i = 0; i < 64; ++i) {
        const char *digits = "0123456789abcdef";
        const char *digit = strchr(digits, text[i]);
        if (!digit) return 0;
        if (!(i & 1)) digest[i/2] = (unsigned char)((digit-digits) << 4);
        else digest[i/2] |= (unsigned char)(digit-digits);
    }
    return 1;
}

static int set_visit(void *context, const char *path, const struct nx_exfat_file *file)
{
    static const char folder[] = "POPS/NEXUS_DISCSETS/";
    struct set_search *s = context;
    struct nx_ps1_set_choice candidate;
    char hash[65];
    int active, rank, previous;
    if (file->directory || file->length != 1408 || strncasecmp(path, folder, sizeof(folder)-1))
        return NX_EX_OK;
    path += sizeof(folder)-1;
    if (strlen(path) != 68 || strcmp(path+64, ".bin")) return NX_EX_OK;
    memcpy(hash, path, 64); hash[64] = 0;
    if (!set_hex(hash, s->request.set_sha256)) return NX_EX_OK;
    memset(&candidate, 0, sizeof(candidate));
    if (nx_ps1_inspect_set(s->volume, &s->request, &candidate)) return NX_EX_OK;
    active = s->have_saved && !memcmp(s->saved, s->request.set_sha256, 32);
    if (s->choice.count) {
        s->choice.multiple = 1;
        rank = s->after ? strcmp(hash, s->after) > 0 : active;
        previous = s->after ? strcmp(s->choice.digest, s->after) > 0 : s->choice.active;
        if (rank < previous || (rank == previous && strcmp(hash, s->choice.digest) >= 0))
            return NX_EX_OK;
    }
    candidate.multiple = s->choice.multiple;
    candidate.active = active;
    strcpy(candidate.digest, hash);
    s->choice = candidate;
    return NX_EX_OK;
}

static int set_action(struct nx_exfat *volume, const char *action, const char *uri, const char *arg)
{
    struct nx_ps1_catalog catalog;
    struct set_search search;
    uint64_t id;
    char name[32], path[1024];
    unsigned char *saved = NULL;
    struct stat st;
    size_t bytes = 0;
    int result = -1, status, dir;
    memset(&catalog, 0, sizeof(catalog));
    memset(&search, 0, sizeof(search));
    if (!nx_ps1_uri_id(uri, &id)) return -1;
    set_state_name(name,id);
    if (!strcmp(action,"assign") && !strcmp(arg,"single")) {
        if (!state_path(path,name)) return -1;
        dir = open(state_root,O_RDONLY|O_DIRECTORY|O_NOFOLLOW);
        if (dir < 0) return -1;
        if (!unlink(path) || errno == ENOENT) result = fsync(dir);
        close(dir);
        return result;
    }
    stage = "PS1 assignment catalog";
    if (!state_path(path,"incomplete") || !lstat(path,&st) || errno != ENOENT ||
        !runtime_enabled() || catalog_load(&catalog) ||
        !nx_ps1_catalog_select(&catalog,id,catalog.generation,&search.request) ||
        card_preference(&search.request)<0 || nx_ps1_resolve(volume,&search.request)) goto end;
    /* Assigned sets always use their VMC binding, including after a standalone title gains more discs. */
    search.request.card_mode &= NX_PS1_CARD_SHARED;
    stage = "PS1 disc assignment";
    if (arg && !set_hex(arg,search.request.set_sha256)) goto end;
    if (!strcmp(action,"assign")) {
        if (!nx_ps1_dependencies(volume,&search.request) && !nx_ps1_resolve_set(volume,&search.request))
            result = store(name,search.request.set_sha256,32);
    } else {
        status = read_state(name,&saved,&bytes,32);
        if (status < 0) goto end;
        search.have_saved = !status && bytes == 32;
        if (search.have_saved) memcpy(search.saved,saved,32);
        search.volume = volume;
        search.after = arg;
        if (nx_exfat_walk_under(volume,"POPS/NEXUS_DISCSETS",set_visit,&search)) goto end;
        search.choice.assigned = status == 0;
        strcpy(search.choice.uri,uri);
        result = store("set-choice",&search.choice,sizeof(search.choice));
    }
end:
    free(saved);
    nx_ps1_catalog_free(&catalog);
    return result;
}
