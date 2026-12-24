#pragma once
#include "measure.hpp"
#include "spatial.hpp"

namespace sa::prediction {
using spatial::Point;
struct Distances {
    struct Line {Point eye,p;float length;bool valid;};
    Line lines[2048]{};
    float distance(Point eye,Point p) {
        auto& l=lines[spatial::Table::slot({p,0})%std::size(lines)];
        if (opt.distance && l.valid && l.eye==eye && l.p==p) {
            ++measure::distances;return l.length;
        }
        float x=p.x-eye.x,y=p.y-eye.y,z=p.z-eye.z;
        float r=std::sqrt(x*x+y*y+z*z);
        if(opt.distance) l={eye,p,r,true};
        return r;
    }
};
struct Item {Point p;unsigned id;ULONGLONG time;};
struct Grid {
    struct Cell {Item data[8];unsigned cursor;};
    Cell map[512]{};
    Item recent[128]{};
    unsigned cursor{};
    static int tile(float x) {return int(std::floor(x/64));}
    Cell& cell(int x,int y) {return map[(unsigned(x)*733u^unsigned(y)*193u)%std::size(map)];}
    void add(unsigned id,Point p,ULONGLONG time) {
        if(!opt.grid) {recent[cursor++%128]={p,id,time};return;}
        auto& c=cell(tile(p.x),tile(p.y));
        for(auto& v:c.data) if(v.time && v.id==id && v.p==p) {v.time=time;return;}
        c.data[c.cursor++%8]={p,id,time};
    }
    unsigned query(Point target,ULONGLONG t,Item (&items)[200]) {
        unsigned n=0;
        auto fresh=[&](const Item& i){return i.time && i.time<=t && t-i.time<10000;};
        if (!opt.grid) {
            for(auto& i:recent) if(fresh(i)) items[n++]=i;
        } else {
            int x=tile(target.x),y=tile(target.y);
            for(int a=x-2;a<=x+2;++a) for(int b=y-2;b<=y+2;++b)
                for(auto& i:cell(a,b).data)
                    if(fresh(i) && tile(i.p.x)==a && tile(i.p.y)==b) items[n++]=i;
            measure::cells+=25;
        }
        return n;
    }
};
inline Point target(spatial::Motion m) {
    return {m.eye.x+m.velocity.x*1.5f+40*m.forward.x,
            m.eye.y+m.velocity.y*1.5f+40*m.forward.y,m.eye.z+m.velocity.z};
}
inline unsigned lifetime(bool smart,uint64_t available,unsigned hits,unsigned misses) {
    if (!smart) return 3000;
    if (available<(256u<<20) || misses>hits+4) return 12000;
    return hits>misses+8 ? 6000 : 4000;
}
}
