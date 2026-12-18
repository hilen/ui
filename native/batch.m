#import <simd/simd.h>
#import <Metal/Metal.h>
#import <CoreGraphics/CoreGraphics.h>
#include "hilen_ui.h"

__asm__(".linker_option \"-framework\", \"Metal\"");

typedef struct {
    simd_float4 color, border, radii;
    simd_float2 position, size;
    float width, depth, scale, padding;
} RectInstance;
_Static_assert(sizeof(RectInstance)==80,"rectangle instance layout");

typedef struct {
    size_t count;
    RectInstance rects[];
} Batch;

int32_t hl_batch_capacity(void) {
    size_t n=16384/sizeof(RectInstance);
    while((n*sizeof(RectInstance))%256) n--;
    return (int32_t)n;
}

bool hl_batch_supports(int32_t count) {
    @autoreleasepool {
        return count>0 && [MTLCreateSystemDefaultDevice() supportsTextureSampleCount:count];
    }
}

HlBatch hl_batch_new(int64_t count) {
    if(count<0 || count>INT32_MAX) return NULL;
    Batch *batch=calloc(1,sizeof(Batch)+count*sizeof(RectInstance));
    if(batch) batch->count=count;
    return batch;
}

void hl_batch_rect(HlBatch handle,int64_t index,double x,double y,double w,double h,double r,double g,double b) {
    Batch *batch=handle;
    if((size_t)index>=batch->count) return;
    batch->rects[index]=(RectInstance){.position={x,y},.size={w,h},.color={r,g,b,1},.border={0,0,0,1},.depth=.1f,.scale=1};
}

static NSString *const shader =
@"#include <metal_stdlib>\n"
"using namespace metal;\n"
"struct Rect { float4 color,border,radii; float2 position,size; float width,depth,scale,padding; };"
"struct Out { float4 position [[position]]; float4 tint; };"
"vertex Out rectangles(uint id [[vertex_id]], uint i [[instance_id]], constant Rect *items [[buffer(0)]], constant float2 &size [[buffer(1)]]) {"
" float2 corners[]={float2(0,0),float2(1,0),float2(0,1),float2(1,1)};"
" Rect r=items[i]; float2 p=(r.position+corners[id]*r.size)*r.scale;"
" return {float4(p/size*float2(2,-2)+float2(-1,1),r.depth,1),r.color}; }"
"vertex Out triangles(uint id [[vertex_id]], constant float2 *points [[buffer(0)]], constant float2 &size [[buffer(1)]], constant float4 &tint [[buffer(2)]]) {"
" return {float4(points[id]/size*float2(2,-2)+float2(-1,1),0,1),tint}; }"
"vertex Out background(uint id [[vertex_id]]) {"
" float2 corners[]={float2(-1,-1),float2(3,-1),float2(-1,3)};"
" return {float4(corners[id],0,1),float4(1)}; }"
"fragment float4 copy_frame(Out in [[stage_in]], texture2d<float,access::read> src [[texture(0)]]) { return src.read(uint2(in.position.xy)); }"
"fragment float4 fill(Out in [[stage_in]]) { return in.tint; }";

static id<MTLRenderPipelineState> pipeline(id<MTLDevice> device,id<MTLLibrary> lib,NSString *vertex,NSString *fragment,int count) {
    MTLRenderPipelineDescriptor *desc=[MTLRenderPipelineDescriptor new];
    desc.vertexFunction=[lib newFunctionWithName:vertex];
    desc.fragmentFunction=[lib newFunctionWithName:fragment];
    desc.rasterSampleCount=count;
    desc.colorAttachments[0].pixelFormat=MTLPixelFormatBGRA8Unorm;
    return [device newRenderPipelineStateWithDescriptor:desc error:nil];
}

static bool draw(Batch *batch, CGContextRef ctx,int count,simd_float2 *points,simd_float4 tint,bool triangle) {
    id<MTLDevice> device=MTLCreateSystemDefaultDevice();
    if(![device supportsTextureSampleCount:count]) return false;
    id<MTLLibrary> lib=[device newLibraryWithSource:shader options:nil error:nil];
    if(!lib) return false;
    id<MTLRenderPipelineState> background=pipeline(device,lib,@"background",@"copy_frame",count);
    id<MTLRenderPipelineState> rects=pipeline(device,lib,@"rectangles",@"fill",count);
    id<MTLRenderPipelineState> path=pipeline(device,lib,@"triangles",@"fill",count);
    if(!background || !rects || !path) return false;
    size_t w=CGBitmapContextGetWidth(ctx), h=CGBitmapContextGetHeight(ctx), stride=CGBitmapContextGetBytesPerRow(ctx);
    simd_float2 size={w,h};
    MTLRegion region=MTLRegionMake2D(0,0,w,h);
    MTLTextureDescriptor *d=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:w height:h mipmapped:NO];
    d.storageMode=MTLStorageModeShared;
    d.usage=MTLTextureUsageShaderRead;
    id<MTLTexture> src=[device newTextureWithDescriptor:d];
    d.usage=MTLTextureUsageRenderTarget;
    id<MTLTexture> out=[device newTextureWithDescriptor:d];
    if(!src || !out) return false;
    [src replaceRegion:region mipmapLevel:0 withBytes:CGBitmapContextGetData(ctx) bytesPerRow:stride];
    MTLRenderPassDescriptor *pass=[MTLRenderPassDescriptor renderPassDescriptor];
    MTLRenderPassColorAttachmentDescriptor *color=pass.colorAttachments[0];
    color.loadAction=MTLLoadActionDontCare;
    color.texture=out;
    color.storeAction=MTLStoreActionStore;
    if(count>1) {
        d.textureType=MTLTextureType2DMultisample;
        d.storageMode=MTLStorageModePrivate;
        d.sampleCount=count;
        color.texture=[device newTextureWithDescriptor:d];
        if(!color.texture) return false;
        color.resolveTexture=out;
        color.storeAction=MTLStoreActionMultisampleResolve;
    }
    NSUInteger capacity=hl_batch_capacity();
    id<MTLBuffer> data=nil;
    if(batch->count) {
        data=[device newBufferWithBytes:batch->rects length:batch->count*sizeof(RectInstance) options:MTLResourceStorageModeShared];
        if(!data) return false;
    }
    id<MTLCommandQueue> queue=[device newCommandQueue];
    id<MTLCommandBuffer> command=[queue commandBuffer];
    id<MTLRenderCommandEncoder> encoder=[command renderCommandEncoderWithDescriptor:pass];
    if(!encoder) return false;
    [encoder setRenderPipelineState:background];
    [encoder setFragmentTexture:src atIndex:0];
    [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [encoder setVertexBytes:&size length:sizeof size atIndex:1];
    [encoder setRenderPipelineState:rects];
    for(NSUInteger i=0;i<batch->count;i+=capacity) {
        [encoder setVertexBuffer:data offset:i*sizeof(RectInstance) atIndex:0];
        [encoder drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4 instanceCount:MIN(capacity,batch->count-i)];
    }
    if(triangle) {
        [encoder setRenderPipelineState:path];
        [encoder setVertexBytes:points length:3*sizeof(*points) atIndex:0];
        [encoder setVertexBytes:&tint length:sizeof tint atIndex:2];
        [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    }
    [encoder endEncoding];
    [command commit];
    [command waitUntilCompleted];
    if(command.status!=MTLCommandBufferStatusCompleted) return false;
    [out getBytes:CGBitmapContextGetData(ctx) bytesPerRow:stride fromRegion:region mipmapLevel:0];
    return true;
}

bool hl_batch_finish(HlBatch handle,HlCanvas ctx,int32_t count,bool triangle,double ax,double ay,double bx,double by,double cx,double cy,double r,double g,double b) {
    @autoreleasepool {
        simd_float2 points[]={{ax,ay},{bx,by},{cx,cy}};
        bool ok=draw(handle,ctx,count,points,(simd_float4){r,g,b,1},triangle);
        free(handle);
        return ok;
    }
}

bool hl_canvas_near(HlCanvas a,HlCanvas b,int32_t tolerance) {
    size_t w=CGBitmapContextGetWidth(a),h=CGBitmapContextGetHeight(a);
    if(w!=CGBitmapContextGetWidth(b) || h!=CGBitmapContextGetHeight(b)) return false;
    const uint8_t *left=CGBitmapContextGetData(a),*right=CGBitmapContextGetData(b);
    for(size_t y=0;y<h;y++) {
        for(size_t x=0;x<w*4;x++) if(abs(left[x]-right[x])>tolerance) return false;
        left+=CGBitmapContextGetBytesPerRow(a);
        right+=CGBitmapContextGetBytesPerRow(b);
    }
    return true;
}
