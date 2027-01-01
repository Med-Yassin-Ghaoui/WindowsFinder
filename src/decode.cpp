#include "camera.h"
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <stdexcept>

namespace camera {
using Microsoft::WRL::ComPtr;
using Span=std::span<const unsigned char>;
static unsigned word(Span b,size_t p) { return b[p]*256u+b[p+1]; }

// Accept only 8-bit photographic JPEGs. No lossless sensor streams or depth planes.
Size header(Span b) {
    if (b.size()<4 || word(b,0)!=0xffd8) return {};
    Size dim;
    size_t p=2;
    while (p+4<=b.size() && b[p++]==0xff) {
        while (p<b.size() && b[p]==0xff) ++p;
        if (p+3>b.size()) return {};
        int marker=b[p++];
        unsigned n=word(b,p);
        if (n<2 || n>b.size()-p) return {};
        if (marker==0xc0 || marker==0xc1 || marker==0xc2) {
            if (n<11 || b[p+2]!=8 || (b[p+7]!=1 && b[p+7]!=3) || dim.w) return {};
            dim={word(b,p+5),word(b,p+3)};
        }
        if (marker==0xda) {
            for (size_t q=p+n;q+1<b.size();++q)
                if (b[q]==0xff && b[q+1]==0xd9) return dim;
            return {};
        }
        p+=n;
    }
    return {};
}

static void check(HRESULT hr) {
    if (FAILED(hr)) throw std::runtime_error("Unreadable image or missing codec");
}
static int tag(IWICBitmapFrameDecode* frame,const wchar_t* key) {
    ComPtr<IWICMetadataQueryReader> reader;
    PROPVARIANT v{};
    int number=0;
    if (SUCCEEDED(frame->GetMetadataQueryReader(&reader)) &&
        SUCCEEDED(reader->GetMetadataByName(key,&v)) && v.vt==VT_UI2) number=v.uiVal;
    PropVariantClear(&v);
    return number;
}

static Frame readFrame(std::span<unsigned char> bytes,const GUID& format,int flip,int colorSpace,
                       const std::wstring& profile,Size expected={}) {
    ComPtr<IWICImagingFactory> factory;
    check(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)));
    ComPtr<IWICStream> stream;
    check(factory->CreateStream(&stream));
    check(stream->InitializeFromMemory(bytes.data(),DWORD(bytes.size())));
    ComPtr<IWICBitmapDecoder> decoder;
    // Choose a single decoder explicitly. Never ask WIC to discover a RAW codec.
    if (format==GUID_ContainerFormatJpeg)
        check(CoCreateInstance(CLSID_WICJpegDecoder,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&decoder)));
    else check(factory->CreateDecoder(format,nullptr,&decoder));
    check(decoder->Initialize(stream.Get(),WICDecodeMetadataCacheOnDemand));
    ComPtr<IWICBitmapFrameDecode> frame;
    check(decoder->GetFrame(0,&frame));
    Size actual;
    check(frame->GetSize(&actual.w,&actual.h));
    if (!actual.allowed() || (expected.area() && (actual.w!=expected.w || actual.h!=expected.h)))
        throw std::runtime_error("Invalid or oversized image");
    Frame out;
    int exif=tag(frame.Get(),L"/app1/ifd/{ushort=274}");
    if (!exif) exif=tag(frame.Get(),L"/ifd/{ushort=274}");
    out.exif=orientation(exif,flip,actual);
    int declared=tag(frame.Get(),L"/app1/ifd/exif/{ushort=40961}");
    if (declared==1 || declared==2) colorSpace=declared;

    ComPtr<IWICColorContext> src,dst;
    check(factory->CreateColorContext(&src));
    check(factory->CreateColorContext(&dst));
    UINT count{};
    auto context=src.Get();
    WICColorContextType kind{};
    bool embedded=SUCCEEDED(frame->GetColorContexts(1,&context,&count)) && count &&
                  SUCCEEDED(src->GetType(&kind)) && kind==WICColorContextProfile;
    if (!embedded) {
        check(factory->CreateColorContext(src.ReleaseAndGetAddressOf()));
        check(src->InitializeFromExifColorSpace(colorSpace==2?2:1));
    }
    bool monitor=!profile.empty() && SUCCEEDED(dst->InitializeFromFilename(profile.c_str()));
    if (!monitor) {
        check(factory->CreateColorContext(dst.ReleaseAndGetAddressOf()));
        check(dst->InitializeFromExifColorSpace(1));
    }
    out.color=embedded?"ICC":colorSpace==2?"AdobeRGB":"sRGB";
    ComPtr<IWICBitmapSource> image=frame;
    if (embedded || colorSpace==2 || monitor) {
        ComPtr<IWICColorTransform> transform;
        check(factory->CreateColorTransformer(&transform));
        if (SUCCEEDED(transform->Initialize(frame.Get(),src.Get(),dst.Get(),GUID_WICPixelFormat32bppBGRA))) {
            image=transform;
            out.color+=monitor?"->monitor":"->sRGB";
        } else out.color+="(unmanaged)";
    }
    ComPtr<IWICFormatConverter> converter;
    check(factory->CreateFormatConverter(&converter));
    check(converter->Initialize(image.Get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,
                                nullptr,0,WICBitmapPaletteTypeCustom));
    image=converter;
    // WIC applies rotation before reflection.
    constexpr unsigned ops[]{0,0,8,2,16,1|8,1,1|16,3};
    if (out.exif!=1) {
        ComPtr<IWICBitmapFlipRotator> rotator;
        check(factory->CreateBitmapFlipRotator(&rotator));
        check(rotator->Initialize(image.Get(),WICBitmapTransformOptions(ops[out.exif])));
        image=rotator;
    }
    check(image->GetSize(&out.size.w,&out.size.h));
    if (out.size.area()!=actual.area()) throw std::runtime_error("Invalid rotated dimensions");
    out.pixels.resize(out.size.area()*4);
    check(image->CopyPixels(nullptr,out.size.w*4,UINT(out.pixels.size()),out.pixels.data()));
    return out;
}

Frame decode(std::span<unsigned char> jpeg,int flip,int colorSpace,const std::wstring& profile) {
    auto expected=header(jpeg);
    if (!expected.allowed()) throw std::runtime_error("Invalid JPEG dimensions");
    return readFrame(jpeg,GUID_ContainerFormatJpeg,flip,colorSpace,profile,expected);
}

Frame still(std::span<unsigned char> data,const std::wstring& ext,const std::wstring& profile) {
    const GUID* format=nullptr;
    if (ext==L".jpg" || ext==L".jpeg" || ext==L".jpe" || ext==L".jfif") format=&GUID_ContainerFormatJpeg;
    else if (ext==L".png") format=&GUID_ContainerFormatPng;
    else if (ext==L".gif") format=&GUID_ContainerFormatGif;
    else if (ext==L".bmp") format=&GUID_ContainerFormatBmp;
    else if (ext==L".tif" || ext==L".tiff") format=&GUID_ContainerFormatTiff;
    else if (ext==L".webp") format=&GUID_ContainerFormatWebp;
    else if (ext==L".heic" || ext==L".heif") format=&GUID_ContainerFormatHeif;
    if (!format) throw std::runtime_error("Unsupported image");
    return readFrame(data,*format,0,1,profile);
}
}
