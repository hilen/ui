#ifndef HILEN_LINUX_SIMD_H
#define HILEN_LINUX_SIMD_H
#include <math.h>

typedef float simd_float3 __attribute__((ext_vector_type(3)));
typedef float simd_float2 __attribute__((ext_vector_type(2)));
static float dot3(simd_float3 a, simd_float3 b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
static float dot2(simd_float2 a, simd_float2 b) { return a.x*b.x + a.y*b.y; }
#define simd_dot(a,b) _Generic((a), simd_float3: dot3, simd_float2: dot2)(a,b)
static simd_float3 simd_normalize(simd_float3 v) { return v / sqrtf(dot3(v,v)); }
static simd_float3 simd_cross(simd_float3 a, simd_float3 b) { return a.yzx*b.zxy - a.zxy*b.yzx; }
static float simd_reduce_max(simd_float3 v) { return fmaxf(v.x, fmaxf(v.y,v.z)); }
static float simd_length(simd_float2 p) { return hypotf(p.x,p.y); }
static simd_float2 simd_min(simd_float2 a, simd_float2 b) { return (simd_float2){fminf(a.x,b.x),fminf(a.y,b.y)}; }
static simd_float2 simd_max(simd_float2 a, simd_float2 b) { return (simd_float2){fmaxf(a.x,b.x),fmaxf(a.y,b.y)}; }
#endif
