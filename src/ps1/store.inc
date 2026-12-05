/* SPDX-License-Identifier: MIT. Local-system publication; never game-volume IO. */
static int state_path(char out[1024],const char *name)
{ int n=snprintf(out,1024,"%s/%s",state_root,name);return n>0&&n<1024; }
static int store_state(const char *name,const void *data,size_t bytes,int replace)
{
    char target[1024],temp[1050];size_t at=0;int fd=-1,dir=-1,result=-1,n;
    if(!state_path(target,name))return -1;
    n=snprintf(temp,sizeof(temp),"%s.tmp.XXXXXX",target);if(n<0||n>=(int)sizeof(temp))return -1;
    {
        char parent[1024],*slash;strcpy(parent,target);slash=strrchr(parent,'/');if(!slash)return -1;*slash=0;
        dir=open(parent,O_RDONLY|O_DIRECTORY|O_NOFOLLOW);if(dir<0)return -1;
    }
    fd=mkstemp(temp);if(fd<0)goto end;
    if(fchmod(fd,0644))goto end;
    while(at<bytes) {
        ssize_t count=write(fd,(const char *)data+at,bytes-at);
        if(count<0&&errno==EINTR)continue;
        if(count<=0)goto end;
        at+=(size_t)count;
    }
    if(fsync(fd))goto end;
    if(close(fd)){fd=-1;goto end;}fd=-1;
    if(replace ? rename(temp,target) : link(temp,target)){
        if(!replace&&errno==EEXIST)result=1;
        goto end;
    }
    if((!replace&&unlink(temp))||fsync(dir))goto end;
    result=0;
end:
    if(fd>=0)close(fd);
    if(result)unlink(temp);
    close(dir);return result;
}
static int store(const char *name,const void *data,size_t bytes)
{ return store_state(name,data,bytes,1); }
static int read_state(const char *name,unsigned char **out,size_t *bytes,size_t limit)
{
    char path[1024];struct stat st;int fd,result=-1;size_t at=0;unsigned char *data;
    *out=NULL;*bytes=0;if(!state_path(path,name))return -1;
    fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);if(fd<0)return errno==ENOENT?1:-1;
    if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size<=0||(uint64_t)st.st_size>limit){close(fd);return -1;}
    data=malloc((size_t)st.st_size);if(!data){close(fd);return -1;}
    while(at<(size_t)st.st_size) {
        ssize_t count=read(fd,data+at,(size_t)st.st_size-at);
        if(count<0&&errno==EINTR)continue;
        if(count<=0)goto end;
        at+=(size_t)count;
    }
    result=0;
end:
    if(close(fd))result=-1;
    if(result)free(data);else{*out=data;*bytes=at;}
    return result;
}
static int catalog_load(struct nx_ps1_catalog *c)
{
    unsigned char *data=NULL;size_t bytes=0;int result=read_state("catalog.nxp",&data,&bytes,NX_PS1_CATALOG_MAX);
    if(!result)result=nx_ps1_catalog_decode(data,bytes,c);
    free(data);return result;
}
static int clear_incomplete(void)
{
    char path[1024];int fd,result;
    if(!state_path(path,"incomplete")||(unlink(path)&&errno!=ENOENT))return -1;
    fd=open(state_root,O_RDONLY|O_DIRECTORY);if(fd<0)return -1;
    result=fsync(fd);if(close(fd))result=-1;
    if(result)store("incomplete","NXP1\n",5);
    return result;
}
static int runtime_enabled(void)
{
    unsigned char *data=NULL;size_t bytes=0;int result;
    const char *version = "NXP1\n";
#if defined(NX_PS1_PHYSICAL_CARD_RUNTIME) && NX_PS1_PHYSICAL_CARD_RUNTIME == 3
    version = "NXP6\n";
#elif defined(NX_PS1_PHYSICAL_CARD_RUNTIME) && NX_PS1_PHYSICAL_CARD_RUNTIME == 2
    version = "NXP5\n";
#elif defined(NX_PS1_PHYSICAL_CARD_RUNTIME) && NX_PS1_PHYSICAL_CARD_RUNTIME == 1
    version = "NXP4\n";
#endif
    /* A checked stage supplies this receipt only with the matching native app.
     * No receipt => visible rows, disabled launch. It is not a runtime ELF hash
     * readback and does not establish physical compatibility. */
    result=read_state("capabilities",&data,&bytes,80);
    if(!result)result=bytes!=70||memcmp(data,version,5)||memcmp(data+5,NX_PS1_EXPECTED_CORE,64)||data[69]!='\n';
    free(data);return result==0;
}
