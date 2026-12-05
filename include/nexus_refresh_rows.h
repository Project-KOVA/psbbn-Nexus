/* SPDX-License-Identifier: MIT. Count changes to the source's visible game IDs. */
#ifndef NEXUS_REFRESH_ROWS_H
#define NEXUS_REFRESH_ROWS_H
#include "sqlite.h"
#include "nexus_catalog.h"
struct nx_refresh_rows {
    unsigned count, added, kept;
    int valid;
    int (*decode)(const char *,uint64_t *);
    uint64_t ids[NX_LIBRARY_MAX_RECORDS];
};
static int refresh_read_id(void *ctx,int fields,char **values,char **names)
{
    struct nx_refresh_rows *rows=ctx;
    uint64_t id;
    (void)names;
    if(fields!=1 || !values[0] || rows->count==NX_LIBRARY_MAX_RECORDS || !rows->decode(values[0],&id))return 1;
    rows->ids[rows->count++]=id;
    return 0;
}
static void refresh_before(struct nx_refresh_rows *rows,sqlite *db,const char *note,
                           int (*decode)(const char *,uint64_t *))
{
    rows->decode=decode;
    rows->valid=sqlite_exec_printf(db,"select distinct uri from sce_game where note='%q'",
                                  refresh_read_id,rows,NULL,note)==0;
}
static int refresh_present(struct nx_refresh_rows *rows,uint64_t id)
{
    unsigned i;
    for(i=0;i<rows->count;i++)if(rows->ids[i]==id){rows->kept++;return 1;}
    rows->added++;
    return 0;
}
#endif
