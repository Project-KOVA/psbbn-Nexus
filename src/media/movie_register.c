/* SPDX-License-Identifier: MIT */
/* Register the exFAT test selection once in the existing SQLite 2 catalog. */
#include "movie_bundle.h"
#include "sqlite.h"
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

#define ALBUM "Nexus HDD Test"
#define ALBUM_ID ALBUM NX_MOVIE_ALBUM_URI
#define ROW(title, date, uri, type, attr) "INSERT INTO sce_movie " \
    "(title,album_name,create_date,uri,album_id,content_type,content_subtype,content_attr,table_version) " \
    "VALUES('" title "','" ALBUM "','" date "','" uri "','" ALBUM_ID "'," type ",0," attr ",512);"

static int count(void *out, int columns, char **values, char **names)
{
    (void)names;
    if (columns != 1 || !values[0]) return 1;
    *(int *)out = atoi(values[0]);
    return 0;
}

int main(int argc, char **argv)
{
    struct stat st;
    const char *path = "/opt1/database/sqlite/movie.db";
    sqlite *db;
    char *error = NULL;
    int done = 0, occupied = 0, failed = 1;
#ifdef NX_MOVIE_REGISTER_HOST
    if (argc != 2) return 2;
    path = argv[1];
#else
    (void)argv;
    if (argc != 1) return 2;
#endif
    if (lstat(path, &st) || !S_ISREG(st.st_mode) || !st.st_size) return 1;
    db = sqlite_open(path, 0, &error);
    if (!db) goto finish;
    if (sqlite_exec(db, "BEGIN;"
        "SELECT count(*) FROM sqlite_master WHERE type='table' AND name='NexusMovieSampleV1'",
        count, &done, &error)) goto finish;
    if (!done) {
        if (sqlite_exec(db, "SELECT count(*) FROM sce_movie WHERE uri IN ('" NX_MOVIE_ALBUM_URI
            "','" NX_MOVIE_SAMPLE_URI "')",
            count, &occupied, &error) || occupied) goto finish;
        if (sqlite_exec(db, ROW(ALBUM, "20261203000100", NX_MOVIE_ALBUM_URI, "0", "128")
            ROW("Motion.mp4", "20261203000101", NX_MOVIE_SAMPLE_URI, "260", "0")
            "CREATE TABLE NexusMovieSampleV1(installed integer);", NULL, NULL, &error)) goto finish;
    }
    failed = sqlite_exec(db, "COMMIT", NULL, NULL, &error) != 0;
finish:
    if (failed) fprintf(stderr, "Movie sample registration: %s\n", error ? error : "catalog conflict");
    if (db) sqlite_close(db); /* rolls back an unfinished transaction */
    if (error) sqlite_freemem(error);
    return failed;
}
