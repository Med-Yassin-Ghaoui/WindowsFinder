#include "content.h"
#include <windows.h>
#include <objbase.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Data.Pdf.h>
#include <winrt/Windows.UI.h>

namespace preview {
using namespace winrt::Windows::Data::Pdf;
using namespace winrt::Windows::Storage;
using namespace winrt::Windows::Storage::Streams;
struct Book { PdfDocument document{nullptr}; };
void releasePdfFactories() {
    winrt::clear_factory_cache();
    CoFreeUnusedLibrariesEx(0,0);
}

camera::Result page(const std::filesystem::path& path,Details& info,std::stop_token stop) {
    camera::Result r;
    try {
        if (!info.book) {
            auto file=StorageFile::GetFileFromPathAsync(std::filesystem::absolute(path).wstring()).get();
            auto document=PdfDocument::LoadFromFileAsync(file).get();
            info.count=document.PageCount();
            info.book=std::make_shared<Book>(Book{document});
        }
        if (!info.count || info.page>=info.count) throw std::runtime_error("No page available");
        if (stop.stop_requested()) return {};
        auto sheet=info.book->document.GetPage(info.page);
        auto s=sheet.Size();
        if (!(s.Width>0 && s.Height>0 && std::isfinite(s.Width) && std::isfinite(s.Height)))
            throw std::runtime_error("Invalid PDF dimensions");
        // Only render the requested page, with enough detail for typical high-DPI displays.
        float scale=std::min(3.f,3200.f/std::max(s.Width,s.Height));
        PdfPageRenderOptions options;
        options.DestinationWidth(std::max(1u,unsigned(std::round(s.Width*scale))));
        options.DestinationHeight(std::max(1u,unsigned(std::round(s.Height*scale))));
        options.BackgroundColor({255,255,255,255});
        InMemoryRandomAccessStream stream;
        sheet.RenderToStreamAsync(stream,options).get();
        sheet.Close();
        if (stop.stop_requested()) return {};
        if (!stream.Size() || stream.Size()>64*1024*1024) throw std::runtime_error("Oversized PDF page");
        DataReader reader(stream.GetInputStreamAt(0));
        uint32_t size=uint32_t(stream.Size());
        if (reader.LoadAsync(size).get()!=size) throw std::runtime_error("Incomplete PDF page");
        camera::Bytes png(size);
        reader.ReadBytes(png);
        r.frame=camera::still(png,L".png",L"");
        r.log="PDF   "+std::to_string(info.page+1)+" / "+std::to_string(info.count);
    } catch (const winrt::hresult_error& e) {
        r.error=e.code()==HRESULT_FROM_WIN32(ERROR_WRONG_PASSWORD) ||
                e.code()==HRESULT_FROM_WIN32(ERROR_INVALID_PASSWORD) ? "Password-protected PDF" :
                "Unable to read PDF. It may be locked or damaged.";
    } catch (const std::exception& e) { r.error=e.what(); }
    return r;
}
}
