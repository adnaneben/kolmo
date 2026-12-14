/* SPDX-License-Identifier: Apache-2.0
 * Compile the exact gather body for a host oracle check even on a Mac
 * where the Metal device or offline compiler is unavailable. */
#import <Metal/Metal.h>
#include "ksa/ksa.h"
#include "kbwt/kbwt.h"
#include <stdio.h>
#include <string.h>
#include "gather.metal"

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"failed at %d\n",__LINE__); return 1; } } while (0)
enum { N=4097 };
static uint8_t src[N],ref[N],out[N+1];
static uint32_t sa[N];
static int run(int host) {
    id<MTLDevice> device=nil;
    id<MTLComputePipelineState> state=nil;
    id<MTLCommandQueue> queue=nil;
    if (!host) {
        device=MTLCreateSystemDefaultDevice();
        if (!device) { puts("SKIP no Metal device"); return 77; }
        NSError *error=nil;
        NSString *shader=[NSString stringWithContentsOfFile:@"gather.metal"
                                 encoding:NSUTF8StringEncoding error:&error];
        CHECK(shader);
        id<MTLLibrary> lib=[device newLibraryWithSource:shader options:nil error:&error];
        if (!lib) { NSLog(@"%@",error); return 1; }
        id<MTLFunction> fn=[lib newFunctionWithName:@"n59_gather"];
        CHECK(fn);
        state=[device newComputePipelineStateWithFunction:fn error:&error];
        queue=[device newCommandQueue];
        CHECK(state && queue);
    }
    const unsigned sizes[]={1,2,17,255,256,257,4097};
    for (unsigned j=0;j<sizeof sizes/sizeof *sizes;j++)
    for (unsigned family=0;family<4;family++) @autoreleasepool {
        uint32_t n=sizes[j],p,seed=42;
        for (uint32_t i=0;i<n;i++) {
            seed=seed*1664525u+1013904223u;
            src[i]=family==0?0:family==1?i%7:family==2?(i!=0):seed>>24;
        }
        CHECK(!ksa_build(src,n,sa));
        CHECK(!kbwt_forward(src,n,sa,ref,&p));
        uint32_t args[]={n,p};
        memset(out,0x5a,n+1);
        if (host) {
            for (unsigned i=0;i<=n;i++) n59_gather(src,sa,out,args,i);
        } else {
            id<MTLBuffer> x=[device newBufferWithBytes:src length:n options:MTLResourceStorageModeShared];
            id<MTLBuffer> s=[device newBufferWithBytes:sa length:4*n options:MTLResourceStorageModeShared];
            id<MTLBuffer> y=[device newBufferWithBytes:out length:n+1 options:MTLResourceStorageModeShared];
            CHECK(x && s && y);
            id<MTLCommandBuffer> command=[queue commandBuffer];
            id<MTLComputeCommandEncoder> enc=[command computeCommandEncoder];
            CHECK(enc);
            [enc setComputePipelineState:state];
            [enc setBuffer:x offset:0 atIndex:0];
            [enc setBuffer:s offset:0 atIndex:1];
            [enc setBuffer:y offset:0 atIndex:2];
            [enc setBytes:args length:sizeof args atIndex:3];
            NSUInteger width=state.threadExecutionWidth;
            [enc dispatchThreadgroups:MTLSizeMake(n/width+1,1,1)
                threadsPerThreadgroup:MTLSizeMake(width,1,1)];
            [enc endEncoding];
            [command commit];
            [command waitUntilCompleted];
            CHECK(command.status==MTLCommandBufferStatusCompleted);
            memcpy(out,y.contents,n+1);
        }
        CHECK(!memcmp(ref,out,n) && out[n]==0x5a);
    }
    puts(host?"host gather arithmetic: 28 passed":"Metal gather: 28 passed");
    return 0;
}
int main(int argc,char **argv) {
    @autoreleasepool { return run(argc==2 && !strcmp(argv[1],"--host")); }
}
