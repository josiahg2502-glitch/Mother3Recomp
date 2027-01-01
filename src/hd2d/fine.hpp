#pragma once
// A native picture drawn k times as large, in its own hard pixels.
#include "rom.hpp"

struct Fine {
    Image art;
    void update(const Image& a){art=a;}
    Color at(int x,int y,int k)const{return art.pixel[size_t(y/k)*art.w+x/k];}
};
