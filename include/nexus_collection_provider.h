/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* SPDX-License-Identifier: MIT */
#ifndef NEXUS_COLLECTION_PROVIDER_H
#define NEXUS_COLLECTION_PROVIDER_H
#include "nexus_catalog.h"
typedef int (*nx_collection_query)(void *context,const char *sql);
int nx_collection_publish(const struct nx_catalog *catalog,nx_collection_query query,void *context,unsigned *published);
int nx_collection_owned(const char *sub_id,const char *note);
unsigned nx_collection_buttons(unsigned buttons,int library,const char *sub_id,const char *note);
#endif
