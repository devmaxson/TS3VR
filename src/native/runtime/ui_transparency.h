#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace ts3vr {
// Eye-space polygon ordering for translucent personal UI. Split intersecting
// planes instead of assigning invisible depth to their rectangular textures.
// UV and colour follow the same split as geometry. Opaque hands retain Z depth.
struct UiBlendVertex { double x=0,y=0,z=0,u=0,v=0; std::array<double,4> color{}; };
struct UiBlendPolygon { std::vector<UiBlendVertex> vertices; unsigned material=0; };
struct UiBlendPlane {
    double x=0,y=0,z=0,d=0;
    double distance(const UiBlendVertex& v) const {return x*v.x+y*v.y+z*v.z+d;}
};
inline UiBlendVertex ui_blend_lerp(const UiBlendVertex& a,const UiBlendVertex& b,double t){
    UiBlendVertex v{a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t,a.u+(b.u-a.u)*t,a.v+(b.v-a.v)*t};
    for(unsigned c=0;c<4;++c)v.color[c]=a.color[c]+(b.color[c]-a.color[c])*t;
    return v;
}
inline bool ui_blend_plane(const UiBlendPolygon& p,UiBlendPlane& plane){
    if(p.vertices.size()<3)return false;const auto& a=p.vertices[0];
    for(size_t i=2;i<p.vertices.size();++i){const auto& b=p.vertices[i-1];const auto& c=p.vertices[i];
        const double x=(b.y-a.y)*(c.z-a.z)-(b.z-a.z)*(c.y-a.y),
            y=(b.z-a.z)*(c.x-a.x)-(b.x-a.x)*(c.z-a.z),z=(b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
        const double n=std::sqrt(x*x+y*y+z*z);if(n<1e-12)continue;
        plane={x/n,y/n,z/n,-(x*a.x+y*a.y+z*a.z)/n};return true;
    }return false;
}
inline void ui_blend_split(const UiBlendPolygon& p,const UiBlendPlane& plane,
        UiBlendPolygon& front,UiBlendPolygon& back){
    front.material=back.material=p.material;auto a=p.vertices.back();double da=plane.distance(a);
    for(const auto& b:p.vertices){const double db=plane.distance(b);
        if((da>1e-7&&db< -1e-7)||(da< -1e-7&&db>1e-7)){
            const auto cross=ui_blend_lerp(a,b,da/(da-db));front.vertices.push_back(cross);back.vertices.push_back(cross);
        }
        if(db>=-1e-7)front.vertices.push_back(b);if(db<=1e-7)back.vertices.push_back(b);
        a=b;da=db;
    }
}
class UiBlendTree {
    struct Node {UiBlendPlane plane;std::vector<UiBlendPolygon> coplanar;int front=-1,back=-1;};
    std::vector<Node> nodes; size_t fragments=0; bool complete=true;
    void insert(int& root,UiBlendPolygon p){
        struct Job {int parent;bool front;UiBlendPolygon polygon;};
        std::vector<Job> jobs;jobs.push_back({-1,false,std::move(p)});
        while(!jobs.empty()&&complete){auto job=std::move(jobs.back());jobs.pop_back();
            while(job.polygon.vertices.size()>=3){
                if(fragments>=16384){complete=false;break;}
                const int node=job.parent<0?root:job.front?nodes[job.parent].front:nodes[job.parent].back;
                if(node<0){UiBlendPlane plane;if(!ui_blend_plane(job.polygon,plane))break;
                    const int added=int(nodes.size());nodes.push_back({plane,{std::move(job.polygon)},-1,-1});++fragments;
                    if(job.parent<0)root=added;else if(job.front)nodes[job.parent].front=added;else nodes[job.parent].back=added;
                    break;
                }
                bool front=false,back=false;const auto plane=nodes[node].plane;
                for(const auto& v:job.polygon.vertices){const double d=plane.distance(v);front|=d>1e-7;back|=d< -1e-7;}
                if(!front&&!back){nodes[node].coplanar.push_back(std::move(job.polygon));++fragments;break;}
                if(front&&back){UiBlendPolygon f,b;ui_blend_split(job.polygon,plane,f,b);
                    jobs.push_back({node,false,std::move(b)});job={node,true,std::move(f)};
                }else{job.parent=node;job.front=front;}
            }
        }
    }

public:
    bool build(const std::vector<UiBlendPolygon>& polygons){nodes.clear();fragments=0;complete=true;int root=-1;
        for(const auto& p:polygons){insert(root,p);if(!complete)break;}return complete;}
    size_t fragment_count()const{return fragments;}
    size_t node_count()const{return nodes.size();}
    template<class Draw>void draw(Draw&& draw)const{
        // Curved windows/rims form long convex chains. Traversal uses an
        // explicit work stack, so geometric complexity never becomes C++
        // call-stack depth or an arbitrary 256-plane rendering cutoff.
        struct Visit {int node;bool emit;};std::vector<Visit> work;
        if(!nodes.empty())work.push_back({0,false});
        while(!work.empty()){const auto v=work.back();work.pop_back();if(v.node<0)continue;
            const auto& n=nodes[v.node];if(v.emit){for(const auto& p:n.coplanar)draw(p);continue;}
            const bool eye_front=n.plane.d>=0;work.push_back({eye_front?n.front:n.back,false});
            work.push_back({v.node,true});work.push_back({eye_front?n.back:n.front,false});
        }
    }

};
}
