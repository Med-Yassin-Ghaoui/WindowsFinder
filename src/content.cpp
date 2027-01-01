#include "content.h"
#include "raw_formats.h"
#include "player.h"
#include <windows.h>
#include <fstream>
#include <cwctype>
#include <stdexcept>

namespace preview {
namespace {
std::wstring extension(const std::filesystem::path& path) {
    auto ext=path.extension().wstring();
    std::transform(ext.begin(),ext.end(),ext.begin(),[](wchar_t c){return wchar_t(std::towlower(c));});
    return ext;
}
camera::Bytes bytes(const std::filesystem::path& path,uint64_t count) {
    std::ifstream in(path,std::ios::binary);
    camera::Bytes data(static_cast<size_t>(count));
    if (!in || (count && !in.read(reinterpret_cast<char*>(data.data()),std::streamsize(count))))
        throw std::runtime_error("Unable to read file");
    return data;
}
std::wstring readText(camera::Bytes& b,bool truncated,std::string& encoding) {
    if (b.empty()) { encoding="empty"; return {}; }
    bool le=b.size()>=2 && b[0]==0xff && b[1]==0xfe;
    bool be=b.size()>=2 && b[0]==0xfe && b[1]==0xff;
    bool bom=le || be;
    if (!bom && b.size()>=8) {
        size_t n=std::min<size_t>(512,b.size()/2),even=0,odd=0;
        for (size_t i=0;i<n;++i) { even+=!b[2*i]; odd+=!b[2*i+1]; }
        le=odd>n/2 && !even;
        be=even>n/2 && !odd;
    }
    if (le || be) {
        encoding=le?"UTF-16 LE":"UTF-16 BE";
        std::wstring out;
        for (size_t i=bom?2:0;i+1<b.size();i+=2)
            out+=wchar_t(le?b[i]+256*b[i+1]:b[i+1]+256*b[i]);
        if (!out.empty() && out.back()>=0xd800 && out.back()<0xdc00) out.pop_back();
        return out;
    }
    if (std::find(b.begin(),b.end(),0)!=b.end()) throw std::runtime_error("This looks like a binary file");
    size_t skip=b.size()>=3 && b[0]==0xef && b[1]==0xbb && b[2]==0xbf ? 3:0;
    auto src=reinterpret_cast<const char*>(b.data()+skip);
    int length=int(b.size()-skip);
    encoding="UTF-8";
    if (!length) return {};
    UINT code=CP_UTF8;
    int chars=0;
    for (int cut=0;cut<=(truncated?3:0) && cut<length;++cut) {
        chars=MultiByteToWideChar(code,MB_ERR_INVALID_CHARS,src,length-cut,nullptr,0);
        if (chars) { length-=cut; break; }
    }
    if (!chars) {
        encoding="Windows-1252";
        code=1252;
        chars=MultiByteToWideChar(code,0,src,length,nullptr,0);
    }
    std::wstring out(chars,L' ');
    MultiByteToWideChar(code,0,src,length,out.data(),chars);
    return out;
}
}
Kind classify(const std::filesystem::path& path) {
    auto ext=extension(path);
    if (camera::isRaw(path)) return Kind::raw;
    if (ext==L".pdf") return Kind::pdf;
    auto in=[&](std::wstring_view list) {
        return ext.size()>1 && list.find(L" "+ext+L" ")!=std::wstring_view::npos;
    };
    if (in(L" .jpg .jpeg .jpe .jfif .png .bmp .tif .tiff .gif .webp .heic .heif ")) return Kind::image;
    if (in(L" .mp4 .m4v .mov .avi .wmv .mkv .webm .mts .m2ts .mpg .mpeg ")) return Kind::video;
    if (in(L" .mp3 .wav .aac .m4a .flac .wma .ogg ")) return Kind::audio;
    if (in(L" .txt .text .html .htm .xhtml .md .markdown .log .csv .tsv .ini .cfg .conf .json .xml .svg .css .js .jsx .ts .tsx .yaml .yml .toml .py .c .h .cpp .hpp .cs .java .sql .sh .ps1 .bat .cmd .rs .go .php .vue .srt .vtt .tex .rb .scss .mjs .cjs .ipynb ") ||
        path.filename()==L".gitignore" || path.filename()==L"README" || path.filename()==L"LICENSE") return Kind::text;
    return Kind::details;
}
camera::Result read(const std::filesystem::path& path,const std::wstring& profile,
                    std::stop_token stop,Details& info,size_t rawCacheBudget) {
    camera::Result r;
    try {
        WIN32_FILE_ATTRIBUTE_DATA attrs{};
        if (!GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&attrs))
            throw std::runtime_error("File unavailable");
        if (attrs.dwFileAttributes & (FILE_ATTRIBUTE_OFFLINE|FILE_ATTRIBUTE_REPARSE_POINT|
            FILE_ATTRIBUTE_RECALL_ON_OPEN|FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS))
            throw std::runtime_error("Choose a local file");
        r.fileSize=(uint64_t(attrs.nFileSizeHigh)<<32)|attrs.nFileSizeLow;
        const bool folder=attrs.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY;
        info.kind=folder?Kind::details:classify(path);
        auto ext=extension(path);
        info.description=folder?L"Folder":(ext.empty()?L"File":ext.substr(1))+L"   ·   "+
            std::to_wstring(r.fileSize)+L" bytes";
        FILETIME local{};
        SYSTEMTIME time{};
        wchar_t date[96]{};
        if (FileTimeToLocalFileTime(&attrs.ftLastWriteTime,&local) && FileTimeToSystemTime(&local,&time)
            && GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,DATE_SHORTDATE,&time,nullptr,date,96,nullptr))
            info.description+=std::wstring(L"   ·   ")+date;
        if (stop.stop_requested()) return {};
        if (info.kind==Kind::raw) return camera::load(path,profile,stop,rawCacheBudget);
        if (info.kind==Kind::image) {
            if (!r.fileSize || r.fileSize>256ull*1024*1024) throw std::runtime_error("Empty or oversized image");
            auto data=bytes(path,r.fileSize);
            if (stop.stop_requested()) return {};
            r.frame=camera::still(data,ext,profile);
            r.log="Image   "+std::to_string(r.frame.size.w)+" x "+std::to_string(r.frame.size.h)+
                  "\n"+r.frame.color+"\nFirst frame";
        } else if (info.kind==Kind::pdf) {
            if (!r.fileSize || r.fileSize>512ull*1024*1024) throw std::runtime_error("Empty or oversized PDF");
            auto pdf=page(path,info,stop);
            pdf.fileSize=r.fileSize;
            return pdf;
        } else if (info.kind==Kind::text) {
            constexpr uint64_t limit=256*1024;
            auto data=bytes(path,std::min(r.fileSize,limit));
            std::string encoding;
            info.truncated=r.fileSize>limit;
            info.text=readText(data,info.truncated,encoding);
            r.log="Plain text   "+encoding;
        } else if (info.media()) {
            r.log=info.kind==Kind::audio?"Audio":"Video";
            info.player=std::make_shared<Player>();
            info.player->open(path,info.kind==Kind::audio);
        }
        r.log+="\n"+std::to_string(r.fileSize)+" bytes";
    } catch (const std::exception& e) { info.player.reset(); r.error=e.what(); }
    return r;
}
}
