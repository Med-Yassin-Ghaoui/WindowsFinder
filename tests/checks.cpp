#include "view.h"
#include <iostream>
#define CHECK(e) if (!(e)) { std::cerr<<#e<<" failed\n"; return 1; }
int main() {
    using namespace camera;
    CHECK(validRange(1,64,65))
    CHECK(!validRange(-1,64,65))
    CHECK(!validRange(2,64,65))
    CHECK(!validRange(1,UINT64_MAX,100))
    CHECK(!validRange(1,33*1024*1024,40000000))
    CHECK(!(Size{16384,16384}.allowed()))
    CHECK(orientation(0,5,{1616,1080})==8)
    CHECK(orientation(0,5,{1080,1616})==1)
    CHECK(orientation(1,5,{1616,1080})==1)
    View v;
    v.image={1616,1080};
    v.resize(1200,540);
    CHECK(v.scale==.5 && v.x==196 && v.y==0)
    v.zoom(1,600,270);
    CHECK(v.scale==1 && v.x==-208 && v.y==-270)
    v.resize(1001,701);
    CHECK(v.scale==1 && std::round(v.x)==v.x && std::round(v.y)==v.y)
    double before=(400-v.x)/v.scale;
    v.zoom(2,400,300);
    CHECK((400-v.x)/v.scale==before)
    v.x=20000; v.y=-20000; v.clamp();
    CHECK(v.x==0 && v.y==v.height-v.scale*v.image.h)
    v.fit();
    CHECK(v.fitting && v.scale<=1 && v.scale*v.image.h<=701)
    double fit=v.scale;
    v.zoom(0,35,53);
    CHECK(!v.canPan() && v.scale==fit*.1 && v.x>0 && v.y>0)
    CHECK(std::abs(v.x*2+v.image.w*v.scale-v.width)<=1)
    CHECK(std::abs(v.y*2+v.image.h*v.scale-v.height)<=1)
    v.zoom(32,300,200);
    CHECK(v.canPan() && v.scale==16)
}
