#define NOMINMAX
#include "NativeVideo.h"
#include "TimedSlot.h"
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <dshow.h>
#include <wrl/client.h>
#include <wrl/implements.h>
#include <opencv2/imgproc.hpp>
#include <cmath>
#include <sstream>
#include <iostream>
#include <stdexcept>
#pragma comment(lib,"mfplat.lib")
#pragma comment(lib,"mf.lib")
#pragma comment(lib,"mfreadwrite.lib")
#pragma comment(lib,"mfuuid.lib")
#pragma comment(lib,"strmiids.lib")
#pragma comment(lib,"ole32.lib")

using Microsoft::WRL::ComPtr;
namespace {
void requireOk(HRESULT hr,const char* step) {
    if (FAILED(hr)) {
        std::ostringstream s;
        s << step << " failed (0x" << std::hex << (unsigned long)hr << ")";
        throw std::runtime_error(s.str());
    }
}
struct Runtime {
    HRESULT com = CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    HRESULT mf = MFStartup(MF_VERSION);
    ~Runtime() {
        if (SUCCEEDED(mf)) MFShutdown();
        if (SUCCEEDED(com)) CoUninitialize();
    }
};
struct Devices {
    IMFActivate** data = nullptr;
    UINT32 count = 0;
    ~Devices() {
        for (UINT32 i=0;i<count;++i) data[i]->Release();
        CoTaskMemFree(data);
    }
};
struct Mode {
    UINT32 w=0,h=0,n=0,d=0;
    GUID subtype{};
    bool parse(IMFMediaType* type) {
        return SUCCEEDED(type->GetGUID(MF_MT_SUBTYPE,&subtype)) &&
               SUCCEEDED(MFGetAttributeSize(type,MF_MT_FRAME_SIZE,&w,&h)) &&
               SUCCEEDED(MFGetAttributeRatio(type,MF_MT_FRAME_RATE,&n,&d)) && d && n && w && h;
    }
    int format() const {
        return subtype==MFVideoFormat_NV12 ? 1 : subtype==MFVideoFormat_YUY2 ? 2 :
               subtype==MFVideoFormat_MJPG ? 3 : 0;
    }
    double rate() const { return double(n)/d; }
};
struct Frame {
    HRESULT hr = S_OK;
    DWORD flags = 0;
    ComPtr<IMFSample> sample;
};
// ReadSample without a callback blocks until the next frame, forever if the
// camera stalls. With a callback the wait below has a deadline. The reader holds
// its own reference, so a late callback stays valid after NativeVideo is gone.
struct FrameCallback : Microsoft::WRL::RuntimeClass<
    Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IMFSourceReaderCallback> {
    TimedSlot<Frame> frames;
    TimedSlot<bool> flushed;
    STDMETHODIMP OnReadSample(HRESULT hr,DWORD,DWORD flags,LONGLONG,IMFSample* sample) override {
        Frame f;
        f.hr=hr; f.flags=flags; f.sample=sample;
        frames.put(std::move(f));
        return S_OK;
    }
    STDMETHODIMP OnFlush(DWORD) override { flushed.put(true); return S_OK; }
    STDMETHODIMP OnEvent(DWORD,IMFMediaEvent*) override { return S_OK; }
};
constexpr std::chrono::milliseconds frameLimit(500);
}
struct NativeVideo::Impl {
    Runtime runtime;
    ComPtr<IMFMediaSource> source;
    ComPtr<IMFSourceReader> reader;
    ComPtr<FrameCallback> callback;
    bool requested=false;
    ComPtr<IAMCameraControl> control;
    long saved=0, flags=0;
    bool restore=false;
    Mode active;
    std::vector<BYTE> bytes;
    cv::Mat bgr;
    ~Impl() {
        if (restore) control->Set(CameraControl_Exposure,saved,flags);
        control.Reset();
        if (requested && reader && SUCCEEDED(reader->Flush(MF_SOURCE_READER_FIRST_VIDEO_STREAM))) {
            bool done=false;
            callback->flushed.take(done,frameLimit);
        }
        reader.Reset();
        if (source) source->Shutdown();
    }
    void open(int index) {
        requireOk(runtime.mf,"MFStartup");
        Devices devices;
        ComPtr<IMFAttributes> attrs;
        requireOk(MFCreateAttributes(&attrs,1),"Attributes");
        requireOk(attrs->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID),"Source type");
        requireOk(MFEnumDeviceSources(attrs.Get(),&devices.data,&devices.count),"Camera enumeration");
        if (index<0 || UINT32(index)>=devices.count) throw std::runtime_error("Camera not found");
        requireOk(devices.data[index]->ActivateObject(IID_PPV_ARGS(source.GetAddressOf())),"Camera activation");
        callback=Microsoft::WRL::Make<FrameCallback>();
        if (!callback) throw std::runtime_error("Reader callback unavailable");
        ComPtr<IMFAttributes> config;
        requireOk(MFCreateAttributes(&config,1),"Reader attributes");
        requireOk(config->SetUnknown(MF_SOURCE_READER_ASYNC_CALLBACK,callback.Get()),"Reader callback");
        requireOk(MFCreateSourceReaderFromMediaSource(source.Get(),config.Get(),&reader),"Reader");
    }
    std::string expose(CaptureOptions options) {
        std::ostringstream out;
        if (FAILED(source.As(&control)) || FAILED(control->Get(CameraControl_Exposure,&saved,&flags)))
            return options.exposureMode ? "exposure unsupported" : "exposure unknown";
        if (options.exposureMode) {
            const long mode=options.exposureMode==1 ? CameraControl_Flags_Auto : CameraControl_Flags_Manual;
            const long value=options.exposureMode==1 ? saved : options.exposureValue;
            restore=SUCCEEDED(control->Set(CameraControl_Exposure,value,mode));
            if (!restore) out << "exposure REJECTED ";
        }
        long current=0, state=0;
        if (SUCCEEDED(control->Get(CameraControl_Exposure,&current,&state)))
            out << "exposure=" << current << (state & CameraControl_Flags_Auto ? " auto" : " manual");
        return out.str();
    }
};
NativeVideo::NativeVideo(int index):impl(new Impl) { impl->open(index); }
NativeVideo::~NativeVideo() = default;
void NativeVideo::list() {
    for (DWORD i=0;;++i) {
        ComPtr<IMFMediaType> type;
        HRESULT hr=impl->reader->GetNativeMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM,i,&type);
        if (hr==MF_E_NO_MORE_TYPES) break;
        requireOk(hr,"Mode enumeration");
        Mode m;
        if (m.parse(type.Get()) && m.format())
            std::cout << "MODE " << m.w << " " << m.h << " " << m.rate() << " " << m.format() << std::endl;
    }
}
std::string NativeVideo::start(int width,int height,int fps,CaptureOptions options) {
    const DWORD stream=MF_SOURCE_READER_FIRST_VIDEO_STREAM;
    for (DWORD i=0;;++i) {
        ComPtr<IMFMediaType> t;
        HRESULT hr=impl->reader->GetNativeMediaType(stream,i,&t);
        if (hr==MF_E_NO_MORE_TYPES) break;
        requireOk(hr,"Mode enumeration");
        Mode m;
        if (!m.parse(t.Get()) || m.format()!=options.format || int(m.w)!=width ||
            int(m.h)!=height || std::abs(m.rate()-fps)>.51) continue;
        requireOk(impl->reader->SetCurrentMediaType(stream,nullptr,t.Get()),"Set native format");
        ComPtr<IMFMediaType> current;
        requireOk(impl->reader->GetCurrentMediaType(stream,&current),"Read active format");
        Mode& a=impl->active;
        if (!a.parse(current.Get()) || a.format()!=m.format() || a.w!=m.w || a.h!=m.h ||
            std::abs(a.rate()-m.rate())>.51 || width%2 || height%2)
            throw std::runtime_error("Camera changed requested format");
        impl->bytes.resize(size_t(width)*height*(a.format()==1 ? 3 : 4)/2);
        std::ostringstream s;
        s << "MF native " << options.name() << " " << width << "x" << height << "@" << a.rate()
          << " " << impl->expose(options);
        return s.str();
    }
    throw std::runtime_error("Unsupported native camera mode. Scan modes or choose Auto.");
}
bool NativeVideo::read(uint8_t* output) {
    if (!impl->requested) {
        requireOk(impl->reader->ReadSample(MF_SOURCE_READER_FIRST_VIDEO_STREAM,0,nullptr,nullptr,nullptr,nullptr),"Camera read");
        impl->requested=true;
    }
    // On timeout the request stays pending and the next call waits for it again.
    Frame frame;
    if (!impl->callback->frames.take(frame,frameLimit)) return false;
    impl->requested=false;
    requireOk(frame.hr,"Camera read");
    const DWORD flags=frame.flags;
    ComPtr<IMFSample> sample=frame.sample;
    if (flags & (MF_SOURCE_READERF_ERROR|MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED|MF_SOURCE_READERF_ENDOFSTREAM))
        throw std::runtime_error("Camera stream changed or stopped");
    if (!sample) return false;
    ComPtr<IMFMediaBuffer> buffer;
    requireOk(sample->ConvertToContiguousBuffer(&buffer),"Video buffer");
    auto& bytes=impl->bytes;
    DWORD size=DWORD(bytes.size()), length=0;
    ComPtr<IMF2DBuffer> plane;
    if (SUCCEEDED(buffer.As(&plane))) {
        requireOk(plane->GetContiguousLength(&length),"Frame size");
        if (length!=size) return false;
        requireOk(plane->ContiguousCopyTo(bytes.data(),size),"Frame copy");
    } else {
        BYTE* src=nullptr;
        requireOk(buffer->Lock(&src,nullptr,&length),"Buffer lock");
        if (length==size) memcpy(bytes.data(),src,size);
        buffer->Unlock();
        if (length!=size) return false;
    }
    const int w=impl->active.w,h=impl->active.h;
    const bool nv=impl->active.format()==1;
    cv::Mat raw(nv ? h*3/2 : h,w,nv ? CV_8UC1 : CV_8UC2,bytes.data());
    cv::cvtColor(raw,impl->bgr,nv ? cv::COLOR_YUV2BGR_NV12 : cv::COLOR_YUV2BGR_YUY2);
    cv::Mat out(h,w,CV_8UC3,output);
    cv::flip(impl->bgr,out,1);
    return true;
}
