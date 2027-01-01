#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <vector>
#include <iostream>
using Microsoft::WRL::ComPtr;
void check(HRESULT hr) { if (FAILED(hr)) throw hr; }
void write(const wchar_t* name) {
    ComPtr<IMFSinkWriter> writer;
    check(MFCreateSinkWriterFromURL(name,nullptr,nullptr,&writer));
    constexpr UINT w=640,h=360,rate=24;
    auto type=[&](GUID format){
        ComPtr<IMFMediaType> mt;
        check(MFCreateMediaType(&mt));
        check(mt->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Video));
        check(mt->SetGUID(MF_MT_SUBTYPE,format));
        check(mt->SetUINT32(MF_MT_INTERLACE_MODE,MFVideoInterlace_Progressive));
        check(MFSetAttributeSize(mt.Get(),MF_MT_FRAME_SIZE,w,h));
        check(MFSetAttributeRatio(mt.Get(),MF_MT_FRAME_RATE,rate,1));
        check(MFSetAttributeRatio(mt.Get(),MF_MT_PIXEL_ASPECT_RATIO,1,1));
        return mt;
    };
    auto output=type(MFVideoFormat_H264),input=type(MFVideoFormat_RGB32);
    check(output->SetUINT32(MF_MT_AVG_BITRATE,1000000));
    DWORD track{};
    check(writer->AddStream(output.Get(),&track));
    check(writer->SetInputMediaType(track,input.Get(),nullptr));
    check(writer->BeginWriting());
    for (UINT frame=0;frame<6*rate;++frame) {
        ComPtr<IMFMediaBuffer> buffer;
        check(MFCreateMemoryBuffer(w*h*4,&buffer));
        BYTE* data{};
        check(buffer->Lock(&data,nullptr,nullptr));
        for (UINT i=0;i<w*h;++i)
            reinterpret_cast<DWORD*>(data)[i]=((i%w+frame*6)%w<130)?0xffef9a23:0xff247493;
        check(buffer->Unlock());
        check(buffer->SetCurrentLength(w*h*4));
        ComPtr<IMFSample> sample;
        check(MFCreateSample(&sample));
        check(sample->AddBuffer(buffer.Get()));
        check(sample->SetSampleTime(frame*(10000000/rate)));
        check(sample->SetSampleDuration(10000000/rate));
        check(writer->WriteSample(track,sample.Get()));
    }
    check(writer->Finalize());
}
int wmain(int argc,wchar_t** argv) {
    if (argc!=2 || GetFileAttributesW(argv[1])!=INVALID_FILE_ATTRIBUTES) return 2;
    try {
        check(CoInitializeEx(nullptr,COINIT_MULTITHREADED));
        check(MFStartup(MF_VERSION));
        write(argv[1]);
        MFShutdown();
        CoUninitialize();
    } catch(HRESULT hr) { std::cerr<<std::hex<<hr<<"\n"; return 1; }
}
