# Class A 73 referansı: Waves Scheps 73 (StudioVerse içinde, mono) — PluginDoctor, 28 Kasım 2026

Test: 117 Hz sinüs, -17,26 dBFS. INPUT/OUTPUT fader 0, EQ nötr. Sadece kırmızı PREAMP knob'u değişti.
Not: Scheps 73 çıkış seviyesini sabit tutuyor (preamp kademesi değişince temel ton hep ~-17 dBFS kaldı).
Not: INPUT fader saturasyonu değiştirmiyor (+11 dB'de THD aynı kaldı) → drive = PREAMP knob'u.

| PREAMP konumu | THD | Harmonikler |
|---|---|---|
| LINE +10 | -101 / -105 dB | H2 ~ -103 dBc, H3 ~ -114 dBc |
| LINE 0 (kullanıcının ayarı) | -96,5 dB | H2 -98,5 dBc, H3 -112,5 dBc, H4–H20 arası uzun kuyruk (~-110…-140 dBc, yavaş azalan) |
| bir kademe daha fazla gain (konum tam okunamadı, alt orta) | -46,7 dB | H2 ~ -47 dBc, H3 ~ -62 dBc, tek ve çift harmoniklerden uzun kuyruk |
| MIC 30 civarı | -43,9 dB | benzer, biraz daha fazla |
| MIC 30–40 arası | -41,4 dB | |

Karakter: 2. harmonik baskın (H3'ten ~14–15 dB yüksek), harmonik kuyruğu çok uzun (10 kHz'e kadar). Çıkış seviyesi kompanze.
Eksik: kademelerin hangi dB değerine karşılık geldiği net değil; knob ekran kontrolüyle güvenilir çevrilemedi (Waves knob'u sürüklemede bazen ters yöne gitti). Ölçüm sonunda knob Waves undo ile kullanıcının ayarına (LINE 0) geri alındı.
