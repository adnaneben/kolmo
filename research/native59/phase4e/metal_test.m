/* SPDX-License-Identifier: Apache-2.0
 * Test-only shared buffers. The CPU scans one byte per tile after completion. */
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>

static id<MTLComputePipelineState> pipeline(id<MTLDevice> dev, id<MTLLibrary> lib, NSString *name) {
    id<MTLFunction> f = [lib newFunctionWithName:name];
    if (!f) return nil;
    NSError *error = nil;
    id<MTLComputePipelineState> p = [dev newComputePipelineStateWithFunction:f error:&error];
    if (!p || p.maxTotalThreadsPerThreadgroup < 256) {
        NSLog(@"Cannot use %@ with 256 lanes, %@", name, error);
        return nil;
    }
    return p;
}

static BOOL execute(id<MTLCommandQueue> queue, id<MTLComputePipelineState> p,
                    id<MTLBuffer> a, id<MTLBuffer> b, uint32_t n) {
    id<MTLCommandBuffer> cmd = [queue commandBuffer];
    id<MTLComputeCommandEncoder> enc = [cmd computeCommandEncoder];
    if (!enc) return NO;
    [enc setComputePipelineState:p];
    [enc setBuffer:a offset:0 atIndex:0];
    [enc setBuffer:b offset:0 atIndex:1];
    [enc setBytes:&n length:sizeof n atIndex:2];
    [enc dispatchThreadgroups:MTLSizeMake((n+255u)/256u, 1, 1)
        threadsPerThreadgroup:MTLSizeMake(256, 1, 1)];
    [enc endEncoding];
    [cmd commit];
    [cmd waitUntilCompleted];
    if (cmd.status == MTLCommandBufferStatusCompleted) return YES;
    NSLog(@"Command failed, %@", cmd.error);
    return NO;
}

int main(void) {
    @autoreleasepool {
        puts("device,n,tiles,delta,restore");
        id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
        if (!dev) {
            puts("none,0,0,unavailable,unavailable");
            return 0;
        }
        NSError *error = nil;
        NSString *source = [NSString stringWithContentsOfFile:@"delta.metal"
                                                     encoding:NSUTF8StringEncoding error:&error];
        id<MTLLibrary> lib = source ? [dev newLibraryWithSource:source options:nil error:&error] : nil;
        if (!lib) {
            NSLog(@"Cannot compile shader, %@", error);
            return 1;
        }
        id<MTLCommandQueue> queue = [dev newCommandQueue];
        id<MTLComputePipelineState> delta = pipeline(dev, lib, @"delta");
        id<MTLComputePipelineState> scan = pipeline(dev, lib, @"local_scan");
        id<MTLComputePipelineState> add = pipeline(dev, lib, @"add_offsets");
        if (!queue || !delta || !scan || !add) return 1;
        const uint32_t sizes[] = {1,15,16,17,255,256,257,511,512,513,65539,1048579};
        for (unsigned k = 0; k < sizeof sizes / sizeof *sizes; ++k) {
            uint32_t n = sizes[k], tiles = (n+255)/256;
            id<MTLBuffer> a = [dev newBufferWithLength:n options:MTLResourceStorageModeShared];
            id<MTLBuffer> b = [dev newBufferWithLength:n options:MTLResourceStorageModeShared];
            id<MTLBuffer> t = [dev newBufferWithLength:tiles options:MTLResourceStorageModeShared];
            if (!a || !b || !t) return 1;
            uint8_t *x = a.contents, *y = b.contents, *sums = t.contents;
            uint32_t seed = 0x624a1973u;
            for (unsigned i = 0; i < n; ++i) {
                seed = seed * 1664525u + 1013904223u;
                x[i] = (uint8_t)(seed >> 24);
            }
            if (!execute(queue, delta, a, b, n)) return 1;
            for (unsigned i = 0; i < n; ++i)
                if (y[i] != (uint8_t)(x[i] - (i ? x[i-1] : 0))) return 1;
            if (!execute(queue, scan, b, t, n)) return 1;
            uint8_t carry = 0;
            for (unsigned j = 0; j < tiles; ++j) {
                uint8_t local = sums[j];
                sums[j] = carry;
                carry = (uint8_t)(carry + local);
            }
            if (!execute(queue, add, b, t, n) || memcmp(x, y, n)) return 1;
            printf("\"%s\",%u,%u,pass,pass\n", dev.name.UTF8String, n, tiles);
        }
    }
    return 0;
}
