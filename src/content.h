#pragma once
#include "camera.h"
namespace preview {
enum class Kind { raw,image,pdf,text,video,audio,details };
struct Book;
void releasePdfFactories();
class Player;
struct Details {
    Kind kind=Kind::details;
    std::wstring text,description;
    std::shared_ptr<Book> book;
    std::shared_ptr<Player> player;
    unsigned page{},count{};
    bool truncated=false;
    bool photo() const { return kind==Kind::raw || kind==Kind::image; }
    bool media() const { return kind==Kind::audio || kind==Kind::video; }
};
Kind classify(const std::filesystem::path& path);
camera::Result read(const std::filesystem::path& path,const std::wstring& profile,
                    std::stop_token stop,Details& details,size_t rawCacheBudget=SIZE_MAX);
camera::Result page(const std::filesystem::path& path,Details& info,std::stop_token stop);
}
