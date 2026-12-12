/* Host comparison with the pinned original image classes and double scaler. */
#include "imagergba.h"
#include "eiclsize.h"
#include "imgopquadpointzoom.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

struct image_view {
    unsigned width, height;
    unsigned char *image, *palette;
};
extern "C" int nx_scale_photo(const image_view *, image_view *);

int main()
{
    const unsigned sizes[][4] = {
        {1,1,69,3}, {11,1,7,5}, {1,17,65,1}, {17,13,17,13},
        {31,19,129,37}, {77,95,23,64}, {640,448,161,113},
        {65537,1,65539,1}, {3,2,0,4}, {3,2,5,0}
    };
    unsigned cases = 0, bytes = 0;
    for (const auto &size : sizes) {
        for (auto type : {ImageRGBA::RGBA8888, ImageRGBA::INDEX8}) {
            unsigned sw=size[0], sh=size[1], dw=size[2], dh=size[3];
            ImageRGBA src(sw, sh, 255, type), expected(1,1,255,ImageRGBA::RGBA8888);
            auto pixels = static_cast<unsigned char *>(src.GetImageBufferPtr());
            auto palette = static_cast<unsigned char *>(src.GetClutBufferPtr());
            for (unsigned i=0; i < sw*sh*(palette ? 1 : 4); ++i)
                pixels[i] = (i*87 + i/157 + 31) & 255;
            if (palette)
                for (unsigned i=0; i<1024; ++i) palette[i] = (41*i + i/3) & 255;
            EiclSize request(dw,dh);
            assert(ImgOpQuadPointZoom::QuadPointZoom(&src,&expected,&request) == 0);
            std::vector<unsigned char> result(dw*dh*4 + 2, 0xbd);
            image_view input{sw,sh,pixels,palette}, output{dw,dh,result.data()+1,nullptr};
            assert(nx_scale_photo(&input,&output) == 0);
            assert(!std::memcmp(output.image,expected.GetImageBufferPtr(),dw*dh*4));
            assert(result.front() == 0xbd && result.back() == 0xbd);
            bytes += dw*dh*4;
            ++cases;
        }
    }
    std::printf("{\"cases\":%u,\"matchingBytes\":%u,\"hostReference\":true}\n", cases, bytes);
}
