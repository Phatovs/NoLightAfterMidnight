# No Light After Midnight: ada haritası durumu (22.12.2026)

Unreal Engine 5.8 projesi. Ana level: `/Game/IslandBlockout/V4/L_Island_V4_Temiz`

## Kurulum
1. GitHub Desktop ile repoyu aç, **Esat** dalına geç ve Fetch / Pull yap (yaklaşık 2,3 GB). Sitedeki "Download ZIP"i kullanma, büyük dosyalar eksik gelebilir.
2. `NoLightAfterMidnight.uproject` dosyasını aç. `FPSAnimTest` eklentisi yeni; Unreal derlemek isterse **Yes** de (Visual Studio 2022, C++ oyun geliştirme gerekir).
3. Aşağıdaki levellerden birini aç.

| Level | Ne için |
|---|---|
| `IslandBlockout/V4/L_Island_V4_Temiz` | Oyun leveli (gece). Yeni işler buraya. |
| `IslandBlockout/V4/L_Island_V4_Gunduz` | Aydınlık kopya, haritayı incelemek için |
| `IslandBlockout/V4/L_Island_V4_Notlu` | Etiketli kopya: rotalar, kamera açıları, düşman ve eşya noktaları |

## Biten
- Ada arazisi, uçurum, patikalar, oyuncu sınırları
- Bekçi evi: dış duvar, kapı, pencere, mobilya, mutfak, ofis
- Deniz feneri: sarmal merdiven ve ışık odası
- İskele, uçurum merdiveni, depo, vinç, kayık, odunluk, yıkık kulübe, kuyu, jeneratör alanı
- 8 güvenlik kamerası, sokak lambaları ve savunma ışıklarının yerleşimi
- Gerçek ladin ormanı (Project Nature, Fab), çim, çalı ve genç ağaçlar
- Yürüme testi: ana rotaların hepsi yürünebiliyor (22.12.2026)

## Eksik: harita ve görsel
- [ ] **Gece ışığı çok karanlık.** Ev dışı, iskele ve merdiven zor seçiliyor; ayarlanacak.
- [ ] Uçurum kayaları fazla koyu ve düz görünüyor.
- [ ] Performans yalnız RTX 4080 Laptop'ta, 5 sabit bakışta ölçüldü (1080p, yaklaşık 95 FPS). Daha zayıf bilgisayarda denenmedi.
- [ ] Fenerin ormana bakan ışığı birkaç ağacı bembeyaz yapıyor.

## Eksik: oynanış
Kamera ekranı, güç/yakıt, fener pili, Boğulmuş ve jump scare **kod olarak `FPSAnimTest` eklentisinde var** (çalıştığı demo leveli Esat'ta, bu repoda yok), ada leveline **henüz yerleştirilmedi**.

- [ ] Demo sistemlerini adaya taşımak: jeneratör gücü, CCTV masası, şarj istasyonu, benzin bidonu, Boğulmuş
- [ ] Kapı açma/kapama (kapılar şu an açık duruyor; `Kapi` etiketli)
- [ ] Gaz lambası ve sobayı oyuncunun yakması (ışıklar hazır, kapalı; `YakilabilirLamba` etiketli)
- [ ] Eşya toplama ve not okuma (`ESYA_*` yerleri hazır)
- [ ] Saklanma (`SAKLANMA_*` yerleri hazır)
- [ ] Sigorta, fener mekanizması ve Mimic (yalnız yerleri işaretli)
- [ ] Fener ışığının dönmesi
- [ ] Düşman yapay zekâsı için navmesh (editörde Build > Build Paths)
- [ ] Ses ve müzik
- [ ] Ölüm, kayıt ve menü

## Dikkat
- Level, Esat'taki üretim betikleriyle kuruluyor (repoda yok). V4 levellerinde elle değişiklik yapmadan önce Esat'a haber ver, yoksa yeniden kurulunca silinir.
- `.umap` ve `.uasset` dosyaları birleştirilemez. Aynı levelde aynı anda tek kişi çalışsın.
- Repo **private** kalsın: içinde herkese açık paylaşılamayacak lisanslı asset olabilir.

Ekran görüntüleri bu klasörde: `harita_tanitim.png`, `ada_inceleme.png`, `ada_gece.png`
