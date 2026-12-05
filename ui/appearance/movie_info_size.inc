/* SPDX-License-Identifier: MIT */
/* Collection and Favorites both fetch the selected URI into cell offset 3908.
   Only the six movie-size format lookups use this destination and call frame. */
static void movie_info_size(void *amx, const int *args)
{
    if (args[0]!=16 || args[3]!=4420 || args[4]<24 ||
        next_instruction(amx)!=0x68c || !find_script(amx,2188,41196)) return;
    int *frame=address(amx,((const unsigned *)amx)[5]);
    if (!frame) return;
    switch (frame[1]) {
    case 0x67c0: case 0x6870: case 0x6918:
    case 0x6b14: case 0x6bc4: case 0x6c6c: break;
    default: return;
    }
    /* Use the Movie module already opened by this local scene. Balance the
       reference before returning so scene shutdown can unload it normally. */
    int handle=guest_call(*(const unsigned *)0x100d2814,
                          (void *)"/opt0/bn/modules/movie.so",2,0,0);
    if (handle) {
        void *module=(void *)(uintptr_t)(unsigned)handle;
        unsigned format=guest_call(*(const unsigned *)0x100d35c0,module,
                                   (uintptr_t)"nexusMovieInfoSize",0,0);
        if (format) guest_call(format,amx,3908,args[3],args[4]);
        guest_call(*(const unsigned *)0x100d9174,module,0,0,0);
    }
}
