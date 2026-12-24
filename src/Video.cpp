#include "Layout.hpp"
#include <filesystem>
#include <cstdlib>

#if defined(__ANDROID__)
#include <Geode/Geode.hpp>
#include <Geode/cocos/platform/android/jni/JniHelper.h>
#elif defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#endif

namespace piart {
namespace {
Media unsupported() { return Media::fail("Video incompatible. Prueba MP4 H.264 o GIF."); }
Media tooLong() { return Media::fail("El video debe durar 6 segundos o menos."); }
bool dimensionsOK(int w,int h){
    return w>0 && h>0 && w<=4096 && h<=4096 && int64_t(w)*h<=9000000;
}
void videoSize(Media& m,int w,int h) {
    double scale=std::min(1.,240./std::max(w,h));
    m.width=std::max(1,int(std::round(w*scale)));
    m.height=std::max(1,int(std::round(h*scale)));
}
}
#ifdef __ANDROID__
namespace {
struct Env {
    JavaVM* vm=nullptr;
    JNIEnv* e=nullptr;
    jobject reader=nullptr;
    jmethodID release=nullptr;
    bool attached=false;
    bool init(){
        vm=cocos2d::JniHelper::getJavaVM();
        if(!vm) return false;
        if(vm->GetEnv(reinterpret_cast<void**>(&e),JNI_VERSION_1_6)==JNI_EDETACHED){
            if(vm->AttachCurrentThread(&e,nullptr)!=JNI_OK) return false;
            attached=true;
        }
        return e!=nullptr;
    }
    bool failed(){
        if(!e->ExceptionCheck()) return false;
        e->ExceptionClear();
        return true;
    }
    ~Env(){
        if(e){
            failed();
            if(reader && release) e->CallVoidMethod(reader,release);
            failed();
        }
        if(attached) vm->DetachCurrentThread();
    }
};
}
Media video(std::string const& path) {
    Env j;
    if(!j.init()) return unsupported();
    auto* e=j.e;
    auto cls=e->FindClass("android/media/MediaMetadataRetriever");
    if(j.failed() || !cls) return unsupported();
    auto ctor=e->GetMethodID(cls,"<init>","()V");
    if(j.failed() || !ctor) return unsupported();
    j.reader=e->NewObject(cls,ctor);
    if(j.failed() || !j.reader) return unsupported();
    j.release=e->GetMethodID(cls,"release","()V");
    if(j.failed() || !j.release) return unsupported();
    auto set=e->GetMethodID(cls,"setDataSource","(Ljava/lang/String;)V");
    if(j.failed() || !set) return unsupported();
    auto u=std::filesystem::path(path).u16string();
    auto source=e->NewString(reinterpret_cast<jchar const*>(u.data()),jsize(u.size()));
    if(j.failed() || !source) return unsupported();
    e->CallVoidMethod(j.reader,set,source);
    if(j.failed()) return unsupported();
    auto meta=e->GetMethodID(cls,"extractMetadata","(I)Ljava/lang/String;");
    if(j.failed() || !meta) return unsupported();
    auto get=[&](int key)->int{
        auto str=static_cast<jstring>(e->CallObjectMethod(j.reader,meta,jint(key)));
        if(j.failed() || !str) return 0;
        auto chars=e->GetStringUTFChars(str,nullptr);
        if(j.failed() || !chars) return 0;
        auto value=std::strtoll(chars,nullptr,10);
        e->ReleaseStringUTFChars(str,chars);
        e->DeleteLocalRef(str);
        return value<=0 ? 0 : int(std::min(value,1000000LL));
    };
    int duration=get(9),width=get(18),height=get(19);
    if(duration>maxAnimationMs) return tooLong();
    if(!duration || !dimensionsOK(width,height)) return unsupported();
    auto fetch=e->GetMethodID(cls,"getScaledFrameAtTime","(JIII)Landroid/graphics/Bitmap;");
    if(j.failed() || !fetch) return Media::fail("Para este video usa Android 8.1 o posterior.");
    auto bitmap=e->FindClass("android/graphics/Bitmap");
    if(j.failed() || !bitmap) return unsupported();
    auto getW=e->GetMethodID(bitmap,"getWidth","()I");
    if(j.failed() || !getW) return unsupported();
    auto getH=e->GetMethodID(bitmap,"getHeight","()I");
    if(j.failed() || !getH) return unsupported();
    auto read=e->GetMethodID(bitmap,"getPixels","([IIIIIII)V");
    if(j.failed() || !read) return unsupported();
    auto recycle=e->GetMethodID(bitmap,"recycle","()V");
    if(j.failed() || !recycle) return unsupported();
    auto arr=e->NewIntArray(240*240);
    if(j.failed() || !arr) return unsupported();
    std::vector<jint> pixel(240*240);
    Media m;
    for(int ms=0;ms<duration;ms+=50){
        auto frame=e->CallObjectMethod(j.reader,fetch,jlong(ms)*1000,jint(3),jint(240),jint(240));
        if(j.failed() || !frame) return unsupported();
        int w=e->CallIntMethod(frame,getW);
        if(j.failed()) return unsupported();
        int h=e->CallIntMethod(frame,getH);
        if(j.failed() || w<1 || w>240 || h<1 || h>240) return unsupported();
        if(!ms) videoSize(m,w,h);
        if(m.width!=w || m.height!=h) return unsupported();
        e->CallVoidMethod(frame,read,arr,0,w,0,0,w,h);
        if(j.failed()) return unsupported();
        e->GetIntArrayRegion(arr,0,w*h,pixel.data());
        if(j.failed()) return unsupported();
        e->CallVoidMethod(frame,recycle);
        if(j.failed()) return unsupported();
        e->DeleteLocalRef(frame);
        m.durations.push_back(std::min(50,duration-ms));
        for(int i=0;i<w*h;++i){
            uint32_t c=uint32_t(pixel[i]);
            m.pixels.push_back(uint8_t(c>>16));m.pixels.push_back(uint8_t(c>>8));
            m.pixels.push_back(uint8_t(c));m.pixels.push_back(255);
        }
    }
    return m;
}
#elif defined(_WIN32)
using Microsoft::WRL::ComPtr;
Media video(std::string const& path){
    if(FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) return unsupported();
    struct EndCOM {~EndCOM(){CoUninitialize();}} endCom;
    if(FAILED(MFStartup(MF_VERSION))) return unsupported();
    struct EndMF {~EndMF(){MFShutdown();}} endMF;
    ComPtr<IMFAttributes> attributes;
    if(FAILED(MFCreateAttributes(&attributes,2)) ||
       FAILED(attributes->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING,TRUE))) return unsupported();
    ComPtr<IMFSourceReader> src;
    auto local=std::filesystem::path(std::u8string(reinterpret_cast<char8_t const*>(path.data()),path.size()));
    if(FAILED(MFCreateSourceReaderFromURL(local.c_str(),attributes.Get(),&src))) return unsupported();
    constexpr DWORD stream=MF_SOURCE_READER_FIRST_VIDEO_STREAM;
    if(FAILED(src->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS,FALSE)) ||
       FAILED(src->SetStreamSelection(stream,TRUE))) return unsupported();
    PROPVARIANT info{};
    if(FAILED(src->GetPresentationAttribute(MF_SOURCE_READER_MEDIASOURCE,MF_PD_DURATION,&info))) return unsupported();
    auto ticks=info.vt==VT_UI8?info.uhVal.QuadPart:0;
    PropVariantClear(&info);
    if(ticks>uint64_t(maxAnimationMs)*10000) return tooLong();
    if(!ticks) return unsupported();
    int duration=int((ticks+9999)/10000);
    ComPtr<IMFMediaType> type;
    if(FAILED(MFCreateMediaType(&type)) || FAILED(type->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Video)) ||
       FAILED(type->SetGUID(MF_MT_SUBTYPE,MFVideoFormat_RGB32)) ||
       FAILED(src->SetCurrentMediaType(stream,nullptr,type.Get()))) return unsupported();
    ComPtr<IMFMediaType> actual;
    UINT32 w=0,h=0;
    if(FAILED(src->GetCurrentMediaType(stream,&actual)) ||
       FAILED(MFGetAttributeSize(actual.Get(),MF_MT_FRAME_SIZE,&w,&h)) ||
       !dimensionsOK(int(w),int(h))) return unsupported();
    UINT32 rawStride=0;
    if(FAILED(actual->GetUINT32(MF_MT_DEFAULT_STRIDE,&rawStride))) rawStride=w*4;
    auto stride=static_cast<LONG>(rawStride);
    if(std::abs(int64_t(stride))<int64_t(w)*4 || std::abs(int64_t(stride))>65536) return unsupported();
    Media m;videoSize(m,int(w),int(h));
    int last=-50;
    for(int i=0;i<2000;++i){
        DWORD flags=0; LONGLONG time=0;
        ComPtr<IMFSample> sample;
        if(FAILED(src->ReadSample(stream,0,nullptr,&flags,&time,&sample)) ||
           flags&(MF_SOURCE_READERF_ERROR|MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED)) return unsupported();
        if(flags&MF_SOURCE_READERF_ENDOFSTREAM) break;
        if(!sample) continue;
        int ms=m.durations.empty()?0:int(std::clamp<LONGLONG>(time/10000,0,duration));
        if(ms<last+50 || ms>=duration) continue;
        ComPtr<IMFMediaBuffer> buffer;
        if(FAILED(sample->ConvertToContiguousBuffer(&buffer))) return unsupported();
        BYTE* pixels=nullptr;DWORD len=0;
        if(FAILED(buffer->Lock(&pixels,nullptr,&len))) return unsupported();
        if(!pixels || size_t(len)<size_t(std::abs(stride))*(h-1)+w*4){buffer->Unlock();return unsupported();}
        if(!m.durations.empty()) m.durations.back()=ms-last;
        m.durations.push_back(duration-ms);last=ms;
        for(int y=0;y<m.height;++y){
            auto sy=(2*y+1)*h/(2*m.height);
            auto row=pixels+size_t(stride<0?h-1-sy:sy)*std::abs(stride);
            for(int x=0;x<m.width;++x){
                auto bgr=row+((2*x+1)*w/(2*m.width))*4;
                m.pixels.push_back(bgr[2]);m.pixels.push_back(bgr[1]);
                m.pixels.push_back(bgr[0]);m.pixels.push_back(255);
            }
        }
        buffer->Unlock();
    }
    if(!m.valid()) return unsupported();
    return m;
}
#endif
}
