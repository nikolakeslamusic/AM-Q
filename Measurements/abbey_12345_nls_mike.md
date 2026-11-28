# Abbey 12345 — referans: Waves NLS Buss, MIKE modu, sadece DRIVE (kırmızı) knob

PluginDoctor Harmonic Analysis, 117.2 Hz, test seviyesi -17.26 dBFS.

| DRIVE | H2 dBc | H3 dBc | H4 dBc | H5 dBc | THD dB | Çıkış temel |
|------:|------:|------:|------:|------:|------:|------:|
| ~0  | -83.0 | -74.0 | -92.0 | -100.5 | -72.9 | -17.5 dBFS |
| ~3  | -77.3 | -68.3 | -85.0 | -95.0  | -67.1 | |
| ~6  | -71.8 | -62.0 | -78.8 | -89.0  | -61.0 | |
| ~9  | -64.1 | -54.7 | -72.2 | -81.6  | -53.9 | |
| 12  | -53.9 | -45.3 | -63.7 | -70.1  | -44.3 | -11.5 dBFS |

## AMK EQ uyumu (offline, 117 Hz ve 1 kHz aynı)
Eğri: f(x)= x + ao·sign(x)|x|^p + ae|x|^p, p=3.4, ao=0.0873578, ae=0.0164929, |x|>1.5 doğrusal. Seviye kompanzasyonu yok (input gain gibi).

| AMK Drive | 0 | 3 | 6 | 9 | 10 |
|---|---|---|---|---|---|
| THD dB | -73.4 | -66.2 | -59.0 | -51.9 | -49.5 |

H3 baskın, H2 ~9 dB altında (NLS ile aynı karakter).
