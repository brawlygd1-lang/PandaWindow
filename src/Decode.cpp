#include "Layout.hpp"
#include <filesystem>
#include <fstream>
#include <memory>
#include <cstring>
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_ONLY_BMP
#define STBI_ONLY_TGA
#define STBI_ONLY_GIF
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_MAX_DIMENSIONS 8192
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

namespace piart {
static void dimensions(Media& m,int w,int h,int limit) {
    double scale=std::min(1.,double(limit)/std::max(w,h));
    m.width=std::max(1,int(std::round(w*scale)));
    m.height=std::max(1,int(std::round(h*scale)));
}
// One bounded RGBA frame at a time. All conversion happens on the import worker.
static bool append(Media& m,const uint8_t* rgba,int w,int h,int ms){
    size_t size=size_t(m.width)*m.height*4, pos=m.pixels.size();
    if(pos+size>itemBytes || m.durations.size()>=maxFrames) return false;
    m.pixels.resize(pos+size);
    m.durations.push_back(ms);
    auto* dst=m.pixels.data()+pos;
    if(m.width==w && m.height==h) { std::memcpy(dst,rgba,size); return true; }
    for(int y=0;y<m.height;++y) {
        int sy=(2*y+1)*h/(2*m.height);
        for(int x=0;x<m.width;++x) {
            int sx=(2*x+1)*w/(2*m.width);
            std::memcpy(dst+(y*m.width+x)*4,rgba+(sy*w+sx)*4,4);
        }
    }
    return true;
}

static Media gif(std::vector<uint8_t> const& bytes,int w,int h) {
    // Pinned stb 2.34 incremental decoder. Keep only the disposal reference
    // and downsampled output, never all full-size decoded frames.
    stbi__context ctx{};
    stbi__start_mem(&ctx,bytes.data(),int(bytes.size()));
    stbi__gif g{};
    struct Cleanup { stbi__gif& g; ~Cleanup(){stbi_image_free(g.out);} } cleanup{g};
    Media m;dimensions(m,w,h,240);
    std::vector<uint8_t> prior;
    int channels=0, elapsed=0, next=0;
    for(int frame=0;;++frame){
        auto* row=stbi__gif_load_next(&ctx,&g,&channels,4,prior.empty()?nullptr:prior.data());
        if(row==reinterpret_cast<stbi_uc*>(&ctx)) break;
        if(!row || g.w!=w || g.h!=h) return Media::fail("GIF incompleto o incompatible.");
        if(frame>=600 || int64_t(frame+1)*w*h>220000000)
            return Media::fail("GIF muy grande. Reduce su resolucion o duracion.");
        int delay=g.delay>0 ? g.delay : 100;
        if(delay>maxAnimationMs-elapsed) return Media::fail("El GIF debe durar 6 segundos o menos.");
        if(elapsed>=next) {
            if(!append(m,row,w,h,delay)) return Media::fail("GIF muy largo. Recortalo o reduce su tamano.");
            next=elapsed+50;
        } else m.durations.back()+=delay;
        elapsed+=delay;
        if((g.eflags & 0x1c)!=0x0c) {
            prior.resize(size_t(w)*h*4);
            std::memcpy(prior.data(),row,prior.size());
        }
    }
    if(!m.valid()) return Media::fail("No hay fotogramas compatibles.");
    return m;
}

#if defined(__ANDROID__) || defined(_WIN32)
Media video(std::string const& path);
#endif
Media readMedia(std::string const& path) {
    std::ifstream f(std::filesystem::path(std::u8string(reinterpret_cast<char8_t const*>(path.data()),path.size())),std::ios::binary|std::ios::ate);
    if(!f) return Media::fail("Elige un archivo guardado en el dispositivo.");
    auto length=static_cast<std::streamoff>(f.tellg());
    if(length<8 || length>32*1024*1024) return Media::fail("Archivo vacio o mayor a 32 MB.");
#if defined(__ANDROID__) || defined(_WIN32)
    // Detect local MP4/MOV containers by their box type, including files
    // copied to a temporary path without a filename extension by the picker.
    f.seekg(0);
    char header[8]{};
    if(!f.read(header,8)) return Media::fail("Error al leer el archivo.");
    if(!std::memcmp(header+4,"ftyp",4) || !std::memcmp(header+4,"moov",4) ||
        !std::memcmp(header+4,"mdat",4)) {
        f.close();
        return video(path);
    }
#endif
    std::vector<uint8_t> bytes(static_cast<size_t>(length));
    f.seekg(0);
    if(!f.read(reinterpret_cast<char*>(bytes.data()),length)) return Media::fail("Error al leer el archivo.");
    int w=0,h=0,c=0;
    if(!stbi_info_from_memory(bytes.data(),int(length),&w,&h,&c) || w<1 || h<1)
        return Media::fail("Usa PNG, JPG, BMP, TGA, GIF o MP4 de hasta 6 s.");
    bool animated=std::memcmp(bytes.data(),"GIF8",4)==0;
    if(int64_t(w)*h>(animated?4200000:16800000) || w>8192 || h>8192)
        return Media::fail("Resolucion demasiado alta. Reduce la imagen.");
    if(animated) return gif(bytes,w,h);
    std::unique_ptr<stbi_uc,decltype(&stbi_image_free)> pix(
        stbi_load_from_memory(bytes.data(),int(length),&w,&h,&c,4),stbi_image_free);
    if(!pix) return Media::fail("No se pudo leer la imagen.");
    Media m;dimensions(m,w,h,1536);
    if(!append(m,pix.get(),w,h,100)) return Media::fail("Imagen demasiado grande.");
    return m;
}
}
