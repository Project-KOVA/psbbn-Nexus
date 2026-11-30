/* SPDX-License-Identifier: AFL-3.0
 * Nexus checked packing for the pinned Neutrino/LUNA module arguments.
 */
static int nx_config_args(toml_datum_t table, char **out, int *length)
{
    toml_datum_t array = toml_get(table, "args");
    size_t bytes = 0;
    char *packed;
    *out = NULL;
    *length = 0;
    if (array.type == TOML_UNKNOWN) return 0;
    if (array.type != TOML_ARRAY || array.u.arr.size < 0) goto invalid;
    for (int i = 0; i < array.u.arr.size; ++i) {
        toml_datum_t value = array.u.arr.elem[i];
        if (value.type != TOML_STRING || !value.u.s || value.u.str.len < 0 ||
            value.u.str.len > 255 || (size_t)value.u.str.len + 1 > 256 - bytes ||
            memchr(value.u.s, 0, value.u.str.len) || value.u.s[value.u.str.len]) goto invalid;
        bytes += (size_t)value.u.str.len + 1;
    }
    if (!bytes) return 0;
    packed = malloc(bytes);
    if (!packed) {
        printf("ERROR: unable to allocate module arguments\n");
        return -1;
    }
    bytes = 0;
    for (int i = 0; i < array.u.arr.size; ++i) {
        size_t n = (size_t)array.u.arr.elem[i].u.str.len + 1;
        memcpy(packed + bytes, array.u.arr.elem[i].u.s, n);
        bytes += n;
    }
    *out = packed;
    *length = bytes;
    return 0;
invalid:
    printf("ERROR: module arguments must be strings totaling at most 256 bytes\n");
    return -1;
}
