/* SPDX-License-Identifier: MIT */
/* Check the stock-facing POSIX callbacks with an ordinary exFAT image. */
#include "../../src/media/movie_collection_output.c"
#include <assert.h>

int main(int argc, char **argv)
{
    assert(argc==4);
    struct session session={.disk=open(argv[1],O_RDONLY)};
    assert(session.disk>=0);
    off64_t length=lseek64(session.disk,0,SEEK_END);
    assert(length>0);
    struct nx_reader disk={&session,(uint64_t)length,disk_read};
    struct nx_hybrid_layout layout;
    assert(!nx_hybrid_layout(&disk,&layout));
    assert(!nx_exfat_open(&session.volume,&disk,layout.exfat_offset,layout.exfat_length));
    assert(strlen(argv[2])<sizeof(session.saved.path));
    strcpy(session.saved.path,argv[2]);
    session.named_sample=1;
    assert(nx_exfat_walk_under(&session.volume,"Movies",select_movie,&session)==NX_EX_END);
    assert(session.saved.bytes>131072);

    strcpy(psm_stream.alias,"/nexus/movie/fixture.psm");
    psm_stream.fd=-1;
    psm_stream.session=&session;
    assert(psm_open(psm_stream.alias,O_WRONLY)==-1 && errno==EACCES);
    int fd=psm_open("file:/nexus/movie/fixture.psm",O_RDONLY);
    assert(fd>=0 && fd!=session.disk);
    assert(psm_seek(fd,0,SEEK_END)==(off_t)session.saved.bytes);
    char actual[131072], expected[131072];
    assert(psm_read(fd,actual,1)==0);
    assert(psm_seek(fd,1,SEEK_END)==(off_t)session.saved.bytes+1);
    assert(psm_read(fd,actual,1)==0);
    assert(psm_seek(fd,-1,SEEK_SET)==-1 && errno==EINVAL);
    assert(psm_seek(fd,-38,SEEK_CUR)==(off_t)session.saved.bytes-37);
    assert(psm_read(fd,actual,64)==37);
    assert(psm_seek(fd,0,SEEK_SET)==0);
    int reference=psm_open(argv[3],O_RDONLY);
    assert(reference>=0 && reference!=fd);
    ssize_t count;
    while ((count=psm_read(fd,actual,sizeof(actual)))>0) {
        assert(psm_read(reference,expected,sizeof(expected))==count);
        assert(!memcmp(actual,expected,(size_t)count));
    }
    assert(count==0 && psm_read(reference,expected,1)==0);
    assert(!psm_close(reference) && !psm_close(fd));
    assert(psm_stream.fd==-1 && psm_stream.bytes_read==session.saved.bytes+37);
    assert(!close(session.disk));
    puts("Stock-facing PSM open, seek, read and close matched the exFAT movie bytes.");
    return 0;
}
