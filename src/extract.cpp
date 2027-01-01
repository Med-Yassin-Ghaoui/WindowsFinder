#include "camera.h"
#include "raw_formats.h"
#include <windows.h>
#include <bcrypt.h>
#include <libraw/libraw.h>
#include <array>
#include <iomanip>
#include <memory>
#include <stdexcept>

namespace camera {
namespace {
struct File {
    HANDLE handle;
    ~File() { if (handle!=INVALID_HANDLE_VALUE) CloseHandle(handle); }
    bool read(int64_t at, Bytes& data) const {
        LARGE_INTEGER pos{};
        pos.QuadPart=at;
        DWORD count{};
        return SetFilePointerEx(handle,pos,nullptr,FILE_BEGIN) &&
            ReadFile(handle,data.data(),DWORD(data.size()),&count,nullptr) && count==data.size();
    }
};
struct Candidate {
    int index;
    Size size;
    int flip;
    Bytes jpeg;
};
std::string digest(Bytes& jpeg) {
    unsigned char hash[32];
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,jpeg.data(),ULONG(jpeg.size()),hash,32)<0)
        throw std::runtime_error("Cannot identify preview");
    std::ostringstream s;
    for (auto b:hash) s<<std::hex<<std::setw(2)<<std::setfill('0')<<int(b);
    return s.str();
}
void extract(Result& result, const std::filesystem::path& path,
             const std::wstring& profile, std::ostream& log, std::stop_token stop, size_t cacheBudget) {
    auto start=Clock::now();
    if (!isRaw(path)) throw std::runtime_error("Choose a supported camera RAW file");
    auto attr=GetFileAttributesW(path.c_str());
    if (attr==INVALID_FILE_ATTRIBUTES) throw std::runtime_error("Cannot access file");
    if (attr & (FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_OFFLINE|FILE_ATTRIBUTE_REPARSE_POINT|
                FILE_ATTRIBUTE_RECALL_ON_OPEN|FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS))
        throw std::runtime_error("Choose a local file, not a link or placeholder");
    File file{CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr)};
    LARGE_INTEGER length{};
    if (!GetFileSizeEx(file.handle,&length)) throw std::runtime_error("Cannot read file");
    result.fileSize=length.QuadPart;
    log<<"file_bytes="<<result.fileSize<<"\n";
    if (length.QuadPart<8 || length.QuadPart>512LL*1024*1024)
        throw std::runtime_error("Invalid or oversized RAW file");
    // Only metadata and indexed JPEG thumbnails cross this boundary.
    std::unique_ptr<libraw_data_t,decltype(&libraw_close)> raw(libraw_init(0),libraw_close);
    if (!raw || libraw_open_wfile(raw.get(),path.c_str())!=LIBRAW_SUCCESS)
        throw std::runtime_error("Unreadable or unsupported RAW file");
    const auto list=raw->thumbs_list;
    const int color=raw->color.ExifColorSpace, flip=raw->sizes.flip;
    log<<"camera="<<raw->idata.make<<" "<<raw->idata.model<<" flip="<<flip
       <<" color_space="<<color<<" candidates="<<list.thumbcount<<"\n";
    std::vector<Candidate> candidates;
    size_t budget=64*1024*1024;
    for (int i=0;i<list.thumbcount && i<LIBRAW_THUMBNAIL_MAXCOUNT;++i) {
        if (stop.stop_requested()) return;
        const auto& t=list.thumblist[i];
        log<<"candidate="<<i<<" offset="<<t.toffset<<" bytes="<<t.tlength;
        if (t.tformat!=LIBRAW_INTERNAL_THUMBNAIL_JPEG || t.tlength>budget ||
            !validRange(t.toffset,t.tlength,result.fileSize)) {
            log<<" rejected=format_or_range\n"; continue;
        }
        budget-=t.tlength;
        Bytes jpeg(t.tlength);
        if (!file.read(t.toffset,jpeg)) { log<<" rejected=read\n"; continue; }
        Size size=header(jpeg);
        log<<" jpeg="<<size.w<<"x"<<size.h;
        if (!size.allowed()) { log<<" rejected=header\n"; continue; }
        int rc=libraw_unpack_thumb_ex(raw.get(),i);
        const auto& thumb=raw->thumbnail;
        if (rc || thumb.tformat!=LIBRAW_THUMBNAIL_JPEG || !thumb.thumb ||
            thumb.tlength!=jpeg.size() || memcmp(thumb.thumb,jpeg.data(),jpeg.size())) {
            log<<" rejected=extraction\n"; continue;
        }
        log<<" verified\n";
        candidates.push_back({i,size,t.tflip<=7 ? int(t.tflip) : flip,std::move(jpeg)});
    }
    raw.reset();
    std::stable_sort(candidates.begin(),candidates.end(),[](auto& a,auto& b){
        return a.size.area()>b.size.area();
    });
    log<<"extract_ms="<<ms(start)<<"\n";
    for (auto& c:candidates) {
        if (stop.stop_requested()) return;
        // A full-size camera JPEG can exceed the entire neighbor cache once
        // decoded. Skip that speculative load, never substitute a smaller JPEG.
        if (c.size.area()*4+c.jpeg.capacity()>cacheBudget) {
            log<<"prefetch skipped: cache budget\n";
            return;
        }
        auto before=Clock::now();
        Frame frame;
        try { frame=decode(c.jpeg,c.flip,color,profile); }
        catch (const std::runtime_error& e) {
            log<<"candidate="<<c.index<<" rejected="<<e.what()<<"\n"; continue;
        }
        double elapsed=ms(before);
        log<<"chosen="<<c.index<<" jpeg="<<c.size.w<<"x"<<c.size.h
           <<" orientation="<<frame.exif<<" native="<<frame.size.w<<"x"<<frame.size.h
           <<" color="<<frame.color<<" decode_ms="<<elapsed<<"\nsha256="<<digest(c.jpeg)<<"\n";
        result.source=std::make_shared<Source>(std::move(c.jpeg),c.flip,color);
        result.frame=std::move(frame);
        return;
    }
    throw std::runtime_error("No embedded JPEG available");
}
}
Result load(const std::filesystem::path& path,const std::wstring& profile,std::stop_token stop,size_t cacheBudget) {
    Result result;
    auto start=Clock::now();
    std::ostringstream log;
    log<<std::fixed<<std::setprecision(3);
    try { extract(result,path,profile,log,stop,cacheBudget); }
    catch (const std::exception& e) { result.error=e.what(); log<<"error="<<e.what()<<"\n"; }
    log<<"total_ms="<<ms(start)<<"\n";
    result.log=log.str();
    return result;
}
}
