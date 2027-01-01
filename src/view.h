#pragma once
#include "camera.h"

struct View {
    double width{},height{},x{},y{},scale=1;
    camera::Size image;
    bool fitting=true, allowEnlargement=false;

    void clamp() {
        auto limit=[](double offset,double available,double extent) {
            if (extent<=available) return std::round((available-extent)/2);
            return std::clamp(offset,available-extent,0.);
        };
        x=limit(x,width,image.w*scale);
        y=limit(y,height,image.h*scale);
        if (scale==1) { x=std::round(x); y=std::round(y); }
    }
    double fitScale() const {
        return std::min({width/image.w,height/image.h,allowEnlargement?16.:1.});
    }
    bool canPan() const {
        return image.w*scale>width+.001 || image.h*scale>height+.001;
    }
    void fit() {
        fitting=true;
        if (!image.area()) return;
        scale=fitScale();
        x=y=0;
        clamp();
    }
    void resize(double w,double h) {
        x+=(w-width)/2; y+=(h-height)/2;
        width=w; height=h;
        if (fitting) fit(); else clamp();
    }
    void zoom(double value,double px,double py) {
        if (!image.area() || scale<=0) return;
        double minimum=std::min(fitScale(),1.)*.1;
        if (std::abs(value-fitScale())<1e-9 && value!=1.) { fit(); return; }
        fitting=false;
        double next=std::clamp(value,minimum,16.);
        x=px-(px-x)*next/scale;
        y=py-(py-y)*next/scale;
        scale=next;
        clamp();
    }
};
