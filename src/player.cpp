#include "player.h"
#include <windows.h>
#include <d3d11.h>
#include <d3d10.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfmediaengine.h>
#include <wrl.h>
#include <shlwapi.h>
#include <atomic>
#include <stdexcept>

namespace preview {
using namespace Microsoft::WRL;
namespace {
thread_local bool mediaStarted=false;
// Reuse one multithread-protected device while navigating. Repeated device
// creation can leave the display driver busy long after the stream closes.
thread_local ComPtr<ID3D11Device> videoDeviceCache;
void require(HRESULT hr) {
    if (FAILED(hr)) throw std::runtime_error("Media unavailable or missing codec");
}
class Events final : public RuntimeClass<RuntimeClassFlags<ClassicCom>,IMFMediaEngineNotify> {
public:
    std::atomic<bool> failed=false;
    std::atomic<DWORD> code{};
    STDMETHODIMP EventNotify(DWORD event,DWORD_PTR arg,DWORD extended) override {
        if (event==MF_MEDIA_ENGINE_EVENT_NOTIFYSTABLESTATE && arg) SetEvent(HANDLE(arg));
        if (event==MF_MEDIA_ENGINE_EVENT_ERROR) { code=extended; failed=true; }
        return S_OK;
    }
};
}
struct Player::State {
    bool audio=false;
    ComPtr<Events> events;
    ComPtr<IMFMediaEngine> engine;
    ComPtr<IMFByteStream> stream;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IMFDXGIDeviceManager> manager;
    ComPtr<ID3D11Texture2D> surface,staging;
    camera::Size size{};
    void videoDevice(IMFAttributes* attrs) {
        auto create=[&](D3D_DRIVER_TYPE type) {
            return D3D11CreateDevice(nullptr,type,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT|
                (type==D3D_DRIVER_TYPE_HARDWARE?D3D11_CREATE_DEVICE_VIDEO_SUPPORT:0),
                nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context);
        };
        if (videoDeviceCache && SUCCEEDED(videoDeviceCache->GetDeviceRemovedReason())) {
            device=videoDeviceCache;
            device->GetImmediateContext(&context);
        } else {
            if (FAILED(create(D3D_DRIVER_TYPE_HARDWARE))) require(create(D3D_DRIVER_TYPE_WARP));
            ComPtr<ID3D10Multithread> threads;
            require(device.As(&threads));
            threads->SetMultithreadProtected(TRUE);
            videoDeviceCache=device;
        }
        UINT token{};
        require(MFCreateDXGIDeviceManager(&token,&manager));
        require(manager->ResetDevice(device.Get(),token));
        require(attrs->SetUnknown(MF_MEDIA_ENGINE_DXGI_MANAGER,manager.Get()));
        require(attrs->SetUINT32(MF_MEDIA_ENGINE_VIDEO_OUTPUT_FORMAT,DXGI_FORMAT_B8G8R8A8_UNORM));
    }
    void allocate(DWORD width,DWORD height) {
        // Bound CPU readback even on large camera footage.
        double factor=std::min({1.,1920./width,1920./height});
        size={unsigned(std::max(1L,std::lround(width*factor))),unsigned(std::max(1L,std::lround(height*factor)))};
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width=size.w; desc.Height=size.h;
        desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
        desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        require(device->CreateTexture2D(&desc,nullptr,&surface));
        desc.Usage=D3D11_USAGE_STAGING;
        desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        desc.BindFlags=0;
        require(device->CreateTexture2D(&desc,nullptr,&staging));
    }
    ~State() {
        if (engine) { engine->SetMuted(TRUE); engine->Pause(); engine->Shutdown(); }
        if (stream) stream->Close();
        engine.Reset(); stream.Reset(); manager.Reset();
        surface.Reset(); staging.Reset();
        if (context) context->Flush();
    }
};

Player::Player():s(std::make_unique<State>()) {}
Player::~Player()=default;
void Player::shutdownWorker() {
    if (mediaStarted) MFShutdown();
    if (videoDeviceCache) {
        ComPtr<ID3D11DeviceContext> ctx;
        videoDeviceCache->GetImmediateContext(&ctx);
        ctx->ClearState();
        ctx->Flush();
        videoDeviceCache.Reset();
    }
    mediaStarted=false;
}
void Player::open(const std::filesystem::path& path,bool audioOnly) {
    static const HMODULE platform=LoadLibraryExW(L"mfplat.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!platform)
        throw std::runtime_error("Windows Media Foundation is unavailable");
    if (!mediaStarted) {
        require(MFStartup(MF_VERSION));
        mediaStarted=true;
    }
    s->audio=audioOnly;
    s->events=Make<Events>();
    ComPtr<IMFAttributes> attrs;
    require(MFCreateAttributes(&attrs,4));
    require(attrs->SetUnknown(MF_MEDIA_ENGINE_CALLBACK,s->events.Get()));
    if (!audioOnly) s->videoDevice(attrs.Get());
    ComPtr<IMFMediaEngineClassFactory> factory;
    require(CoCreateInstance(CLSID_MFMediaEngineClassFactory,nullptr,CLSCTX_INPROC_SERVER,
                             IID_PPV_ARGS(&factory)));
    require(factory->CreateInstance(audioOnly?MF_MEDIA_ENGINE_AUDIOONLY:0,attrs.Get(),&s->engine));
    require(s->engine->SetAutoPlay(FALSE));
    require(s->engine->SetMuted(!audioOnly));
    require(MFCreateFile(MF_ACCESSMODE_READ,MF_OPENMODE_FAIL_IF_NOT_EXIST,
                         MF_FILEFLAGS_NONE,path.c_str(),&s->stream));
    ComPtr<IMFMediaEngineEx> ex;
    require(s->engine.As(&ex));
    wchar_t url[4096]{};
    DWORD length=4096;
    require(UrlCreateFromPathW(std::filesystem::absolute(path).c_str(),url,&length,0));
    BSTR name=SysAllocString(url);
    HRESULT hr=ex->SetSourceFromByteStream(s->stream.Get(),name);
    SysFreeString(name);
    require(hr);
}
void Player::start() { if (FAILED(s->engine->Play())) s->events->failed=true; }
void Player::stop() { s.reset(); }
void Player::toggle() {
    if (!paused()) s->engine->Pause();
    else {
        if (s->engine->IsEnded()) s->engine->SetCurrentTime(0);
        s->engine->Play();
    }
}
void Player::mute() { s->engine->SetMuted(!muted()); }
void Player::seek(double fraction) {
    if (duration()>0) s->engine->SetCurrentTime(std::clamp(fraction,0.,1.)*duration());
}
bool Player::paused() const { return s->engine->IsPaused() || s->engine->IsEnded(); }
bool Player::muted() const { return s->engine->GetMuted()!=FALSE; }
double Player::duration() const {
    double d=s->engine->GetDuration();
    return std::isfinite(d) && d>0 ? d : 0;
}
double Player::position() const {
    double t=s->engine->GetCurrentTime();
    return std::isfinite(t)?std::max(0.,t):0;
}
bool Player::tick(camera::Frame& frame,std::string& error) {
    if (s->events->failed) {
        std::ostringstream msg;
        msg<<"Cannot play this file. Check the codec (0x"<<std::hex<<s->events->code.load()<<").";
        error=msg.str();
        return false;
    }
    if (s->audio) return false;
    if (!s->surface && s->engine->GetReadyState()>=MF_MEDIA_ENGINE_READY_HAVE_METADATA) {
        DWORD w{},h{};
        if (FAILED(s->engine->GetNativeVideoSize(&w,&h)) || !w || !h) {
            error="No playable video track"; return false;
        }
        try { s->allocate(w,h); }
        catch (const std::exception& e) { error=e.what(); return false; }
    }
    LONGLONG pts{};
    if (!s->surface || s->engine->OnVideoStreamTick(&pts)!=S_OK) return false;
    RECT dst{0,0,LONG(s->size.w),LONG(s->size.h)};
    MFVideoNormalizedRect src{0,0,1,1};
    MFARGB black{0,0,0,255};
    if (FAILED(s->engine->TransferVideoFrame(s->surface.Get(),&src,&dst,&black))) {
        error="Video frame unavailable"; return false;
    }
    frame.size=s->size;
    frame.pixels.resize(frame.size.area()*4);
    s->context->CopyResource(s->staging.Get(),s->surface.Get());
    D3D11_MAPPED_SUBRESOURCE read{};
    if (FAILED(s->context->Map(s->staging.Get(),0,D3D11_MAP_READ,0,&read))) {
        error="Cannot display video"; return false;
    }
    size_t stride=4*frame.size.w;
    for (unsigned i=0;i<frame.size.h;++i)
        memcpy(frame.pixels.data()+stride*i,static_cast<const BYTE*>(read.pData)+size_t(read.RowPitch)*i,stride);
    s->context->Unmap(s->staging.Get(),0);
    return true;
}
}
