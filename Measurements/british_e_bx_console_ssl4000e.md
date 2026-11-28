# British E referansı: bx_console SSL 4000 E (PluginDoctor, 28 Kasım 2026)

Ayarlar: varsayılan kanal (TMT L=1, R=2), IN GAIN 0, EQ / dinamik nötr. Sadece dışarıdan giriş/çıkış ölçümü.

| Ölçüm | Sonuç |
|---|---|
| 117 Hz sinüs, -10.3 dBFS | H2 -84.7 dBc, H3 -67.4 dBc, THD -66.9 dB (~%0,045). Ağırlık 3. harmonikte. Sol/sağ kanal çizgileri biraz farklı. |
| 117 Hz sinüs, +20 dBFS | THD ~ -34 dB (~%2): harmonikler artmak yerine plato yapıyor, sert clip yok |
| 117 Hz sinüs, -50 dBFS | Harmonikler gürültünün altında (THD+N gürültüyle sınırlı) |
| IN GAIN 0, -17.3 dBFS | H2 -91.6, H3 -81.7 dBc, THD -79.7 dB |
| IN GAIN +3 | H2 -89.7, H3 -75.7 dBc, THD -74.7 dB |
| IN GAIN +6 | H2 -86.3, H3 -70.2 dBc, THD -69.0 dB |
| IN GAIN +10 | H2 -81.1, H3 -60.9 dBc, THD -60.9 dB (çıkış ~0,6 dB az → hafif sıkışma) |
| Dynamics (giriş/çıkış) | -70 dBFS ile -6 dBFS arası birebir; 0 dBFS civarı ~0,3–1 dB yumuşak sıkışma (L kanalı biraz daha fazla) |

## AMK EQ'ya uygulanan model (ConsoleDrive SSL)
f(x) = x - a x³ / (1 + b x²) + c x² / (1 + b x²), a = 0.017894, b = 0.095757, c = 0.0003741 (tüm noktalara uyduruldu; her noktada hata ±0,9 dB içinde). 3. harmonik seviyeyle 2 kat dB, 2. harmonik 1 kat dB artıyor → klasik yumuşak saturasyon.

AMK EQ British E, -18 dBFS 1 kHz, Drive'a göre (offline test):

| Drive | THD |
|---|---|
| 0 dB | 0 (bypass) |
| 6 dB | %0,05 |
| 12 dB | %0,20 |
| 18 dB | %0,69 |
| 24 dB | %1,8 |

IN GAIN adımlarını kullanıcı bx_console'da çevirdi; test seviyesi -17,3 dBFS sabit.
