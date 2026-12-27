## Peaks: maximum over the 30 files (MiB), max over sessions; ru_maxrss (footprint)

- c18: enc 303.20 (302.59), dec 220.69 (220.09)
- p4j-r9-aa-fast: enc 214.91 (214.34), dec 161.95 (161.30)
- p4j-r9-fast: enc 214.91 (214.34), dec 161.95 (161.30)
- p4j-r9-lite: enc 142.23 (141.55), dec 121.25 (120.61)
- p4j-r9-mix: enc 214.91 (214.34), dec 161.53 (160.88)
- p4j-sc-b0-fast: enc 214.91 (214.34), dec 161.95 (161.31)
- p4j-sc-fast: enc 214.92 (214.36), dec 161.98 (161.33)
- p4j-sc-lite: enc 142.27 (141.58), dec 121.28 (120.63)
- p4j-sc-mix: enc 214.92 (214.36), dec 161.56 (160.91)

## Per-file peak rises of p4j-sc (ru_maxrss, max over sessions) above 16 KiB

- p4j-sc-lite vs p4j-r9-lite, e_rss: real_devstral_vblk0.gguf +32 KiB
- p4j-sc-lite vs p4j-r9-lite, d_rss: SRR835775.fastq +32 KiB; akiyo_cif.y4m +32 KiB; loghub_all.log +32 KiB; ooffice +32 KiB; webster +32 KiB; owid_co2.uncompressed.feather +32 KiB; sys_69071005_AppleGothic.ttf.t +32 KiB; owid_co2.db +32 KiB; users_noindex_16k.db +32 KiB; exe__ooffice-x86 +32 KiB; genomics__srr835775 +32 KiB; tar__canterbury +32 KiB
- p4j-sc-mix vs p4j-r9-mix, e_rss: real_devstral_vblk0.gguf +32 KiB
- p4j-sc-mix vs p4j-r9-mix, d_rss: SRR835775.fastq +32 KiB; akiyo_cif.y4m +32 KiB; loghub_all.log +32 KiB; ooffice +32 KiB; webster +32 KiB; owid_co2.uncompressed.feather +32 KiB; owid_energy.snappy_v2_nodict.p +32 KiB; sys_69071005_AppleGothic.ttf.t +32 KiB; owid_co2.db +32 KiB; users_noindex_16k.db +32 KiB; real_devstral_vblk0.gguf +32 KiB; exe__ooffice-x86 +32 KiB; genomics__srr835775 +32 KiB; img8__hubble +32 KiB; tar__canterbury +32 KiB; weights__bf16-10mb +32 KiB
- p4j-sc-fast vs p4j-r9-fast, e_rss: real_devstral_vblk0.gguf +32 KiB
- p4j-sc-fast vs p4j-r9-fast, d_rss: SRR835775.fastq +32 KiB; akiyo_cif.y4m +32 KiB; loghub_all.log +32 KiB; ooffice +32 KiB; webster +32 KiB; owid_co2.uncompressed.feather +32 KiB; owid_energy.snappy_v2_nodict.p +32 KiB; sys_69071005_AppleGothic.ttf.t +32 KiB; owid_co2.db +48 KiB; users_noindex_16k.db +32 KiB; real_devstral_vblk0.gguf +32 KiB; exe__ooffice-x86 +32 KiB; genomics__srr835775 +32 KiB; img8__hubble +32 KiB; tar__canterbury +32 KiB; weights__bf16-10mb +32 KiB
- p4j-sc-fast vs p4j-sc-b0-fast, e_rss: pdf_4c38192a_hold_highway.7.tt +32 KiB; real_devstral_vblk0.gguf +32 KiB; numeric__population-i64 +48 KiB
- p4j-sc-fast vs p4j-sc-b0-fast, d_rss: SRR835775.fastq +32 KiB; akiyo_cif.y4m +32 KiB; loghub_all.log +32 KiB; ooffice +32 KiB; webster +32 KiB; owid_co2.uncompressed.feather +32 KiB; owid_energy.snappy_v2_nodict.p +32 KiB; sys_69071005_AppleGothic.ttf.t +32 KiB; owid_co2.db +48 KiB; users_noindex_16k.db +32 KiB; real_devstral_vblk0.gguf +32 KiB; exe__ooffice-x86 +32 KiB; genomics__srr835775 +32 KiB; img8__hubble +32 KiB; tar__canterbury +32 KiB; weights__bf16-10mb +32 KiB
