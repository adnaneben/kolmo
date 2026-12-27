### pw-p4j-sq-T4.tsv (30 files)

| arm | bytes (30) | enc 30 s | vs r9 | enc / c18 | dec 30 s | vs r9 | dec / c18 | enc 29 s | vs r9 | / c18 | dec 29 s | vs r9 | / c18 | max enc / dec RSS MiB |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| p4j-r9-fast | 76,579,400 | 4.360 | - | 0.9316 | 3.690 | - | 0.9510 | 4.350 | - | 1.0023 | 3.690 | - | 1.0603 | 230.5 / 165.3 |
| p4j-r9-lite | 78,524,113 | 3.460 | - | 0.7393 | 2.120 | - | 0.5464 | 3.450 | - | 0.7949 | 2.120 | - | 0.6092 | 142.8 / 123.4 |
| p4j-r9-mix | 77,191,058 | 3.900 | - | 0.8333 | 2.850 | - | 0.7345 | 3.890 | - | 0.8963 | 2.850 | - | 0.8190 | 230.6 / 163.7 |
| p4j-r9-aa-fast | 76,579,400 | 4.360 | +0.00% | 0.9316 | 3.690 | +0.00% | 0.9510 | 4.350 | +0.00% | 1.0023 | 3.690 | +0.00% | 1.0603 | 230.5 / 165.4 |
| p4j-sq-o1m-fast | 76,605,102 | 3.760 | -13.76% | 0.8034 | 2.700 | -26.83% | 0.6959 | 3.750 | -13.79% | 0.8641 | 2.700 | -26.83% | 0.7759 | 230.5 / 165.4 |
| p4j-sq-o1mK4-fast | 76,603,564 | 3.730 | -14.45% | 0.7970 | 2.680 | -27.37% | 0.6907 | 3.720 | -14.48% | 0.8571 | 2.680 | -27.37% | 0.7701 | 230.5 / 165.4 |
| p4j-sq-o2m-fast | 76,588,622 | 3.960 | -9.17% | 0.8462 | 3.060 | -17.07% | 0.7887 | 3.950 | -9.20% | 0.9101 | 3.060 | -17.07% | 0.8793 | 230.5 / 165.3 |
| p4j-sq-o1m-lite | 78,553,869 | 3.060 | -11.56% | 0.6538 | 1.630 | -23.11% | 0.4201 | 3.050 | -11.59% | 0.7028 | 1.630 | -23.11% | 0.4684 | 142.8 / 123.5 |
| p4j-sq-o1mK4-lite | 78,551,769 | 3.050 | -11.85% | 0.6517 | 1.620 | -23.58% | 0.4175 | 3.040 | -11.88% | 0.7005 | 1.620 | -23.58% | 0.4655 | 142.8 / 123.4 |
| p4j-sq-o1m-mix | 77,180,006 | 3.410 | -12.56% | 0.7286 | 2.160 | -24.21% | 0.5567 | 3.400 | -12.60% | 0.7834 | 2.160 | -24.21% | 0.6207 | 230.6 / 163.7 |
| p4j-sq-o1mK4-mix | 77,178,940 | 3.430 | -12.05% | 0.7329 | 2.140 | -24.91% | 0.5515 | 3.420 | -12.08% | 0.7880 | 2.140 | -24.91% | 0.6149 | 230.6 / 163.7 |
| p4j-sq-o2m-mix | 77,172,140 | 3.590 | -7.95% | 0.7671 | 2.410 | -15.44% | 0.6211 | 3.580 | -7.97% | 0.8249 | 2.410 | -15.44% | 0.6925 | 230.6 / 163.7 |
| c18 | 77,450,761 | 4.680 | - | 1.0000 | 3.880 | - | 1.0000 | 4.340 | - | 1.0000 | 3.480 | - | 1.0000 | 323.9 / 231.5 |

- verdict p4j-sq-o1m-fast: 29-file 4T enc 3.750 s = 0.8641 x c18 (<= 0.985), dec 2.700 s = 0.7759 x c18 (<= 0.985); gain vs p4j-r9 fast enc 0.600 s (bar 0.26: met), dec 0.990 s (bar 0.21: met)
- verdict p4j-sq-o1mK4-fast: 29-file 4T enc 3.720 s = 0.8571 x c18 (<= 0.985), dec 2.680 s = 0.7701 x c18 (<= 0.985); gain vs p4j-r9 fast enc 0.630 s (bar 0.26: met), dec 1.010 s (bar 0.21: met)
- verdict p4j-sq-o2m-fast: 29-file 4T enc 3.950 s = 0.9101 x c18 (<= 0.985), dec 3.060 s = 0.8793 x c18 (<= 0.985); gain vs p4j-r9 fast enc 0.400 s (bar 0.26: met), dec 0.630 s (bar 0.21: met)
- K4 rule lite: K4 vs plain 1 MiB, 30 files: enc -0.33%, dec -0.61%, bytes -2100
- K4 rule mix: K4 vs plain 1 MiB, 30 files: enc +0.59%, dec -0.93%, bytes -1066
- K4 rule fast: K4 vs plain 1 MiB, 30 files: enc -0.80%, dec -0.74%, bytes -1538

Files whose ru_maxrss moves by more than 1 MiB against p4j-r9 (same preset; enc / dec MiB):

- p4j-r9-aa-fast: none
- p4j-sq-o1m-fast: loghub_all.log 18.8->19.1 / 17.7->18.9; ooffice 35.8->35.8 / 33.4->37.9; owid_co2.uncompressed.feat 91.3->91.3 / 80.2->83.2; owid_energy.snappy_v2_nodi 21.3->21.3 / 18.3->19.8; sys_69071005_AppleGothic.t 93.5->93.5 / 79.8->81.3; owid_co2.db 104.6->104.6 / 88.4->89.8; users_noindex_16k.db 30.2->35.8 / 27.6->32.0; exe__ooffice-x86 25.1->31.5 / 24.1->28.5; img8__hubble 17.1->20.5 / 16.5->17.9; tar__canterbury 17.0->17.0 / 18.2->19.7; weights__bf16-10mb 30.3->32.6 / 24.1->28.5
- p4j-sq-o1mK4-fast: loghub_all.log 18.8->19.1 / 17.7->18.9; ooffice 35.8->35.8 / 33.4->37.9; owid_co2.uncompressed.feat 91.3->91.3 / 80.2->83.2; owid_energy.snappy_v2_nodi 21.3->21.3 / 18.3->19.8; sys_69071005_AppleGothic.t 93.5->93.5 / 79.8->81.3; owid_co2.db 104.6->104.6 / 88.4->89.9; users_noindex_16k.db 30.2->35.8 / 27.6->32.0; exe__ooffice-x86 25.1->31.5 / 24.1->28.6; img8__hubble 17.1->20.5 / 16.5->17.9; tar__canterbury 17.0->17.0 / 18.2->19.7; weights__bf16-10mb 30.3->32.6 / 24.1->28.5
- p4j-sq-o2m-fast: ooffice 35.8->35.8 / 33.4->35.0; owid_co2.uncompressed.feat 91.3->91.3 / 80.2->83.2; sys_69071005_AppleGothic.t 93.5->93.5 / 79.8->81.2; owid_co2.db 104.6->104.6 / 88.4->89.9; users_noindex_16k.db 30.2->30.2 / 27.6->29.1; exe__ooffice-x86 25.1->25.1 / 24.1->25.6; weights__bf16-10mb 30.3->30.3 / 24.1->25.6
- p4j-sq-o1m-lite: ooffice 35.8->35.8 / 32.7->34.8; owid_co2.uncompressed.feat 91.3->91.3 / 78.6->80.1; users_noindex_16k.db 30.2->32.5 / 26.8->28.9; exe__ooffice-x86 25.1->28.3 / 23.3->25.4; img8__hubble 17.1->19.0 / 15.7->16.4; weights__bf16-10mb 30.3->30.3 / 23.3->25.4
- p4j-sq-o1mK4-lite: ooffice 35.8->35.8 / 32.7->34.8; owid_co2.uncompressed.feat 91.3->91.3 / 78.6->80.1; users_noindex_16k.db 30.2->32.5 / 26.8->28.9; exe__ooffice-x86 25.1->28.3 / 23.3->25.4; img8__hubble 17.1->18.9 / 15.7->16.5; weights__bf16-10mb 30.3->30.3 / 23.3->25.4
- p4j-sq-o1m-mix: ooffice 35.8->35.8 / 32.7->34.8; owid_co2.uncompressed.feat 91.3->91.3 / 78.7->80.1; users_noindex_16k.db 30.2->32.5 / 26.8->28.9; exe__ooffice-x86 25.1->28.3 / 23.3->25.4; img8__hubble 17.1->19.0 / 15.7->16.4; weights__bf16-10mb 30.3->30.3 / 23.3->25.4
- p4j-sq-o1mK4-mix: ooffice 35.8->35.8 / 32.7->34.8; owid_co2.uncompressed.feat 91.3->91.3 / 78.7->80.1; users_noindex_16k.db 30.2->32.5 / 26.8->28.9; exe__ooffice-x86 25.1->28.3 / 23.3->25.4; img8__hubble 17.1->18.9 / 15.7->16.4; weights__bf16-10mb 30.3->30.3 / 23.3->25.4
- p4j-sq-o2m-mix: owid_co2.uncompressed.feat 91.3->91.3 / 78.7->80.1

Files where an arm's ru_maxrss is above c18's on the same file (decision 2's 'every file' reading; enc / dec MiB, arm vs c18):

- p4j-r9-fast: pdf_337e58bc_digital_govt_ dec 3.4 vs 1.7
- p4j-r9-lite: none
- p4j-r9-mix: pdf_337e58bc_digital_govt_ dec 2.6 vs 1.7
- p4j-r9-aa-fast: pdf_337e58bc_digital_govt_ dec 3.4 vs 1.7
- p4j-sq-o1m-fast: ooffice dec 37.9 vs 37.6; pdf_337e58bc_digital_govt_ dec 3.4 vs 1.7; users_noindex_16k.db dec 32.0 vs 29.7; tar__canterbury dec 19.7 vs 19.3; weights__bf16-10mb dec 28.5 vs 28.5
- p4j-sq-o1mK4-fast: ooffice dec 37.9 vs 37.6; pdf_337e58bc_digital_govt_ dec 3.4 vs 1.7; users_noindex_16k.db dec 32.0 vs 29.7; tar__canterbury dec 19.7 vs 19.3; weights__bf16-10mb dec 28.5 vs 28.5
- p4j-sq-o2m-fast: pdf_337e58bc_digital_govt_ dec 3.4 vs 1.7
- p4j-sq-o1m-lite: none
- p4j-sq-o1mK4-lite: none
- p4j-sq-o1m-mix: pdf_337e58bc_digital_govt_ dec 2.6 vs 1.7
- p4j-sq-o1mK4-mix: pdf_337e58bc_digital_govt_ dec 2.6 vs 1.7
- p4j-sq-o2m-mix: pdf_337e58bc_digital_govt_ dec 2.6 vs 1.7

### pw-p4j-sq-T4-rev.tsv (30 files)

| arm | bytes (30) | enc 30 s | vs r9 | enc / c18 | dec 30 s | vs r9 | dec / c18 | enc 29 s | vs r9 | / c18 | dec 29 s | vs r9 | / c18 | max enc / dec RSS MiB |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| p4j-r9-fast | 76,579,400 | 4.980 | - | 0.8752 | 4.090 | - | 0.9692 | 4.970 | - | 0.9325 | 4.090 | - | 1.0820 | 230.6 / 165.4 |
| p4j-r9-lite | 78,524,113 | 4.040 | - | 0.7100 | 2.420 | - | 0.5735 | 4.030 | - | 0.7561 | 2.420 | - | 0.6402 | 142.8 / 123.4 |
| p4j-r9-mix | 77,191,058 | 4.440 | - | 0.7803 | 3.170 | - | 0.7512 | 4.430 | - | 0.8311 | 3.170 | - | 0.8386 | 230.7 / 163.8 |
| p4j-r9-aa-fast | 76,579,400 | 4.990 | +0.20% | 0.8770 | 4.070 | -0.49% | 0.9645 | 4.980 | +0.20% | 0.9343 | 4.070 | -0.49% | 1.0767 | 230.6 / 165.4 |
| p4j-sq-o1m-fast | 76,605,102 | 4.380 | -12.05% | 0.7698 | 3.100 | -24.21% | 0.7346 | 4.370 | -12.07% | 0.8199 | 3.100 | -24.21% | 0.8201 | 230.6 / 165.4 |
| p4j-sq-o1mK4-fast | 76,603,564 | 4.350 | -12.65% | 0.7645 | 3.080 | -24.69% | 0.7299 | 4.340 | -12.68% | 0.8143 | 3.080 | -24.69% | 0.8148 | 230.6 / 165.4 |
| p4j-sq-o2m-fast | 76,588,622 | 4.600 | -7.63% | 0.8084 | 3.440 | -15.89% | 0.8152 | 4.590 | -7.65% | 0.8612 | 3.440 | -15.89% | 0.9101 | 230.6 / 165.3 |
| p4j-sq-o1m-lite | 78,553,869 | 3.660 | -9.41% | 0.6432 | 1.880 | -22.31% | 0.4455 | 3.650 | -9.43% | 0.6848 | 1.880 | -22.31% | 0.4974 | 142.8 / 123.4 |
| p4j-sq-o1mK4-lite | 78,551,769 | 3.680 | -8.91% | 0.6467 | 1.850 | -23.55% | 0.4384 | 3.670 | -8.93% | 0.6886 | 1.850 | -23.55% | 0.4894 | 142.8 / 123.4 |
| p4j-sq-o1m-mix | 77,180,006 | 3.980 | -10.36% | 0.6995 | 2.440 | -23.03% | 0.5782 | 3.970 | -10.38% | 0.7448 | 2.440 | -23.03% | 0.6455 | 230.6 / 163.7 |
| p4j-sq-o1mK4-mix | 77,178,940 | 3.960 | -10.81% | 0.6960 | 2.460 | -22.40% | 0.5829 | 3.950 | -10.84% | 0.7411 | 2.460 | -22.40% | 0.6508 | 230.6 / 163.7 |
| p4j-sq-o2m-mix | 77,172,140 | 4.180 | -5.86% | 0.7346 | 2.730 | -13.88% | 0.6469 | 4.170 | -5.87% | 0.7824 | 2.730 | -13.88% | 0.7222 | 230.6 / 163.7 |
| c18 | 77,450,761 | 5.690 | - | 1.0000 | 4.220 | - | 1.0000 | 5.330 | - | 1.0000 | 3.780 | - | 1.0000 | 323.9 / 231.4 |

- verdict p4j-sq-o1m-fast: 29-file 4T enc 4.370 s = 0.8199 x c18 (<= 0.985), dec 3.100 s = 0.8201 x c18 (<= 0.985); gain vs p4j-r9 fast enc 0.600 s (bar 0.26: met), dec 0.990 s (bar 0.21: met)
- verdict p4j-sq-o1mK4-fast: 29-file 4T enc 4.340 s = 0.8143 x c18 (<= 0.985), dec 3.080 s = 0.8148 x c18 (<= 0.985); gain vs p4j-r9 fast enc 0.630 s (bar 0.26: met), dec 1.010 s (bar 0.21: met)
- verdict p4j-sq-o2m-fast: 29-file 4T enc 4.590 s = 0.8612 x c18 (<= 0.985), dec 3.440 s = 0.9101 x c18 (<= 0.985); gain vs p4j-r9 fast enc 0.380 s (bar 0.26: met), dec 0.650 s (bar 0.21: met)
- K4 rule lite: K4 vs plain 1 MiB, 30 files: enc +0.55%, dec -1.60%, bytes -2100
- K4 rule mix: K4 vs plain 1 MiB, 30 files: enc -0.50%, dec +0.82%, bytes -1066
- K4 rule fast: K4 vs plain 1 MiB, 30 files: enc -0.68%, dec -0.65%, bytes -1538

Files whose ru_maxrss moves by more than 1 MiB against p4j-r9 (same preset; enc / dec MiB):

- p4j-r9-aa-fast: tar__canterbury 17.0->18.1 / 18.1->18.1
- p4j-sq-o1m-fast: loghub_all.log 18.8->19.1 / 17.8->18.9; ooffice 35.8->35.8 / 33.4->37.9; owid_co2.uncompressed.feat 91.3->91.3 / 80.2->83.2; owid_energy.snappy_v2_nodi 21.3->21.3 / 18.3->19.8; sys_69071005_AppleGothic.t 93.5->93.5 / 79.9->81.4; owid_co2.db 104.6->104.6 / 88.5->89.9; users_noindex_16k.db 30.2->35.8 / 27.6->32.1; exe__ooffice-x86 25.1->31.5 / 24.1->28.5; img8__hubble 17.1->20.5 / 16.6->18.0; tar__canterbury 17.0->17.0 / 18.1->19.6; weights__bf16-10mb 30.3->32.6 / 24.0->28.5
- p4j-sq-o1mK4-fast: loghub_all.log 18.8->19.1 / 17.8->18.9; ooffice 35.8->35.8 / 33.4->37.8; owid_co2.uncompressed.feat 91.3->91.3 / 80.2->83.2; owid_energy.snappy_v2_nodi 21.3->21.3 / 18.3->19.7; sys_69071005_AppleGothic.t 93.5->93.5 / 79.9->81.3; owid_co2.db 104.6->104.6 / 88.5->89.9; users_noindex_16k.db 30.2->35.8 / 27.6->32.1; exe__ooffice-x86 25.1->31.5 / 24.1->28.5; img8__hubble 17.1->20.5 / 16.6->18.0; tar__canterbury 17.0->17.0 / 18.1->19.5; weights__bf16-10mb 30.3->32.6 / 24.0->28.5
- p4j-sq-o2m-fast: ooffice 35.8->35.8 / 33.4->35.0; owid_co2.uncompressed.feat 91.3->91.3 / 80.2->83.2; sys_69071005_AppleGothic.t 93.5->93.5 / 79.9->81.4; owid_co2.db 104.6->104.6 / 88.5->90.0; users_noindex_16k.db 30.2->30.2 / 27.6->29.1; exe__ooffice-x86 25.1->25.1 / 24.1->25.5; weights__bf16-10mb 30.3->30.3 / 24.0->25.5
- p4j-sq-o1m-lite: ooffice 35.8->35.8 / 32.6->34.8; owid_co2.uncompressed.feat 91.3->91.3 / 78.6->80.0; users_noindex_16k.db 30.2->32.5 / 26.9->29.0; exe__ooffice-x86 25.1->28.3 / 23.2->25.3; img8__hubble 17.1->19.0 / 15.8->16.5; weights__bf16-10mb 30.3->30.3 / 23.2->25.3
- p4j-sq-o1mK4-lite: ooffice 35.8->35.8 / 32.6->34.8; owid_co2.uncompressed.feat 91.3->91.3 / 78.6->80.0; users_noindex_16k.db 30.2->32.5 / 26.9->29.0; exe__ooffice-x86 25.1->28.3 / 23.2->25.3; img8__hubble 17.1->18.9 / 15.8->16.5; weights__bf16-10mb 30.3->30.3 / 23.2->25.4
- p4j-sq-o1m-mix: ooffice 35.8->35.8 / 32.6->34.8; owid_co2.uncompressed.feat 91.3->91.4 / 78.7->80.1; users_noindex_16k.db 30.2->32.5 / 26.8->29.0; exe__ooffice-x86 25.1->28.3 / 23.2->25.3; img8__hubble 17.1->19.0 / 15.8->16.5; weights__bf16-10mb 30.3->30.3 / 23.2->25.4
- p4j-sq-o1mK4-mix: ooffice 35.8->35.8 / 32.6->34.7; owid_co2.uncompressed.feat 91.3->91.4 / 78.7->80.0; users_noindex_16k.db 30.2->32.5 / 26.8->29.0; exe__ooffice-x86 25.1->28.3 / 23.2->25.4; img8__hubble 17.1->18.9 / 15.8->16.5; weights__bf16-10mb 30.3->30.3 / 23.2->25.3
- p4j-sq-o2m-mix: owid_co2.uncompressed.feat 91.3->91.3 / 78.7->80.0

Files where an arm's ru_maxrss is above c18's on the same file (decision 2's 'every file' reading; enc / dec MiB, arm vs c18):

- p4j-r9-fast: pdf_337e58bc_digital_govt_ dec 3.4 vs 1.7
- p4j-r9-lite: none
- p4j-r9-mix: pdf_337e58bc_digital_govt_ dec 2.6 vs 1.7
- p4j-r9-aa-fast: pdf_337e58bc_digital_govt_ dec 3.4 vs 1.7
- p4j-sq-o1m-fast: ooffice dec 37.9 vs 37.6; pdf_337e58bc_digital_govt_ dec 3.4 vs 1.7; users_noindex_16k.db dec 32.1 vs 29.8; tar__canterbury dec 19.6 vs 19.3
- p4j-sq-o1mK4-fast: ooffice dec 37.8 vs 37.6; pdf_337e58bc_digital_govt_ dec 3.4 vs 1.7; users_noindex_16k.db dec 32.1 vs 29.8; tar__canterbury dec 19.5 vs 19.3
- p4j-sq-o2m-fast: pdf_337e58bc_digital_govt_ dec 3.4 vs 1.7
- p4j-sq-o1m-lite: none
- p4j-sq-o1mK4-lite: none
- p4j-sq-o1m-mix: pdf_337e58bc_digital_govt_ dec 2.6 vs 1.7
- p4j-sq-o1mK4-mix: pdf_337e58bc_digital_govt_ dec 2.6 vs 1.7
- p4j-sq-o2m-mix: pdf_337e58bc_digital_govt_ dec 2.6 vs 1.7

### mean of the two sessions (29 files, s)

| arm | enc 29 | / c18 | dec 29 | / c18 | enc vs r9 s | dec vs r9 s |
|---|---:|---:|---:|---:|---:|---:|
| p4j-r9-aa-fast | 4.665 | 0.9648 | 3.880 | 1.0689 | +0.005 | -0.010 |
| p4j-r9-fast | 4.660 | 0.9638 | 3.890 | 1.0716 | +0.000 | +0.000 |
| p4j-r9-lite | 3.740 | 0.7735 | 2.270 | 0.6253 | +0.000 | +0.000 |
| p4j-r9-mix | 4.160 | 0.8604 | 3.010 | 0.8292 | +0.000 | +0.000 |
| p4j-sq-o1m-fast | 4.060 | 0.8397 | 2.900 | 0.7989 | -0.600 | -0.990 |
| p4j-sq-o1m-lite | 3.350 | 0.6929 | 1.755 | 0.4835 | -0.390 | -0.515 |
| p4j-sq-o1m-mix | 3.685 | 0.7622 | 2.300 | 0.6336 | -0.475 | -0.710 |
| p4j-sq-o1mK4-fast | 4.030 | 0.8335 | 2.880 | 0.7934 | -0.630 | -1.010 |
| p4j-sq-o1mK4-lite | 3.355 | 0.6939 | 1.735 | 0.4780 | -0.385 | -0.535 |
| p4j-sq-o1mK4-mix | 3.685 | 0.7622 | 2.300 | 0.6336 | -0.475 | -0.710 |
| p4j-sq-o2m-fast | 4.270 | 0.8831 | 3.250 | 0.8953 | -0.390 | -0.640 |
| p4j-sq-o2m-mix | 3.875 | 0.8014 | 2.570 | 0.7080 | -0.285 | -0.440 |
| c18 | 4.835 | 1 | 3.630 | 1 | | |
