// SPDX-License-Identifier: Apache-2.0
// Stand-alone downstream binary. Only the crate's public Rust API is used.
use kolmo::{compress_limited, decompress_limited, original_size, read_range, Level};
use std::{env, fs};

fn main() {
    let case = env::args().nth(1).unwrap();
    let frame = fs::read(format!("{case}.9e.kolmo")).unwrap();
    let raw = fs::read(format!("{case}.bz2")).unwrap();
    assert_eq!(original_size(&frame).unwrap(), raw.len());
    let n = raw.len() as u64;
    // Pinned main, src/core/memory.c kmem_steps[2] << 5 and src/core/memneed.c kmem_floor.
    assert_eq!(frame[11], 42);
    let declared = 1_246_975_u64 << 5;
    let floor = 1_u64 << 30;
    for t in [1, 4, 10] {
        let full = decompress_limited(&frame, t, declared, Some(n)).unwrap();
        assert_eq!(full, raw);
        let part = read_range(&frame, 121, 129, t).unwrap();
        assert_eq!(part, raw[121..250]);
        let mem = decompress_limited(&frame, t, declared - 1, Some(n)).unwrap_err();
        let out = decompress_limited(&frame, t, declared, Some(n - 1)).unwrap_err();
        assert_eq!((mem.code, out.code), (-12, -7));
        // A declared decoder budget is distinct from the level 9 writer floor.
        let level = Level::MAX.rebuild();
        let low = compress_limited(&raw, level, t, floor - 1).unwrap_err();
        assert_eq!(low.code, -12);
        let fresh = compress_limited(&raw, level, t, floor).unwrap();
        assert_eq!(fresh, frame);
        let same_cap = decompress_limited(&fresh, t, floor, Some(n)).unwrap();
        assert_eq!(same_cap, raw);
        println!("{case}\t{t}\t{declared}\t{n}\t{}\t{}\t{}\t{}\t{floor}\t{}\t{}\t{}",
                 full.len(), part.len(), mem.code, out.code, low.code, fresh == frame, same_cap == raw);
    }
}
