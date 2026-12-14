// SPDX-License-Identifier: Apache-2.0
fn main() {
    let args: Vec<_> = std::env::args().collect();
    let f = std::fs::read(&args[1]).unwrap();
    let raw = std::fs::read(&args[2]).unwrap();
    let m = args[3].parse::<u64>().unwrap();
    let z = raw.len() as u64;
    for t in [1, 4, 10] {
        assert_eq!(kolmo::decompress_limited(&f, t, m, Some(z)).unwrap(), raw);
        assert_eq!(kolmo::read_range(&f, 121, 129, t).unwrap(), raw[121..250]);
        assert_eq!(kolmo::decompress_limited(&f, t, m-1, Some(z)).unwrap_err().code, -12);
        assert_eq!(kolmo::decompress_limited(&f, t, m, Some(z-1)).unwrap_err().code, -7);
    }
}
