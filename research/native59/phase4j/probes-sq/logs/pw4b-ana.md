### pw-p4j-sq-T4b.tsv (30 files)

| arm | bytes (30) | enc 30 s | vs r9 | enc / c18 | dec 30 s | vs r9 | dec / c18 | enc 29 s | vs r9 | / c18 | dec 29 s | vs r9 | / c18 | max enc / dec RSS MiB |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| p4j-r9-fast | 76,579,400 | 4.890 | - | 0.9157 | 3.870 | - | 0.9393 | 4.880 | - | 0.9839 | 3.870 | - | 1.0632 | 230.5 / 165.4 |
| p4j-r9-lite | 78,524,113 | 3.820 | - | 0.7154 | 2.300 | - | 0.5583 | 3.810 | - | 0.7681 | 2.300 | - | 0.6319 | 142.8 / 123.4 |
| p4j-r9-mix | 77,191,058 | 4.280 | - | 0.8015 | 3.040 | - | 0.7379 | 4.270 | - | 0.8609 | 3.040 | - | 0.8352 | 230.6 / 163.7 |
| p4j-r9-aa-fast | 76,579,400 | 4.800 | -1.84% | 0.8989 | 3.950 | +2.07% | 0.9587 | 4.790 | -1.84% | 0.9657 | 3.950 | +2.07% | 1.0852 | 230.5 / 165.4 |
| p4j-sq-o1m-fast | 76,605,102 | 4.190 | -14.31% | 0.7846 | 2.890 | -25.32% | 0.7015 | 4.180 | -14.34% | 0.8427 | 2.890 | -25.32% | 0.7940 | 230.5 / 165.4 |
| p4j-sq-o1mK4-fast | 76,603,564 | 4.180 | -14.52% | 0.7828 | 2.900 | -25.06% | 0.7039 | 4.170 | -14.55% | 0.8407 | 2.900 | -25.06% | 0.7967 | 230.5 / 165.3 |
| p4j-sq-o2m-fast | 76,588,622 | 4.450 | -9.00% | 0.8333 | 3.290 | -14.99% | 0.7985 | 4.440 | -9.02% | 0.8952 | 3.290 | -14.99% | 0.9038 | 230.5 / 165.4 |
| p4j-sq-o1m-lite | 78,553,869 | 3.420 | -10.47% | 0.6404 | 1.760 | -23.48% | 0.4272 | 3.410 | -10.50% | 0.6875 | 1.760 | -23.48% | 0.4835 | 142.8 / 124.0 |
| p4j-sq-o1mK4-lite | 78,551,769 | 3.450 | -9.69% | 0.6461 | 1.780 | -22.61% | 0.4320 | 3.440 | -9.71% | 0.6935 | 1.780 | -22.61% | 0.4890 | 142.8 / 123.9 |
| p4j-sq-o1m-mix | 77,180,006 | 3.820 | -10.75% | 0.7154 | 2.300 | -24.34% | 0.5583 | 3.810 | -10.77% | 0.7681 | 2.300 | -24.34% | 0.6319 | 230.6 / 163.7 |
| p4j-sq-o1mK4-mix | 77,178,940 | 3.790 | -11.45% | 0.7097 | 2.280 | -25.00% | 0.5534 | 3.780 | -11.48% | 0.7621 | 2.280 | -25.00% | 0.6264 | 230.6 / 163.8 |
| p4j-sq-o2m-mix | 77,172,140 | 4.080 | -4.67% | 0.7640 | 2.640 | -13.16% | 0.6408 | 4.070 | -4.68% | 0.8206 | 2.640 | -13.16% | 0.7253 | 230.6 / 163.8 |
| c18 | 77,450,761 | 5.340 | - | 1.0000 | 4.120 | - | 1.0000 | 4.960 | - | 1.0000 | 3.640 | - | 1.0000 | 323.7 / 231.2 |

- verdict p4j-sq-o1m-fast: 29-file 4T enc 4.180 s = 0.8427 x c18 (<= 0.985), dec 2.890 s = 0.7940 x c18 (<= 0.985); gain vs p4j-r9 fast enc 0.700 s (bar 0.26: met), dec 0.980 s (bar 0.21: met)
- verdict p4j-sq-o1mK4-fast: 29-file 4T enc 4.170 s = 0.8407 x c18 (<= 0.985), dec 2.900 s = 0.7967 x c18 (<= 0.985); gain vs p4j-r9 fast enc 0.710 s (bar 0.26: met), dec 0.970 s (bar 0.21: met)
- verdict p4j-sq-o2m-fast: 29-file 4T enc 4.440 s = 0.8952 x c18 (<= 0.985), dec 3.290 s = 0.9038 x c18 (<= 0.985); gain vs p4j-r9 fast enc 0.440 s (bar 0.26: met), dec 0.580 s (bar 0.21: met)
- K4 rule lite: K4 vs plain 1 MiB, 30 files: enc +0.88%, dec +1.14%, bytes -2100
- K4 rule mix: K4 vs plain 1 MiB, 30 files: enc -0.79%, dec -0.87%, bytes -1066
- K4 rule fast: K4 vs plain 1 MiB, 30 files: enc -0.24%, dec +0.35%, bytes -1538

Files whose ru_maxrss moves by more than 1 MiB against p4j-r9 (same preset; enc / dec MiB):

- p4j-r9-aa-fast: owid_energy.snappy_v2_nodi 21.3->22.4 / 18.3->18.3
- p4j-sq-o1m-fast: loghub_all.log 18.8->19.1 / 17.8->18.9; ooffice 35.8->35.8 / 33.5->37.9; owid_co2.uncompressed.feat 92.2->91.3 / 80.2->83.2; owid_energy.snappy_v2_nodi 21.3->21.3 / 18.3->19.8; sys_69071005_AppleGothic.t 93.5->93.5 / 79.9->81.3; owid_co2.db 104.6->104.6 / 88.4->89.9; users_noindex_16k.db 30.2->35.8 / 27.7->32.1; exe__ooffice-x86 25.1->31.5 / 24.0->28.5; img8__hubble 17.1->20.5 / 16.6->18.0; tar__canterbury 17.0->17.0 / 18.1->19.5; weights__bf16-10mb 31.1->32.6 / 24.1->28.5
- p4j-sq-o1mK4-fast: loghub_all.log 18.8->19.1 / 17.8->18.9; ooffice 35.8->35.8 / 33.5->37.9; owid_co2.uncompressed.feat 92.2->92.2 / 80.2->83.2; owid_energy.snappy_v2_nodi 21.3->21.3 / 18.3->19.8; sys_69071005_AppleGothic.t 93.5->93.5 / 79.9->81.4; owid_co2.db 104.6->104.6 / 88.4->90.0; users_noindex_16k.db 30.2->35.8 / 27.7->32.0; exe__ooffice-x86 25.1->31.5 / 24.0->28.5; img8__hubble 17.1->20.5 / 16.6->18.0; tar__canterbury 17.0->17.0 / 18.1->19.6; weights__bf16-10mb 31.1->32.6 / 24.1->28.5
- p4j-sq-o2m-fast: ooffice 35.8->35.8 / 33.5->35.0; owid_co2.uncompressed.feat 92.2->91.3 / 80.2->83.2; sys_69071005_AppleGothic.t 93.5->93.5 / 79.9->81.4; owid_co2.db 104.6->104.6 / 88.4->89.9; users_noindex_16k.db 30.2->30.2 / 27.7->29.1; exe__ooffice-x86 25.1->25.1 / 24.0->25.6; tar__canterbury 17.0->18.1 / 18.1->18.1; weights__bf16-10mb 31.1->30.3 / 24.1->25.6
- p4j-sq-o1m-lite: ooffice 35.8->35.8 / 32.7->34.8; owid_co2.uncompressed.feat 91.3->92.2 / 78.6->80.0; users_noindex_16k.db 30.2->32.5 / 26.9->29.0; exe__ooffice-x86 25.1->28.3 / 23.3->25.3; img8__hubble 17.1->19.0 / 15.8->16.6; weights__bf16-10mb 30.3->30.3 / 23.3->25.4
- p4j-sq-o1mK4-lite: akiyo_cif.y4m 117.2->118.2 / 99.3->99.3; ooffice 35.8->35.8 / 32.7->34.8; owid_co2.uncompressed.feat 91.3->92.2 / 78.6->80.1; users_noindex_16k.db 30.2->32.5 / 26.9->29.0; exe__ooffice-x86 25.1->28.3 / 23.3->25.4; img8__hubble 17.1->19.0 / 15.8->16.5; weights__bf16-10mb 30.3->30.3 / 23.3->25.4
- p4j-sq-o1m-mix: ooffice 35.8->35.8 / 32.7->34.8; owid_co2.uncompressed.feat 92.2->91.3 / 78.7->80.0; users_noindex_16k.db 30.2->32.5 / 26.9->29.0; exe__ooffice-x86 25.1->28.3 / 23.2->25.4; img8__hubble 17.1->19.0 / 15.8->16.5; weights__bf16-10mb 30.3->30.3 / 23.3->25.4
- p4j-sq-o1mK4-mix: ooffice 35.8->35.8 / 32.7->34.8; owid_co2.uncompressed.feat 92.2->91.4 / 78.7->80.1; users_noindex_16k.db 30.2->32.5 / 26.9->29.0; exe__ooffice-x86 25.1->28.3 / 23.2->25.4; img8__hubble 17.1->19.0 / 15.8->16.5; weights__bf16-10mb 30.3->30.3 / 23.3->25.4
- p4j-sq-o2m-mix: ooffice 35.8->36.9 / 32.7->33.4; owid_co2.uncompressed.feat 92.2->91.3 / 78.7->80.0

Files where an arm's ru_maxrss is above c18's on the same file (decision 2's 'every file' reading; enc / dec MiB, arm vs c18):

- p4j-r9-fast: pdf_337e58bc_digital_govt_ dec 3.4 vs 1.7
- p4j-r9-lite: none
- p4j-r9-mix: pdf_337e58bc_digital_govt_ dec 2.6 vs 1.7
- p4j-r9-aa-fast: pdf_337e58bc_digital_govt_ dec 3.4 vs 1.7
- p4j-sq-o1m-fast: ooffice dec 37.9 vs 37.6; pdf_337e58bc_digital_govt_ dec 3.4 vs 1.7; users_noindex_16k.db dec 32.1 vs 29.8; tar__canterbury dec 19.5 vs 19.3; weights__bf16-10mb dec 28.5 vs 28.5
- p4j-sq-o1mK4-fast: ooffice dec 37.9 vs 37.6; pdf_337e58bc_digital_govt_ dec 3.4 vs 1.7; users_noindex_16k.db dec 32.0 vs 29.8; tar__canterbury dec 19.6 vs 19.3; weights__bf16-10mb dec 28.5 vs 28.5
- p4j-sq-o2m-fast: pdf_337e58bc_digital_govt_ dec 3.4 vs 1.7
- p4j-sq-o1m-lite: none
- p4j-sq-o1mK4-lite: none
- p4j-sq-o1m-mix: pdf_337e58bc_digital_govt_ dec 2.6 vs 1.7
- p4j-sq-o1mK4-mix: pdf_337e58bc_digital_govt_ dec 2.6 vs 1.7
- p4j-sq-o2m-mix: pdf_337e58bc_digital_govt_ dec 2.6 vs 1.7

### pw-p4j-sq-T4b-rev.tsv (30 files)

| arm | bytes (30) | enc 30 s | vs r9 | enc / c18 | dec 30 s | vs r9 | dec / c18 | enc 29 s | vs r9 | / c18 | dec 29 s | vs r9 | / c18 | max enc / dec RSS MiB |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| p4j-r9-fast | 76,579,400 | 4.300 | - | 0.9885 | 3.650 | - | 0.9530 | 4.290 | - | 1.0567 | 3.650 | - | 1.0641 | 230.5 / 165.4 |
| p4j-r9-lite | 78,524,113 | 3.310 | - | 0.7609 | 2.120 | - | 0.5535 | 3.300 | - | 0.8128 | 2.120 | - | 0.6181 | 142.8 / 123.4 |
| p4j-r9-mix | 77,191,058 | 3.810 | - | 0.8759 | 2.860 | - | 0.7467 | 3.800 | - | 0.9360 | 2.860 | - | 0.8338 | 230.6 / 163.7 |
| p4j-r9-aa-fast | 76,579,400 | 4.320 | +0.47% | 0.9931 | 3.660 | +0.27% | 0.9556 | 4.310 | +0.47% | 1.0616 | 3.660 | +0.27% | 1.0671 | 230.5 / 165.4 |
| p4j-sq-o1m-fast | 76,605,102 | 3.680 | -14.42% | 0.8460 | 2.690 | -26.30% | 0.7023 | 3.670 | -14.45% | 0.9039 | 2.690 | -26.30% | 0.7843 | 230.5 / 165.4 |
| p4j-sq-o1mK4-fast | 76,603,564 | 3.660 | -14.88% | 0.8414 | 2.640 | -27.67% | 0.6893 | 3.650 | -14.92% | 0.8990 | 2.640 | -27.67% | 0.7697 | 230.5 / 165.4 |
| p4j-sq-o2m-fast | 76,588,622 | 3.910 | -9.07% | 0.8989 | 3.040 | -16.71% | 0.7937 | 3.900 | -9.09% | 0.9606 | 3.040 | -16.71% | 0.8863 | 230.5 / 165.3 |
| p4j-sq-o1m-lite | 78,553,869 | 2.950 | -10.88% | 0.6782 | 1.610 | -24.06% | 0.4204 | 2.940 | -10.91% | 0.7241 | 1.610 | -24.06% | 0.4694 | 142.8 / 123.4 |
| p4j-sq-o1mK4-lite | 78,551,769 | 2.930 | -11.48% | 0.6736 | 1.590 | -25.00% | 0.4151 | 2.920 | -11.52% | 0.7192 | 1.590 | -25.00% | 0.4636 | 142.8 / 123.4 |
| p4j-sq-o1m-mix | 77,180,006 | 3.340 | -12.34% | 0.7678 | 2.130 | -25.52% | 0.5561 | 3.330 | -12.37% | 0.8202 | 2.130 | -25.52% | 0.6210 | 230.6 / 163.7 |
| p4j-sq-o1mK4-mix | 77,178,940 | 3.330 | -12.60% | 0.7655 | 2.100 | -26.57% | 0.5483 | 3.320 | -12.63% | 0.8177 | 2.100 | -26.57% | 0.6122 | 230.6 / 163.7 |
| p4j-sq-o2m-mix | 77,172,140 | 3.510 | -7.87% | 0.8069 | 2.410 | -15.73% | 0.6292 | 3.500 | -7.89% | 0.8621 | 2.410 | -15.73% | 0.7026 | 230.6 / 163.7 |
| c18 | 77,450,761 | 4.350 | - | 1.0000 | 3.830 | - | 1.0000 | 4.060 | - | 1.0000 | 3.430 | - | 1.0000 | 324.2 / 231.2 |

- verdict p4j-sq-o1m-fast: 29-file 4T enc 3.670 s = 0.9039 x c18 (<= 0.985), dec 2.690 s = 0.7843 x c18 (<= 0.985); gain vs p4j-r9 fast enc 0.620 s (bar 0.26: met), dec 0.960 s (bar 0.21: met)
- verdict p4j-sq-o1mK4-fast: 29-file 4T enc 3.650 s = 0.8990 x c18 (<= 0.985), dec 2.640 s = 0.7697 x c18 (<= 0.985); gain vs p4j-r9 fast enc 0.640 s (bar 0.26: met), dec 1.010 s (bar 0.21: met)
- verdict p4j-sq-o2m-fast: 29-file 4T enc 3.900 s = 0.9606 x c18 (<= 0.985), dec 3.040 s = 0.8863 x c18 (<= 0.985); gain vs p4j-r9 fast enc 0.390 s (bar 0.26: met), dec 0.610 s (bar 0.21: met)
- K4 rule lite: K4 vs plain 1 MiB, 30 files: enc -0.68%, dec -1.24%, bytes -2100
- K4 rule mix: K4 vs plain 1 MiB, 30 files: enc -0.30%, dec -1.41%, bytes -1066
- K4 rule fast: K4 vs plain 1 MiB, 30 files: enc -0.54%, dec -1.86%, bytes -1538

Files whose ru_maxrss moves by more than 1 MiB against p4j-r9 (same preset; enc / dec MiB):

- p4j-r9-aa-fast: none
- p4j-sq-o1m-fast: loghub_all.log 18.8->19.1 / 17.7->18.9; ooffice 35.8->35.8 / 33.5->37.9; owid_co2.uncompressed.feat 91.3->91.3 / 80.2->83.2; owid_energy.snappy_v2_nodi 21.3->21.3 / 18.3->19.8; sys_69071005_AppleGothic.t 93.5->93.5 / 79.8->81.2; owid_co2.db 104.6->104.6 / 88.4->89.9; users_noindex_16k.db 30.2->35.8 / 27.6->32.0; exe__ooffice-x86 25.1->31.5 / 24.1->28.5; img8__hubble 17.1->20.5 / 16.5->17.9; tar__canterbury 17.0->17.0 / 18.2->19.7; weights__bf16-10mb 30.3->32.6 / 24.1->28.5
- p4j-sq-o1mK4-fast: loghub_all.log 18.8->19.1 / 17.7->18.9; ooffice 35.8->35.8 / 33.5->37.9; owid_co2.uncompressed.feat 91.3->91.3 / 80.2->83.2; owid_energy.snappy_v2_nodi 21.3->21.3 / 18.3->19.8; sys_69071005_AppleGothic.t 93.5->93.5 / 79.8->81.3; owid_co2.db 104.6->104.6 / 88.4->89.8; users_noindex_16k.db 30.2->35.8 / 27.6->32.0; exe__ooffice-x86 25.1->31.5 / 24.1->28.6; img8__hubble 17.1->20.5 / 16.5->17.9; tar__canterbury 17.0->17.0 / 18.2->19.7; weights__bf16-10mb 30.3->32.6 / 24.1->28.5
- p4j-sq-o2m-fast: ooffice 35.8->35.8 / 33.5->34.9; owid_co2.uncompressed.feat 91.3->91.3 / 80.2->83.2; sys_69071005_AppleGothic.t 93.5->93.5 / 79.8->81.3; owid_co2.db 104.6->104.6 / 88.4->89.9; users_noindex_16k.db 30.2->30.2 / 27.6->29.0; exe__ooffice-x86 25.1->25.1 / 24.1->25.6; weights__bf16-10mb 30.3->30.3 / 24.1->25.6
- p4j-sq-o1m-lite: ooffice 35.8->35.8 / 32.7->34.8; owid_co2.uncompressed.feat 91.3->91.3 / 78.7->80.1; users_noindex_16k.db 30.2->32.5 / 26.8->28.9; exe__ooffice-x86 25.1->28.3 / 23.3->25.4; img8__hubble 17.1->19.0 / 15.7->16.4; weights__bf16-10mb 30.3->30.3 / 23.3->25.4
- p4j-sq-o1mK4-lite: ooffice 35.8->35.8 / 32.7->34.8; owid_co2.uncompressed.feat 91.3->91.3 / 78.7->80.1; users_noindex_16k.db 30.2->32.5 / 26.8->28.9; exe__ooffice-x86 25.1->28.3 / 23.3->25.4; img8__hubble 17.1->19.0 / 15.7->16.5; weights__bf16-10mb 30.3->30.3 / 23.3->25.4
- p4j-sq-o1m-mix: ooffice 35.8->35.8 / 32.7->34.8; owid_co2.uncompressed.feat 91.3->91.3 / 78.7->80.1; users_noindex_16k.db 30.2->32.5 / 26.8->28.9; exe__ooffice-x86 25.1->28.3 / 23.3->25.4; img8__hubble 17.1->19.0 / 15.8->16.4; weights__bf16-10mb 30.3->30.3 / 23.3->25.4
- p4j-sq-o1mK4-mix: ooffice 35.8->35.8 / 32.7->34.8; owid_co2.uncompressed.feat 91.3->91.3 / 78.7->80.1; users_noindex_16k.db 30.2->32.5 / 26.8->28.9; exe__ooffice-x86 25.1->28.3 / 23.3->25.4; img8__hubble 17.1->19.0 / 15.8->16.4; weights__bf16-10mb 30.3->30.3 / 23.3->25.4
- p4j-sq-o2m-mix: owid_co2.uncompressed.feat 91.3->91.3 / 78.7->80.1

Files where an arm's ru_maxrss is above c18's on the same file (decision 2's 'every file' reading; enc / dec MiB, arm vs c18):

- p4j-r9-fast: pdf_337e58bc_digital_govt_ dec 3.4 vs 1.7
- p4j-r9-lite: none
- p4j-r9-mix: pdf_337e58bc_digital_govt_ dec 2.6 vs 1.7
- p4j-r9-aa-fast: pdf_337e58bc_digital_govt_ dec 3.4 vs 1.7
- p4j-sq-o1m-fast: ooffice dec 37.9 vs 37.5; pdf_337e58bc_digital_govt_ dec 3.4 vs 1.7; users_noindex_16k.db dec 32.0 vs 29.7; tar__canterbury dec 19.7 vs 19.3; weights__bf16-10mb dec 28.5 vs 28.5
- p4j-sq-o1mK4-fast: ooffice dec 37.9 vs 37.5; pdf_337e58bc_digital_govt_ dec 3.4 vs 1.7; users_noindex_16k.db dec 32.0 vs 29.7; tar__canterbury dec 19.7 vs 19.3; weights__bf16-10mb dec 28.5 vs 28.5
- p4j-sq-o2m-fast: pdf_337e58bc_digital_govt_ dec 3.4 vs 1.7
- p4j-sq-o1m-lite: none
- p4j-sq-o1mK4-lite: none
- p4j-sq-o1m-mix: pdf_337e58bc_digital_govt_ dec 2.6 vs 1.7
- p4j-sq-o1mK4-mix: pdf_337e58bc_digital_govt_ dec 2.6 vs 1.7
- p4j-sq-o2m-mix: pdf_337e58bc_digital_govt_ dec 2.6 vs 1.7

### mean of the two sessions (29 files, s)

| arm | enc 29 | / c18 | dec 29 | / c18 | enc vs r9 s | dec vs r9 s |
|---|---:|---:|---:|---:|---:|---:|
| p4j-r9-aa-fast | 4.550 | 1.0089 | 3.805 | 1.0764 | -0.035 | +0.045 |
| p4j-r9-fast | 4.585 | 1.0166 | 3.760 | 1.0636 | +0.000 | +0.000 |
| p4j-r9-lite | 3.555 | 0.7882 | 2.210 | 0.6252 | +0.000 | +0.000 |
| p4j-r9-mix | 4.035 | 0.8947 | 2.950 | 0.8345 | +0.000 | +0.000 |
| p4j-sq-o1m-fast | 3.925 | 0.8703 | 2.790 | 0.7893 | -0.660 | -0.970 |
| p4j-sq-o1m-lite | 3.175 | 0.7040 | 1.685 | 0.4767 | -0.380 | -0.525 |
| p4j-sq-o1m-mix | 3.570 | 0.7916 | 2.215 | 0.6266 | -0.465 | -0.735 |
| p4j-sq-o1mK4-fast | 3.910 | 0.8670 | 2.770 | 0.7836 | -0.675 | -0.990 |
| p4j-sq-o1mK4-lite | 3.180 | 0.7051 | 1.685 | 0.4767 | -0.375 | -0.525 |
| p4j-sq-o1mK4-mix | 3.550 | 0.7871 | 2.190 | 0.6195 | -0.485 | -0.760 |
| p4j-sq-o2m-fast | 4.170 | 0.9246 | 3.165 | 0.8953 | -0.415 | -0.595 |
| p4j-sq-o2m-mix | 3.785 | 0.8392 | 2.525 | 0.7143 | -0.250 | -0.425 |
| c18 | 4.510 | 1 | 3.535 | 1 | | |
