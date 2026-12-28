## p4j-r10 -> p4j-r10m1, 1T, cycles per byte (session 1 / session 2; mean of the two changes)

| preset | files | bytes equal | enc r10 | enc m1 | enc change | A/A enc | dec r10 | dec m1 | dec change | A/A dec | instr enc / dec i/B |
|---|---|---|---:|---:|---|---|---:|---:|---|---|---|
| lite | 30 (30/30) | yes | 84.89 | 84.90 | **+0.02%** (-0.02 / +0.06) | +0.01% (-0.01 / +0.03) | 68.62 | 68.63 | **+0.02%** (-0.00 / +0.04) | +0.05% (+0.04 / +0.06) | +0.0184 / -0.0022 |
| lite | 29 (29/29) | yes | 87.57 | 87.59 | **+0.02%** (-0.02 / +0.07) | +0.01% (-0.00 / +0.03) | 70.89 | 70.91 | **+0.02%** (-0.00 / +0.04) | +0.05% (+0.05 / +0.06) | +0.0253 / -0.0025 |
| fast | 30 (30/30) | yes | 116.87 | 116.77 | **-0.08%** (-0.17 / +0.01) | +0.02% (-0.15 / +0.20) | 116.55 | 116.47 | **-0.06%** (-0.07 / -0.06) | -0.05% (-0.07 / -0.03) | -0.0674 / -0.0056 |
| fast | 29 (29/29) | yes | 120.67 | 120.57 | **-0.08%** (-0.18 / +0.01) | +0.02% (-0.16 / +0.20) | 120.49 | 120.41 | **-0.07%** (-0.08 / -0.06) | -0.05% (-0.07 / -0.03) | -0.0708 / -0.0054 |

## Peaks in bench.py (ru_maxrss of the median run; MiB): maximum over the 30 files, max of the two sessions

- p4j-r10-lite: enc 141.58, dec 120.61
- p4j-r10m1-lite: enc 141.56, dec 120.59
- p4j-r10-aa-lite: enc 141.58, dec 120.63
- p4j-r10-fast: enc 214.34, dec 161.31
- p4j-r10m1-fast: enc 214.34, dec 161.30
- p4j-r10-aa-fast: enc 214.36, dec 161.31

## Per file (session 1 / session 2), fast: cycles change r10 -> m1 (enc, dec) and A/A, Mc

- SRR835775.fastq: enc -0.1 (aa +3.1) dec +4.8 (aa -2.7) | enc -6.9 (aa +18.2) dec +0.9 (aa -6.8)
- akiyo_cif.y4m: enc -28.6 (aa -30.7) dec -19.8 (aa -15.3) | enc -10.6 (aa -6.9) dec +1.7 (aa +7.9)
- loghub_all.log: enc -0.8 (aa -0.4) dec +0.5 (aa +0.1) | enc -0.8 (aa -0.2) dec +0.1 (aa +0.3)
- ooffice: enc -1.2 (aa -2.9) dec -3.9 (aa -0.2) | enc +1.1 (aa +3.6) dec -3.5 (aa -4.1)
- webster: enc -5.8 (aa -7.9) dec -9.4 (aa +3.8) | enc -1.7 (aa +19.4) dec -5.1 (aa -14.6)
- owid_co2.uncompressed.feather: enc +0.4 (aa +3.0) dec +4.0 (aa +2.3) | enc -0.3 (aa +3.1) dec +2.1 (aa +6.5)
- owid_energy.snappy_v2_nodict.parquet: enc -1.0 (aa +2.0) dec +4.0 (aa -0.0) | enc -1.0 (aa -0.1) dec -3.1 (aa +0.0)
- pdf_337e58bc_digital_govt_architecture_2: enc -0.4 (aa -0.5) dec -0.1 (aa -0.3) | enc +0.5 (aa +1.1) dec +0.3 (aa +0.6)
- pdf_4c38192a_hold_highway.7.ttf: enc +0.2 (aa +1.1) dec -0.2 (aa -0.0) | enc -0.3 (aa -0.3) dec -0.1 (aa -0.1)
- sys_69071005_AppleGothic.ttf.ttf: enc -1.8 (aa -3.1) dec -5.3 (aa -15.2) | enc -5.8 (aa +4.4) dec -6.5 (aa -5.0)
- corpus-grp3.bzip2.zip: enc +0.0 (aa -0.0) dec +0.6 (aa +0.5) | enc -0.2 (aa +1.5) dec +0.0 (aa +0.7)
- p07_ectl_search_loupe@2x.giflib.gif: enc -0.0 (aa +0.6) dec +0.1 (aa +0.7) | enc -0.1 (aa +0.1) dec +0.0 (aa +0.3)
- real-brew-test.mp3: enc -0.0 (aa +0.5) dec -0.3 (aa +0.5) | enc -0.0 (aa +0.1) dec +0.0 (aa +0.1)
- kv_small_1k.db: enc -0.2 (aa +0.5) dec -0.5 (aa -0.1) | enc -0.4 (aa -0.3) dec +0.0 (aa +0.0)
- owid_co2.db: enc +0.6 (aa -0.6) dec -10.4 (aa -10.6) | enc -1.4 (aa +4.2) dec -6.6 (aa -2.6)
- users_noindex_16k.db: enc +1.6 (aa +0.7) dec +0.5 (aa -1.1) | enc +0.5 (aa +1.4) dec -0.3 (aa +3.7)
- real_devstral_vblk0.gguf: enc -17.8 (aa -21.0) dec +19.9 (aa +18.8) | enc +33.9 (aa +12.5) dec +2.2 (aa +9.7)
- code__flac-c-16k: enc -0.7 (aa -0.5) dec -0.1 (aa +0.0) | enc +0.2 (aa +0.5) dec +0.3 (aa +0.6)
- csv__energy-130col-16k: enc -0.1 (aa +0.1) dec -0.1 (aa -0.2) | enc +0.2 (aa +0.7) dec +0.3 (aa +0.2)
- log__loghub-16k: enc +0.3 (aa -0.0) dec -0.2 (aa -0.2) | enc +0.1 (aa +1.4) dec +0.0 (aa +0.5)
- log__loghub-1m: enc +0.1 (aa +0.5) dec -0.3 (aa +0.5) | enc +0.2 (aa +0.5) dec +1.7 (aa +0.5)
- xml__silesia-xml-1m: enc -0.3 (aa +0.2) dec -0.0 (aa +0.3) | enc +0.4 (aa +0.1) dec -0.3 (aa -0.4)
- audio__esc50-1-100032: enc -0.1 (aa +0.2) dec +0.0 (aa +0.3) | enc -0.3 (aa -0.5) dec -0.3 (aa -0.4)
- container__kennedy-xls: enc -0.1 (aa -0.2) dec -0.5 (aa -0.2) | enc -0.6 (aa -1.0) dec +0.5 (aa +0.5)
- exe__ooffice-x86: enc -0.4 (aa +0.8) dec -1.1 (aa -0.3) | enc -4.1 (aa -3.5) dec -3.5 (aa -2.1)
- genomics__srr835775: enc +0.7 (aa +1.0) dec -2.2 (aa -2.2) | enc +0.6 (aa +2.3) dec +0.1 (aa -0.1)
- img8__hubble: enc +0.2 (aa +0.8) dec -1.9 (aa -1.3) | enc -0.0 (aa -0.1) dec -0.7 (aa -2.4)
- numeric__population-i64: enc +0.2 (aa -0.1) dec +0.0 (aa +0.7) | enc +0.5 (aa +0.3) dec +0.1 (aa +0.0)
- tar__canterbury: enc -0.4 (aa -0.2) dec +1.2 (aa +0.2) | enc -1.0 (aa -1.0) dec +0.6 (aa +0.2)
- weights__bf16-10mb: enc +0.2 (aa +4.1) dec -2.9 (aa -0.9) | enc -0.9 (aa +2.3) dec +1.5 (aa -3.0)
