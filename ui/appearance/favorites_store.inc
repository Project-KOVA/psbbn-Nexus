/* Membership is keyed by the exact saved application URI (column 15). */
enum { FAVORITE_BYTES = 8192, FAVORITE_URI_BYTES = 128 };
static const char favorites_path[] = "/opt0/bn/nexus/favorites/members";
static const char favorites_header[] = "NXF1\n";
static char favorites_data[FAVORITE_BYTES+1];

static int favorites_uri(const int *cells, char uri[FAVORITE_URI_BYTES])
{
    for (unsigned i = 0; i < FAVORITE_URI_BYTES; ++i) {
        int byte = cells[i];
        if (!byte) {
            uri[i] = 0;
            return i > 0;
        }
        if (byte < 32 || byte > 255 || byte == 127)
            return 0;
        uri[i] = byte;
    }
    return 0;
}

static int favorites_load(void)
{
    int fd = collection_settings_syscall(4005, (uintptr_t)favorites_path, 0, 0);
    unsigned size = 0;
    if (fd == -2) {
        for (unsigned i = 0; i < sizeof(favorites_header)-1; ++i)
            favorites_data[i] = favorites_header[i];
        return sizeof(favorites_header)-1;
    }
    if (fd < 0) return -1;
    while (size < sizeof(favorites_data)) {
        int count = collection_settings_syscall(4003, fd, (uintptr_t)(favorites_data+size),
                                                sizeof(favorites_data)-size);
        if (count == -4) continue;
        if (count < 0) {
            size = 0;
            break;
        }
        if (!count) break;
        size += count;
    }
    if (collection_settings_syscall(4006, fd, 0, 0) || size < sizeof(favorites_header)-1 ||
        size > FAVORITE_BYTES) return -1;
    for (unsigned i = 0; i < sizeof(favorites_header)-1; ++i)
        if (favorites_data[i] != favorites_header[i]) return -1;
    unsigned length = 0;
    for (unsigned i = sizeof(favorites_header)-1; i < size; ++i) {
        unsigned char byte = favorites_data[i];
        if (byte == '\n' && length) length = 0;
        else if (byte < 32 || byte == 127 || ++length >= FAVORITE_URI_BYTES) return -1;
    }
    return length ? -1 : (int)size;
}

static int favorites_find(const char *uri, int size)
{
    for (int start = sizeof(favorites_header)-1; start < size;) {
        int end = start;
        while (favorites_data[end] != '\n') ++end;
        int i = 0;
        while (start+i < end && uri[i] == favorites_data[start+i]) ++i;
        if (start+i == end && !uri[i]) return start;
        start = end+1;
    }
    return -1;
}

static int favorite_status(const int *cells)
{
    char uri[FAVORITE_URI_BYTES];
    if (!favorites_uri(cells, uri)) return -1;
    int size = favorites_load();
    return size < 0 ? -1 : favorites_find(uri, size) >= 0;
}

/* Return the committed membership, or -1 if the saved value could not change. */
static int favorite_toggle(const int *cells)
{
    char uri[FAVORITE_URI_BYTES];
    if (!favorites_uri(cells, uri)) return -1;
    int size = favorites_load();
    if (size < 0) return -1;
    int start = favorites_find(uri, size);
    if (start < 0) {
        unsigned length = 0;
        while (uri[length]) ++length;
        if (size+length+1 > FAVORITE_BYTES) return -1;
        for (unsigned i = 0; i < length; ++i)
            favorites_data[size++] = uri[i];
        favorites_data[size++] = '\n';
    } else {
        int end = start;
        while (favorites_data[end++] != '\n') {}
        size -= end-start;
        while (start < size) favorites_data[start++] = favorites_data[end++];
    }
    return save_title_state(favorites_path, favorites_data, size) ? start < 0 : -1;
}

static void packed_byte(int *cells, unsigned *length, unsigned char byte)
{
    unsigned shift = 24-8*(*length % 4);
    if (shift == 24) cells[*length/4] = 0;
    cells[*length/4] |= (uint32_t)byte << shift;
    ++*length;
}

static void packed_text(int *cells, unsigned *length, const char *text)
{
    while (*text) packed_byte(cells, length, *text++);
}

static void favorites_query(int *cells, int size, int descending)
{
    unsigned length = 0;
    packed_text(cells, &length, "select * from sce_game where content_attr = 0");
    if (size <= (int)sizeof(favorites_header)-1) {
        packed_text(cells, &length, " and 0");
    } else {
        packed_text(cells, &length, " and uri in ('");
        for (int i = sizeof(favorites_header)-1; i < size; ++i) {
            unsigned char byte = favorites_data[i];
            if (byte == '\n') {
                packed_text(cells, &length, i+1 < size ? "','" : "')");
            } else {
                if (byte == '\'') packed_byte(cells, &length, byte);
                packed_byte(cells, &length, byte);
            }
        }
    }
    packed_text(cells, &length, descending ? " order by install_date desc" : " order by install_date asc");
    packed_byte(cells, &length, 0);
}
