## 1T decoder (ru_maxrss, KiB, min of 3 runs per cell)

| pair | cells | change min..max | histogram (KiB: cells) | preset maxima p7..p12 |
|---|---:|---|---|---|
| p4j-r10m1 vs p4j-r10m1-b0 | 180 | -32..+0 | -32: 17, -16: 152, +0: 11 | -16 -16 -16 -16 -16 -16 |
| p4j-r10m1 vs p4j-r10 | 180 | -32..+0 | -32: 19, -16: 152, +0: 9 | -16 -16 -16 -16 -16 -16 |
| p4j-r10m1 vs p4j-r9 | 180 | -32..+32 | -32: 17, -16: 53, +0: 29, +16: 76, +32: 5 | +16 +16 +16 +16 +16 +16 |
| p4j-r10 vs p4j-r10m1-b0 | 180 | -16..+16 | -16: 10, +0: 156, +16: 14 | +0 +0 +0 +0 +0 +0 |
| p4j-r10m1-b0 vs p4j-r9 | 180 | -16..+48 | -16: 16, +0: 53, +16: 25, +32: 82, +48: 4 | +32 +32 +32 +32 +32 +32 |

- every cell of p4j-r10m1 at +16 KiB or more against p4j-r10m1-b0: none
- every cell of p4j-r10m1 at +16 KiB or more against p4j-r10: none
- every cell of p4j-r10m1 at +16 KiB or more against p4j-r9: SRR835775.fastq: p7 +16 p8 +32 p9 +16 p10 +16 p11 +16 p12 +16; akiyo_cif.y4m: p7 +16 p8 +16 p9 +16 p10 +16 p11 +16 p12 +16; exe__ooffice-x86: p7 +16 p8 +16 p9 +16 p12 +16; genomics__srr835775: p7 +16 p8 +16 p10 +16 p11 +16 p12 +16; img8__hubble: p7 +16 p9 +16 p11 +16; loghub_all.log: p7 +16 p8 +16 p9 +16 p10 +16 p11 +16 p12 +16; ooffice: p7 +16 p8 +16 p9 +16 p10 +32 p11 +16 p12 +16; owid_co2.db: p7 +16 p8 +16 p9 +16 p10 +16 p12 +16; owid_co2.uncompressed.feather: p7 +16 p8 +16 p9 +16 p10 +16 p11 +16; owid_energy.snappy_v2_nodict.parquet: p7 +16 p9 +16 p10 +16 p12 +16; real_devstral_vblk0.gguf: p7 +16 p9 +16 p11 +16 p12 +32; sys_69071005_AppleGothic.ttf.ttf: p7 +32 p8 +16 p9 +16 p10 +16 p11 +16 p12 +16; tar__canterbury: p7 +16 p8 +16 p9 +32 p10 +16 p11 +16 p12 +16; users_noindex_16k.db: p7 +16 p8 +16 p9 +16 p11 +16 p12 +16; webster: p7 +16 p8 +16 p9 +16 p10 +16 p11 +16 p12 +16; weights__bf16-10mb: p9 +16 p10 +16 p11 +16 p12 +16
- absolute preset maxima (MiB, max over files of the min over runs): p4j-r9 160.95 121.25 161.53 161.95 162.92 161.95; p4j-r10m1-b0 160.98 121.28 161.56 161.98 162.95 161.98; p4j-r10 160.98 121.28 161.56 161.98 162.95 161.98; p4j-r10m1 160.97 121.27 161.55 161.97 162.94 161.97

## 1T encoder (ru_maxrss, KiB, min of 3 runs per cell)

| pair | cells | change min..max | histogram (KiB: cells) | preset maxima p7..p12 |
|---|---:|---|---|---|
| p4j-r10m1 vs p4j-r10m1-b0 | 180 | -48..+0 | -48: 3, -32: 27, -16: 139, +0: 11 | -16 -16 -16 -16 -16 -16 |
| p4j-r10m1 vs p4j-r10 | 180 | -48..+16 | -48: 3, -32: 24, -16: 136, +0: 16, +16: 1 | -16 -16 -16 -16 -16 -16 |
| p4j-r10m1 vs p4j-r9 | 180 | -32..+32 | -32: 3, -16: 24, +0: 126, +16: 25, +32: 2 | +0 +16 +0 +0 +0 +0 |
| p4j-r10 vs p4j-r10m1-b0 | 180 | -16..+16 | -16: 21, +0: 148, +16: 11 | +0 +0 +0 +0 +0 +0 |
| p4j-r10m1-b0 vs p4j-r9 | 180 | +0..+32 | +0: 10, +16: 139, +32: 31 | +16 +32 +16 +16 +16 +16 |

- every cell of p4j-r10m1 at +16 KiB or more against p4j-r10m1-b0: none
- every cell of p4j-r10m1 at +16 KiB or more against p4j-r10: pdf_4c38192a_hold_highway.7.ttf: p11 +16
- every cell of p4j-r10m1 at +16 KiB or more against p4j-r9: akiyo_cif.y4m: p10 +16; code__flac-c-16k: p11 +16; container__kennedy-xls: p9 +16; csv__energy-130col-16k: p11 +16; img8__hubble: p8 +16; kv_small_1k.db: p10 +16 p11 +16 p12 +16; log__loghub-16k: p11 +16; ooffice: p9 +16; owid_co2.uncompressed.feather: p7 +16 p8 +16 p9 +32 p10 +16 p11 +16 p12 +16; p07_ectl_search_loupe@2x.giflib.gif: p11 +16; pdf_337e58bc_digital_govt_architecture_2022.12.cff: p11 +16 p12 +16; pdf_4c38192a_hold_highway.7.ttf: p11 +32; real-brew-test.mp3: p11 +16; real_devstral_vblk0.gguf: p8 +16 p9 +16 p10 +16 p11 +16 p12 +16; weights__bf16-10mb: p7 +16
- absolute preset maxima (MiB, max over files of the min over runs): p4j-r9 214.89 142.23 214.91 214.91 214.91 214.91; p4j-r10m1-b0 214.91 142.27 214.92 214.92 214.92 214.92; p4j-r10 214.91 142.27 214.92 214.92 214.92 214.92; p4j-r10m1 214.89 142.25 214.91 214.91 214.91 214.91

## 4T decoder (ru_maxrss, KiB, min of 3 runs per cell)

| pair | cells | change min..max | histogram (KiB: cells) | preset maxima p7..p12 |
|---|---:|---|---|---|
| p4j-r10m1 vs p4j-r10m1-b0 | 180 | -96..+80 | -96: 1, -80: 1, -64: 4, -48: 6, -32: 15, -16: 113, +0: 27, +16: 6, +32: 2, +48: 3, +80: 2 | -16 -16 +32 +16 -64 +32 |
| p4j-r10m1 vs p4j-r10 | 180 | -112..+64 | -112: 1, -80: 1, -64: 1, -48: 2, -32: 17, -16: 97, +0: 36, +16: 17, +32: 4, +48: 3, +64: 1 | +32 +16 +0 -16 -16 +0 |
| p4j-r10m1 vs p4j-r9 | 180 | -96..+80 | -96: 1, -80: 2, -48: 4, -32: 19, -16: 78, +0: 46, +16: 23, +32: 1, +48: 3, +64: 2, +80: 1 | -16 +0 +0 +0 +0 +0 |
| p4j-r10 vs p4j-r10m1-b0 | 180 | -80..+112 | -80: 1, -64: 3, -48: 8, -32: 14, -16: 31, +0: 95, +16: 15, +32: 8, +48: 1, +64: 1, +80: 1, +96: 1, +112: 1 | -48 -32 +32 +32 -48 +32 |
| p4j-r10m1-b0 vs p4j-r9 | 180 | -96..+80 | -96: 1, -80: 1, -64: 1, -32: 5, -16: 22, +0: 73, +16: 59, +32: 12, +48: 1, +64: 2, +80: 3 | +0 +16 -32 -16 +64 -32 |

- every cell of p4j-r10m1 at +16 KiB or more against p4j-r10m1-b0: akiyo_cif.y4m: p9 +48 p11 +48; genomics__srr835775: p8 +48; ooffice: p9 +16 p10 +16; owid_co2.uncompressed.feather: p7 +80 p9 +16 p11 +16; owid_energy.snappy_v2_nodict.parquet: p11 +80; webster: p9 +32 p10 +16 p12 +32; weights__bf16-10mb: p11 +16
- every cell of p4j-r10m1 at +16 KiB or more against p4j-r10: SRR835775.fastq: p9 +16; akiyo_cif.y4m: p9 +16 p10 +64 p12 +48; exe__ooffice-x86: p10 +48; genomics__srr835775: p12 +16; img8__hubble: p7 +32 p11 +16; loghub_all.log: p7 +16; ooffice: p7 +16 p9 +16 p10 +16; owid_energy.snappy_v2_nodict.parquet: p8 +16 p12 +16; real_devstral_vblk0.gguf: p8 +32 p9 +16 p12 +32; sys_69071005_AppleGothic.ttf.ttf: p7 +16 p9 +48; webster: p7 +32 p8 +16; weights__bf16-10mb: p7 +16 p10 +16 p11 +16 p12 +16
- every cell of p4j-r10m1 at +16 KiB or more against p4j-r9: SRR835775.fastq: p9 +16; akiyo_cif.y4m: p9 +48 p10 +80 p11 +48; corpus-grp3.bzip2.zip: p12 +16; genomics__srr835775: p7 +16 p12 +16; img8__hubble: p10 +16 p11 +16; ooffice: p7 +16 p9 +16 p10 +16 p12 +16; owid_co2.db: p7 +16 p9 +16; owid_co2.uncompressed.feather: p8 +48 p9 +32; owid_energy.snappy_v2_nodict.parquet: p7 +16; real_devstral_vblk0.gguf: p9 +64 p12 +16; sys_69071005_AppleGothic.ttf.ttf: p7 +16 p9 +64 p11 +16; tar__canterbury: p7 +16 p9 +16 p12 +16; users_noindex_16k.db: p7 +16 p11 +16 p12 +16; weights__bf16-10mb: p10 +16
- absolute preset maxima (MiB, max over files of the min over runs): p4j-r9 161.56 123.36 163.67 165.33 169.25 165.34; p4j-r10m1-b0 161.56 123.38 163.64 165.31 169.31 165.31; p4j-r10 161.52 123.34 163.67 165.34 169.27 165.34; p4j-r10m1 161.55 123.36 163.67 165.33 169.25 165.34

## 4T encoder (ru_maxrss, KiB, min of 3 runs per cell)

| pair | cells | change min..max | histogram (KiB: cells) | preset maxima p7..p12 |
|---|---:|---|---|---|
| p4j-r10m1 vs p4j-r10m1-b0 | 180 | -32..+16 | -32: 27, -16: 132, +0: 17, +16: 4 | -32 -16 -16 -16 -16 +0 |
| p4j-r10m1 vs p4j-r10 | 180 | -48..+16 | -48: 3, -32: 25, -16: 141, +0: 7, +16: 4 | -32 -16 -16 -16 -16 -16 |
| p4j-r10m1 vs p4j-r9 | 180 | -16..+32 | -16: 24, +0: 131, +16: 22, +32: 3 | -16 +0 +0 +0 +0 +0 |
| p4j-r10 vs p4j-r10m1-b0 | 180 | -32..+32 | -32: 2, -16: 12, +0: 141, +16: 20, +32: 5 | +0 +0 +0 +0 +0 +16 |
| p4j-r10m1-b0 vs p4j-r9 | 180 | -16..+48 | -16: 4, +0: 15, +16: 134, +32: 25, +48: 2 | +16 +16 +16 +16 +16 +0 |

- every cell of p4j-r10m1 at +16 KiB or more against p4j-r10m1-b0: SRR835775.fastq: p11 +16; akiyo_cif.y4m: p7 +16 p8 +16; webster: p12 +16
- every cell of p4j-r10m1 at +16 KiB or more against p4j-r10: SRR835775.fastq: p12 +16; akiyo_cif.y4m: p10 +16; sys_69071005_AppleGothic.ttf.ttf: p11 +16; webster: p12 +16
- every cell of p4j-r10m1 at +16 KiB or more against p4j-r9: SRR835775.fastq: p7 +16 p8 +16 p12 +16; audio__esc50-1-100032: p8 +16; code__flac-c-16k: p8 +16 p11 +16; container__kennedy-xls: p11 +16; csv__energy-130col-16k: p11 +16; genomics__srr835775: p7 +16 p9 +16; kv_small_1k.db: p11 +16; log__loghub-16k: p11 +16; numeric__population-i64: p8 +16 p10 +32; owid_co2.db: p10 +16 p12 +16; owid_co2.uncompressed.feather: p9 +16 p12 +16; pdf_337e58bc_digital_govt_architecture_2022.12.cff: p11 +16; pdf_4c38192a_hold_highway.7.ttf: p11 +16; real-brew-test.mp3: p9 +16 p11 +16 p12 +16; sys_69071005_AppleGothic.ttf.ttf: p10 +32; webster: p10 +32
- absolute preset maxima (MiB, max over files of the min over runs): p4j-r9 231.06 142.77 230.58 230.53 230.52 230.53; p4j-r10m1-b0 231.08 142.78 230.59 230.55 230.53 230.53; p4j-r10 231.08 142.78 230.59 230.55 230.53 230.55; p4j-r10m1 231.05 142.77 230.58 230.53 230.52 230.53

