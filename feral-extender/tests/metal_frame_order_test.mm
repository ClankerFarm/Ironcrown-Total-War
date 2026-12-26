// Replays Feral's frame shape (command buffers enqueued in order by the game thread, but encoded on
// N encoder threads) through graphics_metal.mm and checks every finished frame. The game runs with
// one encoder thread (Gfx_SingleMetalEncoderThread); "all" also shows the stock two for comparison.
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <thread>
#include <vector>
#include "blood_pools.h"
#include "hooks_modules.h"
#include "qol_features.h"

static mfmtw::qol::Config g_test_cfg;
namespace mfmtw::qol { const Config& GetConfig() { return g_test_cfg; } }

namespace {
constexpr int kW = 1280, kH = 800, kFrames = 200;
struct Worker {
  std::deque<std::function<void()>> q; std::mutex m; std::condition_variable cv; bool stop=false; std::thread t;
  Worker(): t([this]{ for(;;){ std::function<void()> f; { std::unique_lock<std::mutex> l(m); cv.wait(l,[&]{return stop||!q.empty();}); if(q.empty()) return; f=std::move(q.front()); q.pop_front(); } @autoreleasepool { f(); } } }) {}
  ~Worker(){ { std::lock_guard<std::mutex> l(m); stop=true; } cv.notify_all(); t.join(); }
  void push(std::function<void()> f){ { std::lock_guard<std::mutex> l(m); q.push_back(std::move(f)); } cv.notify_all(); }
};
void Camera(float ex, float now) {
  // Straight down from 10 m; row-major LookAtLH with right=+X, up=+Z, fwd=-Y.
  float v[16] = {1,0,0,0, 0,0,-1,0, 0,1,0,0, -ex,0,10,1};
  const float n=1, f=2000, q=f/(f-n), asp=float(kW)/kH;
  float p[16] = {1/asp,0,0,0, 0,1,0,0, 0,0,q,1, 0,0,-n*q,0};
  float vp[4] = {0,0,1,1};
  mfmtw::blood::RecordCameraSlice(v,p,vp,0,1,n,f,now);
}
int PixelX(float ex, float wx) { return int(((wx-ex)/10.0f*kH/kW*0.5f+0.5f)*kW); }
enum Path { kBlit=0, kResolveDirect=1, kOverlaySplit=2, kMixed=3 };
struct Shot { id<MTLBuffer> buf; float ex; };
void Run(id<MTLDevice> dev, int threads, Path path, bool mid_copy, int* bad_out) {
  @autoreleasepool {
  id<MTLCommandQueue> queue=[dev newCommandQueue];
  CAMetalLayer* layer=[CAMetalLayer layer]; layer.device=dev; layer.pixelFormat=MTLPixelFormatBGRA8Unorm; layer.framebufferOnly=NO; layer.drawableSize=CGSizeMake(kW,kH); layer.maximumDrawableCount=3;
  auto tex=[&](MTLPixelFormat pf,int samples){ MTLTextureDescriptor*d=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:pf width:kW height:kH mipmapped:NO]; if(samples>1){d.textureType=MTLTextureType2DMultisample; d.sampleCount=samples;} d.storageMode=MTLStorageModePrivate; d.usage=MTLTextureUsageRenderTarget|MTLTextureUsageShaderRead; return [dev newTextureWithDescriptor:d]; };
  id<MTLTexture> color=tex(MTLPixelFormatBGRA8Unorm,4), depth=tex(MTLPixelFormatDepth32Float_Stencil8,4), inter=tex(MTLPixelFormatBGRA8Unorm,1), copy=tex(MTLPixelFormatBGRA8Unorm,1);
  std::vector<std::unique_ptr<Worker>> w; for(int i=0;i<threads;++i) w.push_back(std::make_unique<Worker>());
  size_t rr=0; dispatch_semaphore_t inflight=dispatch_semaphore_create(3);
  std::vector<Shot> shots; std::mt19937 rng(7);
  for(int i=0;i<kFrames;++i) @autoreleasepool {
    dispatch_semaphore_wait(inflight,DISPATCH_TIME_FOREVER);
    const float ex=(i&1)?-5.0f:5.0f;
    Camera(ex,mfmtw::blood::MonotonicSeconds());
    auto job=[&](std::function<void(id<MTLCommandBuffer>)> enc){ id<MTLCommandBuffer> cb=[queue commandBuffer]; [cb enqueue]; int us=int(rng()%2500); w[rr++%w.size()]->push([cb,enc,us]{ usleep(us); enc(cb); [cb commit]; }); };
    job([=](id<MTLCommandBuffer> cb){
      MTLRenderPassDescriptor*r=[MTLRenderPassDescriptor renderPassDescriptor];
      r.colorAttachments[0].texture=color; r.colorAttachments[0].loadAction=MTLLoadActionClear; r.colorAttachments[0].clearColor=MTLClearColorMake(.5,.5,.5,1); r.colorAttachments[0].storeAction=MTLStoreActionStore;
      r.depthAttachment.texture=depth; r.depthAttachment.loadAction=MTLLoadActionClear; r.depthAttachment.clearDepth=2000.0/1999.0*(1-1/10.0); r.depthAttachment.storeAction=MTLStoreActionStore;
      r.stencilAttachment.texture=depth;
      [[cb renderCommandEncoderWithDescriptor:r] endEncoding];
      if(mid_copy){ MTLRenderPassDescriptor*c=[MTLRenderPassDescriptor renderPassDescriptor]; c.colorAttachments[0].texture=color; c.colorAttachments[0].resolveTexture=copy; c.colorAttachments[0].loadAction=MTLLoadActionLoad; c.colorAttachments[0].storeAction=MTLStoreActionStoreAndMultisampleResolve; [[cb renderCommandEncoderWithDescriptor:c] endEncoding]; }
      r.colorAttachments[0].loadAction=MTLLoadActionLoad; r.depthAttachment.loadAction=MTLLoadActionLoad; r.stencilAttachment.loadAction=MTLLoadActionLoad;
      [[cb renderCommandEncoderWithDescriptor:r] endEncoding];
    });
    mfmtw::feral::QueueBloodForFrame();
    id<CAMetalDrawable> dr=[layer nextDrawable]; if(!dr){ std::printf("no drawable\n"); std::exit(3);} id<MTLTexture> dt=dr.texture;
    const Path p=path==kMixed?Path(rng()%3):path;
    job([=](id<MTLCommandBuffer> cb){
      MTLRenderPassDescriptor*u=[MTLRenderPassDescriptor renderPassDescriptor]; u.colorAttachments[0].texture=color; u.colorAttachments[0].loadAction=MTLLoadActionLoad; u.colorAttachments[0].storeAction=MTLStoreActionStore;
      [[cb renderCommandEncoderWithDescriptor:u] endEncoding];
      u.colorAttachments[0].resolveTexture=(p==kResolveDirect)?dt:inter; u.colorAttachments[0].storeAction=MTLStoreActionMultisampleResolve;
      [[cb renderCommandEncoderWithDescriptor:u] endEncoding];
      if(p!=kResolveDirect){ id<MTLBlitCommandEncoder> b=[cb blitCommandEncoder]; [b copyFromTexture:inter toTexture:dt]; [b endEncoding]; }
    });
    if(p==kOverlaySplit) job([=](id<MTLCommandBuffer> cb){ MTLRenderPassDescriptor*o=[MTLRenderPassDescriptor renderPassDescriptor]; o.colorAttachments[0].texture=dt; o.colorAttachments[0].loadAction=MTLLoadActionLoad; o.colorAttachments[0].storeAction=MTLStoreActionStore; [[cb renderCommandEncoderWithDescriptor:o] endEncoding]; });
    id<MTLBuffer> rb=[dev newBufferWithLength:kW*4 options:MTLResourceStorageModeShared]; shots.push_back({rb,ex});
    job([=](id<MTLCommandBuffer> cb){ id<MTLBlitCommandEncoder> b=[cb blitCommandEncoder]; [b copyFromTexture:dt sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0,kH/2,0) sourceSize:MTLSizeMake(kW,1,1) toBuffer:rb destinationOffset:0 destinationBytesPerRow:kW*4 destinationBytesPerImage:kW*4]; [b endEncoding];
      [cb addCompletedHandler:^(id<MTLCommandBuffer>){ (void)dr; dispatch_semaphore_signal(inflight); }]; });
  }
  for(int i=0;i<3;++i) dispatch_semaphore_wait(inflight,DISPATCH_TIME_FOREVER);
  for(int i=0;i<3;++i) dispatch_semaphore_signal(inflight);
  w.clear();
  int none=0,wrong=0,twice=0; std::map<int,int> bg, core;
  auto isblood=[](const uint8_t*p){ return p[2]>p[1]+12 && p[1]<110; };
  for(auto&s:shots){ const uint8_t*px=(const uint8_t*)s.buf.contents; const uint8_t*c=px+4*PixelX(s.ex,0), *o=px+4*PixelX(-s.ex,0); bool a=isblood(c),b=isblood(o); if(!a&&!b)none++; if(b)wrong++; bg[px[4*4+1]]++; if(a)core[c[1]]++; }
  int bgmax=0,coremax=0,coren=0; for(auto&k:bg)bgmax=std::max(bgmax,k.second); for(auto&k:core){coremax=std::max(coremax,k.second);coren+=k.second;} (void)twice;
  const char* names[]={"blit","resolve-direct","overlay-split","mixed"};
  std::printf("threads=%d path=%-14s midcopy=%d frames=%zu | blood missing=%d misplaced=%d uneven=%d | picture brightness differs=%d levels={",threads,names[path],mid_copy,shots.size(),none,wrong,coren-coremax,int(shots.size())-bgmax);
  for(auto&k:bg) std::printf("%d:%d ",k.first,k.second); std::printf("}\n"); std::fflush(stdout);
  *bad_out += none+wrong+(int(shots.size())-bgmax);
  }
}
}
int main(int argc,char**argv){ @autoreleasepool {
  id<MTLDevice> dev=MTLCreateSystemDefaultDevice(); if(!dev){ std::printf("SKIP: no Metal device\n"); return 0; }
  g_test_cfg.enhanced_graphics=true; g_test_cfg.blood_pools=true;
  mfmtw::feral::InstallMetalGraphicsHooks();
  const float t=mfmtw::blood::MonotonicSeconds();
  for(int i=0;i<60;++i) mfmtw::blood::RecordSoldierDeath(0,0,0,false,t-200.0f);
  int bad=0; const bool all=argc>1&&std::string(argv[1])=="all";
  for(int th: all?std::vector<int>{1,2}:std::vector<int>{1}) for(Path p:{kBlit,kResolveDirect,kOverlaySplit,kMixed}) Run(dev,th,p,p==kMixed,&bad);
  std::printf("bad=%d\n",bad); return all?0:(bad?1:0);
} }
