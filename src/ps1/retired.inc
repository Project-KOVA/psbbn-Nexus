/* SPDX-License-Identifier: MIT. Preserve a returning disc's ID outside the
 * bounded active catalog. The existing state lock also covers these files. */
static void retired_name(char name[80],const struct nx_ps1_catalog *catalog,
                         const struct nx_ps1_record *record)
{
    const char *p;
    char metadata[112];
    unsigned char digest[32];
    static const char hex[]="0123456789abcdef";
    NpSha256 hash;
    unsigned i;
    /* Use text for numeric fields so host and target keys are identical.
     * Invalid VCDs have no header identity; include their modification token. */
    snprintf(metadata,sizeof(metadata),"%08x/%llx/%llx/%llx/%llx",catalog->serial,
             (unsigned long long)catalog->offset,(unsigned long long)catalog->volume_bytes,
             (unsigned long long)record->size,(unsigned long long)(record->serial[0]?0:record->modified));
    np_sha256_init(&hash);
    np_sha256_update(&hash,metadata,strlen(metadata)+1);
    np_sha256_update(&hash,catalog->marker,sizeof(catalog->marker));
    np_sha256_update(&hash,record->header,sizeof(record->header));
    for(p=record->path;*p;p++){
        unsigned char c=(unsigned char)*p;
        if(c>='A'&&c<='Z')c+='a'-'A';
        np_sha256_update(&hash,&c,1);
    }
    np_sha256_final(&hash,digest);
    strcpy(name,"retired-");
    for(i=0;i<sizeof(digest);i++){
        name[8+2*i]=hex[digest[i]>>4];
        name[9+2*i]=hex[digest[i]&15];
    }
    name[72]=0;
}

static int catalog_has_id(const struct nx_ps1_catalog *c,uint64_t id)
{
    unsigned i;
    for(i=0;i<c->count;i++)if(c->records[i].id==id)return 1;
    return 0;
}

static int reconcile_retired(struct nx_ps1_catalog *current,const struct nx_ps1_catalog *saved)
{
    unsigned i;
    char name[80],uri[40];
    for(i=0;i<saved->count;i++){
        const struct nx_ps1_record *r=saved->records+i;
        if(path_index(current,r->path)<current->count)continue;
        retired_name(name,current,r);
        if(!nx_ps1_uri(r->id,uri)||store(name,uri,strlen(uri)+1))return -1;
    }
    for(i=0;saved->next_id&&i<current->count;i++){
        struct nx_ps1_record *r=current->records+i;
        unsigned char *data=NULL;
        size_t bytes=0;
        uint64_t id;
        int status;
        if(r->id<saved->next_id)continue;
        retired_name(name,current,r);
        status=read_state(name,&data,&bytes,sizeof(uri));
        if(status==1)continue;
        if(status||bytes<2||data[bytes-1]||strlen((char *)data)+1!=bytes||
           !nx_ps1_uri_id((char *)data,&id)){free(data);return -1;}
        free(data);
        /* A failed publication can leave an archive copy of a live ID. */
        if(id<saved->next_id&&!catalog_has_id(saved,id)&&!catalog_has_id(current,id))r->id=id;
    }
    return 0;
}
