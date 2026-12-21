#include "hilen_ui.h"
#ifdef __linux__
#include "linux_simd.h"
#else
#include <simd/simd.h>
#endif
#include <math.h>
#include <stdlib.h>

typedef simd_float3 V;
typedef simd_float2 P;
typedef struct { P point; float inv; V world, normal, tint; } Vertex;
typedef struct { float inv; uint32_t color; } Sample;
typedef struct {
    int w,h;
    V eye,right,up,forward;
    Sample *samples;
    size_t count;
    Vertex *vertices;
} Scene;

static V unit(V v) { return simd_normalize(v); }

static Vertex project(Scene *s,V p) {
    V delta=p-s->eye;
    float depth=simd_dot(delta,s->forward);
    float inv=depth>0.1f ? 1/depth : 0;
    P offset={simd_dot(delta,s->right),-simd_dot(delta,s->up)};
    return (Vertex){(P){s->w*.5f,s->h*.5f}+offset*(s->h*.8660254f*inv),inv,p};
}

HlSurfaceScene hl_surface_scene(int32_t w,int32_t h,float x,float y,float z,int64_t count,bool dark) {
    if(w<1 || h<1 || w>8192 || h>8192 || count<0 || count>INT32_MAX) return NULL;
    Scene *s=calloc(1,sizeof *s);
    if(!s) return NULL;
    s->w=w; s->h=h; s->count=count;
    s->samples=calloc((size_t)w*h*4,sizeof(Sample));
    s->vertices=calloc(count,sizeof(Vertex));
    if(!s->samples || (count && !s->vertices)) {
        free(s->samples); free(s->vertices); free(s); return NULL;
    }
    s->eye=(V){x,y,z};
    s->forward=unit(-s->eye);
    s->right=unit(simd_cross(s->forward,(V){0,1,0}));
    s->up=simd_cross(s->right,s->forward);
    for(int i=0;i<w*h*4;i++) s->samples[i].color=dark?0x14171f:0xf4f5f7;
    return s;
}

void hl_surface_vertex(HlSurfaceScene handle,int64_t i,float x,float y,float z,float nx,float ny,float nz,float r,float g,float b) {
    Scene *s=handle;
    if((size_t)i>=s->count) return;
    Vertex v=project(s,(V){x,y,z});
    v.normal=(V){nx,ny,nz};
    v.tint=(V){r,g,b};
    s->vertices[i]=v;
}

static float linear(float c) { return c<=.04045f?c/12.92f:powf((c+.055f)/1.055f,2.4f); }
static int encode(float c) { return lroundf(255*(c<=.0031308f?12.92f*c:1.055f*powf(c,1/2.4f)-.055f)); }

static uint32_t shade(V tint,V n,V eye) {
    V light=unit((V){.4,1,.6});
    V base={linear(tint.x),linear(tint.y),linear(tint.z)};
    V rgb=linear(137.f/255)*(base+.04f);
    float nl=simd_dot(n,light);
    if(nl>0) {
        V halfway=unit(light+eye);
        float nh=fmaxf(0,simd_dot(n,halfway)), nv=fmaxf(.0001f,simd_dot(n,eye));
        float k=.64f/(1-nh*nh*(1-.64f*.64f));
        float visibility=.5f/(.36f*2*nl*nv+.64f*(nl+nv));
        float fresnel=.04f+.96f*powf(1-simd_dot(light,halfway),5);
        rgb+=.75f*nl*(base+k*k*visibility*fresnel);
    }
    float peak=simd_reduce_max(rgb);
    if(peak>=.76f) {
        float mapped=1-.24f*.24f/(peak-.52f);
        rgb=mapped+(rgb*(mapped/peak)-mapped)/(1+.15f*(peak-mapped));
    }
    return encode(rgb.x)<<16 | encode(rgb.y)<<8 | encode(rgb.z);
}

static const P offsets[]={{.375,.125},{.875,.375},{.125,.625},{.625,.875}};
static float cross2(P a,P b) { return a.x*b.y-a.y*b.x; }

void hl_surface_triangle(HlSurfaceScene handle,int64_t i,int64_t j,int64_t k) {
    Scene *s=handle;
    if((size_t)i>=s->count || (size_t)j>=s->count || (size_t)k>=s->count) return;
    Vertex a=s->vertices[i],b=s->vertices[j],c=s->vertices[k];
    if(!a.inv || !b.inv || !c.inv) return;
    P u=b.point-a.point,v=c.point-a.point;
    float area=cross2(u,v);
    if(area>=0) return;
    P lo=simd_max((P){0,0},simd_min(a.point,simd_min(b.point,c.point)));
    P hi=simd_min((P){s->w,s->h},simd_max(a.point,simd_max(b.point,c.point)));
    for(int y=lo.y;y<hi.y;y++) for(int x=lo.x;x<hi.x;x++) {
        P p=(P){x,y}-a.point;
        for(int m=0;m<4;m++) {
            P d=p+offsets[m];
            float wb=cross2(d,v)/area,wc=cross2(u,d)/area,wa=1-wb-wc;
            if(wa<0 || wb<0 || wc<0) continue;
            wa*=a.inv; wb*=b.inv; wc*=c.inv;
            float depth=wa+wb+wc;
            Sample *sample=&s->samples[4*(y*s->w+x)+m];
            if(depth<=sample->inv) continue;
            V world=(wa*a.world+wb*b.world+wc*c.world)/depth;
            V n=unit(wa*a.normal+wb*b.normal+wc*c.normal);
            V tint=(wa*a.tint+wb*b.tint+wc*c.tint)/depth;
            *sample=(Sample){depth,shade(tint,n,unit(s->eye-world))};
        }
    }
}

static void line(Scene *s,V start,V end,float width,uint32_t color) {
    Vertex a=project(s,start),b=project(s,end);
    P v=b.point-a.point;
    float length=simd_length(v);
    if(!a.inv || !b.inv || length<.001f) return;
    P lo=simd_max((P){0,0},simd_min(a.point,b.point)-width);
    P hi=simd_min((P){s->w,s->h},simd_max(a.point,b.point)+width);
    float pull=.001f+1.15470054f*(width*.5f+.5f)*2.5f/s->h;
    float cap=width*.5f/length;
    for(int y=lo.y;y<hi.y;y++) for(int x=lo.x;x<hi.x;x++) for(int m=0;m<4;m++) {
        P d=(P){x,y}+offsets[m]-a.point;
        float t=simd_dot(d,v)/(length*length);
        if(t < -cap || t>1+cap || fabsf(cross2(d,v))>length*width*.5f) continue;
        float along=(t+cap)/(1+2*cap);
        float inv=(a.inv+(b.inv-a.inv)*along)/(1-pull);
        Sample *sample=&s->samples[4*(y*s->w+x)+m];
        if(inv>=sample->inv) *sample=(Sample){inv,color};
    }
}

HlImage hl_surface_finish(HlSurfaceScene handle,bool dark) {
    Scene *s=handle;
    uint32_t grid=dark?0x3a4250:0xb8bec8;
    for(int i=-5;i<=5;i++) {
        line(s,(V){i,0,-5},(V){i,0,5},1,grid);
        line(s,(V){-5,0,i},(V){5,0,i},1,grid);
    }
    line(s,(V){0,0,0},(V){6.5,0,0},3,0xe5484d);
    line(s,(V){0,0,0},(V){0,6.5,0},3,0x46a758);
    line(s,(V){0,0,0},(V){0,0,6.5},3,0x3e8ed0);
    uint8_t *rgba=(uint8_t *)s->samples;
    for(int i=0;i<s->w*s->h;i++) {
        int r=0,g=0,b=0;
        for(int m=0;m<4;m++) {
            uint32_t col=s->samples[i*4+m].color;
            r+=col>>16; g+=(col>>8)&255; b+=col&255;
        }
        rgba[i*4]=(r+2)/4; rgba[i*4+1]=(g+2)/4; rgba[i*4+2]=(b+2)/4; rgba[i*4+3]=255;
    }
    HlImage result=hl_image_raw(rgba,(size_t)s->w*s->h*4,s->w,s->h);
    free(s->samples); free(s->vertices); free(s);
    return result;
}
