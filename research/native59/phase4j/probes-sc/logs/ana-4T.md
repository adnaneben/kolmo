## Walls (sum of per-file medians, s); change per session and mean

| pair | set | enc A | enc B | enc change | dec A | dec B | dec change |
|---|---|---:|---:|---|---:|---:|---|
| p4j-sc-lite vs p4j-r9-lite | 30 | 3.310 | 3.320 | **-0.30%** (+0.00 / -0.60) | 2.100 | 2.120 | **-0.94%** (-0.94 / -0.94) |
| p4j-sc-lite vs p4j-r9-lite | 29 | 3.300 | 3.310 | **-0.30%** (+0.00 / -0.60) | 2.100 | 2.120 | **-0.94%** (-0.94 / -0.94) |
| p4j-sc-mix vs p4j-r9-mix | 30 | 3.800 | 3.815 | **-0.39%** (+0.00 / -0.79) | 2.820 | 2.860 | **-1.40%** (-1.74 / -1.05) |
| p4j-sc-mix vs p4j-r9-mix | 29 | 3.790 | 3.805 | **-0.39%** (+0.00 / -0.79) | 2.820 | 2.860 | **-1.40%** (-1.74 / -1.05) |
| p4j-sc-fast vs p4j-r9-fast | 30 | 4.290 | 4.305 | **-0.35%** (-0.23 / -0.47) | 3.630 | 3.665 | **-0.95%** (-1.36 / -0.55) |
| p4j-sc-fast vs p4j-r9-fast | 29 | 4.280 | 4.295 | **-0.35%** (-0.23 / -0.47) | 3.630 | 3.665 | **-0.95%** (-1.36 / -0.55) |
| A/A p4j-r9-aa-fast vs p4j-r9-fast | 30 | 4.315 | 4.305 | **+0.23%** (+0.00 / +0.47) | 3.660 | 3.665 | **-0.13%** (-0.54 / +0.27) |
| A/A p4j-r9-aa-fast vs p4j-r9-fast | 29 | 4.305 | 4.295 | **+0.23%** (+0.00 / +0.47) | 3.660 | 3.665 | **-0.13%** (-0.54 / +0.27) |
| rebuilt base p4j-sc-b0-fast vs p4j-r9-fast | 30 | 4.295 | 4.305 | **-0.23%** (-0.23 / -0.23) | 3.665 | 3.665 | **+0.00%** (-0.27 / +0.27) |
| rebuilt base p4j-sc-b0-fast vs p4j-r9-fast | 29 | 4.285 | 4.295 | **-0.23%** (-0.23 / -0.23) | 3.665 | 3.665 | **+0.00%** (-0.27 / +0.27) |
| p4j-sc-fast vs p4j-sc-b0-fast | 30 | 4.290 | 4.295 | **-0.12%** (+0.00 / -0.23) | 3.630 | 3.665 | **-0.95%** (-1.09 / -0.82) |
| p4j-sc-fast vs p4j-sc-b0-fast | 29 | 4.280 | 4.285 | **-0.12%** (+0.00 / -0.23) | 3.630 | 3.665 | **-0.95%** (-1.09 / -0.82) |
| F2 as measured: p4j-sc-fast vs c18 | 30 | 4.290 | 4.335 | **-1.04%** (-1.38 / -0.70) | 3.630 | 3.845 | **-5.59%** (-5.47 / -5.71) |
| F2 as measured: p4j-sc-fast vs c18 | 29 | 4.280 | 4.045 | **+5.81%** (+5.41 / +6.22) | 3.630 | 3.445 | **+5.37%** (+5.52 / +5.22) |
| F2 SC's saving added back: p4j-r9-fast vs c18 | 30 | 4.305 | 4.335 | **-0.69%** (-1.15 / -0.23) | 3.665 | 3.845 | **-4.68%** (-4.17 / -5.19) |
| F2 SC's saving added back: p4j-r9-fast vs c18 | 29 | 4.295 | 4.045 | **+6.18%** (+5.65 / +6.72) | 3.665 | 3.445 | **+6.39%** (+6.98 / +5.80) |
| mix vs c18 (sc) | 30 | 3.800 | 4.335 | **-12.34%** (-12.61 / -12.06) | 2.820 | 3.845 | **-26.66%** (-26.56 / -26.75) |
| mix vs c18 (sc) | 29 | 3.790 | 4.045 | **-6.30%** (-6.63 / -5.97) | 2.820 | 3.445 | **-18.14%** (-18.02 / -18.26) |

## Peaks: maximum over the 30 files (MiB), max over sessions; ru_maxrss (footprint)

- c18: enc 324.30 (323.70), dec 231.19 (230.61)
- p4j-r9-aa-fast: enc 230.53 (229.88), dec 165.39 (164.77)
- p4j-r9-fast: enc 230.53 (229.88), dec 165.38 (164.75)
- p4j-r9-lite: enc 142.77 (142.08), dec 123.42 (122.80)
- p4j-r9-mix: enc 230.58 (229.92), dec 163.70 (163.08)
- p4j-sc-b0-fast: enc 230.53 (229.88), dec 165.36 (164.73)
- p4j-sc-fast: enc 230.56 (229.91), dec 165.41 (164.80)
- p4j-sc-lite: enc 142.78 (142.09), dec 123.44 (122.81)
- p4j-sc-mix: enc 230.59 (229.94), dec 163.73 (163.11)

## Per-file peak rises of p4j-sc (ru_maxrss, max over sessions) above 16 KiB

- p4j-sc-lite vs p4j-r9-lite, e_rss: loghub_all.log +32 KiB; sys_69071005_AppleGothic.ttf.t +32 KiB; owid_co2.db +32 KiB
- p4j-sc-lite vs p4j-r9-lite, d_rss: SRR835775.fastq +32 KiB
- p4j-sc-mix vs p4j-r9-mix, e_rss: none
- p4j-sc-mix vs p4j-r9-mix, d_rss: akiyo_cif.y4m +64 KiB; webster +32 KiB; owid_co2.uncompressed.feather +32 KiB; owid_co2.db +48 KiB; users_noindex_16k.db +32 KiB; real_devstral_vblk0.gguf +64 KiB
- p4j-sc-fast vs p4j-r9-fast, e_rss: real_devstral_vblk0.gguf +32 KiB
- p4j-sc-fast vs p4j-r9-fast, d_rss: SRR835775.fastq +32 KiB; webster +32 KiB; owid_co2.uncompressed.feather +32 KiB; sys_69071005_AppleGothic.ttf.t +48 KiB; owid_co2.db +48 KiB; users_noindex_16k.db +32 KiB; real_devstral_vblk0.gguf +48 KiB; genomics__srr835775 +32 KiB; img8__hubble +48 KiB
- p4j-sc-fast vs p4j-sc-b0-fast, e_rss: real_devstral_vblk0.gguf +32 KiB; audio__esc50-1-100032 +32 KiB
- p4j-sc-fast vs p4j-sc-b0-fast, d_rss: SRR835775.fastq +48 KiB; ooffice +32 KiB; webster +48 KiB; owid_energy.snappy_v2_nodict.p +48 KiB; real_devstral_vblk0.gguf +32 KiB; exe__ooffice-x86 +32 KiB; genomics__srr835775 +32 KiB; img8__hubble +64 KiB; weights__bf16-10mb +32 KiB
