# Faz 11 raporu — Yönlendirme arayüzü

- **Tarih:** 2026-12-17
- **Kararlar:** [ADR 0012](../kararlar/0012-faz11-yonlendirme.md)
- **Plan:** [docs/superpowers/plans/2026-12-16-faz11-yonlendirme.md](../superpowers/plans/2026-12-16-faz11-yonlendirme.md)
- **Kullanım:** [app/README.md](../../app/README.md) ("Video tekrarı"),
  [vision/README.md](../../vision/README.md) ("Sentetik oyun videosu")

## Kabul kriterleri

Plan, kriteri Okey bilmeyen 5 kullanıcıyla ister. Kullanıcının taş takımı ve ıstakası yok. Bu
yüzden ADR 0012 §5'teki ölçülebilir vekiller kullanıldı.

| Kriter | Hedef | Sonuç | Durum |
|---|---|---|---|
| 5 kullanıcı oyunu tamamlar, yanlış uygulama ≤ %2 | ölçüm | yapılmadı (takım yok) | ⏳ |
| Vekil: yanlış vurgu (sentetik test seti, 133 atış) | ≤ %2 | **%0** (iki kullanıcı varsayımında da) | ✅ |
| Telefonda video tekrarı: çökme yok | 0 çökme | 2 videonun ikisi de sonuna kadar oynadı, çökme 0 | ✅ |
| Telefonda tekrar: bant görünür | evet | bant sırayı izledi ("Bekle — sıra Sağ'da", "… Karşı'da") | ✅ |
| Telefonda tekrar: vurgular görünür | evet | **görülmedi**: sorular cevaplanmadığı için olaylar bekledi, vurgu kapısı kapalı kaldı (aşağıda) | ❌ |
| Telefonda kare işleme süresi | kaydedilir | **~158 ms/kare** (1.006 kare 159 sn; video çözme dahil) | ✅ |

Özet:
- Uygulama yanlış taşı hiç vurgulamadı: 133 atışın hiçbirinde vurgu yanlış taşa düşmedi. Emin
  değilse çizmiyor.
- Vurgunun çıkma oranı kullanıcının soruları cevaplamasına bağlı:
  - Her soruyu 3 sn içinde cevaplayan kullanıcıda atışların **%88,7**'sinde doğru taş vurgulandı.
  - Hiç cevaplamayan kullanıcıda bu oran **%38,4**.
- Telefonda video tekrarı uçtan uca çalıştı: kurulum, okuma, oyun, video sonu. Vurgu ve oklar
  telefonda görülmedi, çünkü test sırasında soruları cevaplamadım.

## Yapılanlar

**Yönlendirme mantığı (`app/src/guide/`, Node testli):**

| Modül | İşi |
|---|---|
| `guide.ts` | Motor kararı ve oyun durumundan tek talimat (`bekle`, `cek`, `al`, `at`, `bitir`, `goster`, `bitti`), bant metni ve tonu |
| `targets.ts` | Talimatın kamera üstündeki hedefi; güven ≥ 0,99, sorulmamış iz, ıstakada 15 (atış) / 14 (çekiş) taş kapıları |
| `rackMoves.ts` | Fiziksel ıstakayı motorun dizilimine getiren en çok 3 taşıma (LCS); tek okuma bile uyuşmazsa öneri yok |

**Arayüz:**
- Bant (`GuideBanner`): renk ve simgeyle tek satır talimat. Kendi sıram gelince 150 ms titreşim.
- Karar kartında "Neden?": gerekçe, alternatifler ve karar süresi varsayılan kapalı.
- Kamera üstü vurgu (`GuideOverlay`): atılacak ve alınacak taşa yanıp sönen çerçeve, desteye ok,
  ıstakada numaralı taşıma okları.
- Ekranda fiziksel ıstaka (`PhysicalRack`): taşınacak taşlar numaralı, hedef yer "↓n".
- Durum çipleri: el kadrajda, algı (soru sayısı), kaynak (kamera ya da video), bölgeler.
- Ayarlar: büyük yazı, titreşim.

**Video tekrarı:**
- Kamera yerine telefondaki sentetik bir oyun videosu oynatılır. Algı, takip ve yönlendirme
  canlıdaki gibi çalışır.
- Kotlin: `MediaMetadataRetriever.getFramesAtIndex`, 16'lık kümeler. Kare zamanı = kare sırası ×
  kare süresi.
- Kurulum ekranında video, oyunun başladığı karede durur. Oyun ekranında kaldığı yerden sürer.

**Ölçüm:**
- `vision/synth/gamevideo.py` her ıstaka değişiminde yuvaların taşını ve merkezini `truth.json`'a
  yazar (`rack_truth`).
- Mevcut setlere `python -m vision.synth.racktruth` ile eklenir; algıyı yeniden koşmak gerekmez.
- `app/scripts/eval-guide.ts` vurgu isabetini uygulamanın koduyla ölçer.

## Sonuçlar

### Vurgu isabeti

Her benim atışımdan önce, el kadraja girmeden önceki son karede ölçüldü:
- **İsabet:** vurgulanan kutu o anda gerçekten atılacak taşın yuvasında.
- **Yanlış:** başka bir taşın yuvasında.
- **Çekimser:** vurgu bilerek çizilmedi.

Sorular ve bekleyen olaylar uygulamadaki gibi `ReviewQueue`'dan geçer.

| Set | Atış | Kullanıcı | İsabet | Yanlış | Çekimser |
|---|---:|---|---:|---:|---:|
| Test (tohum 1) | 133 | cevapsız | %38,35 | %0 | %61,65 |
| Test (tohum 1) | 133 | cevaplı (3 sn) | **%88,72** | **%0** | %11,28 |
| Geliştirme (tohum 0) | 136 | cevapsız | %24,26 | %0 | %75,74 |
| Geliştirme (tohum 0) | 136 | cevaplı (3 sn) | %86,76 | %0 | %13,24 |

Test setinde çekimserliğin nedenleri:

| Neden | Cevapsız | Cevaplı |
|---|---:|---:|
| Olay onay bekliyor | 77 | 9 |
| Taş sorulu | 3 | 2 |
| Görünmüyor | 1 | 2 |
| Düşük güven | 1 | 2 |

### Telefonda video tekrarı (Poco X6 Pro, release derlemesi)

| Video | Süre | Sonuç |
|---|---|---|
| `oyun-01-000` | ~2 dk | Okuma doğru (15 taş, gösterge kırmızı 2). Başlayan "Ben" önceden seçili geldi. Bant ve çipler doğru. Kutular kareye oturdu. Video sonuna kadar oynadı. 4 soruya "Doğru" dendi. |
| `oyun-01-001` | 159 sn | 1.006 kare, ~158 ms/kare. Çökme yok. Video sonunda 6 soru, 71 olay bekliyordu. |

## Bulgular

1. **Cevaplanmayan soru oyunu durduruyor.**
   - Faz 10 kuralı: düşük güvenli taşın olayı, kullanıcı cevaplayana kadar bekler. Sıra bozulmasın
     diye arkasındaki olaylar da bekler.
   - Olay beklerken oyun durumu eskidir. Faz 11 bu durumda yanlış taşı göstermemek için vurgu
     çizmez; bant da eski sırada kalır.
   - Telefonda iki videoda da bu oldu: bant "Bekle — sıra Karşı'da"da kaldı, video sonunda 68 ve
     71 olay bekliyordu.
   - İlk ölçüm betiği bu kapıyı modellemiyordu ve cevapsız kullanıcıda %82,7 isabet gösteriyordu.
     Betik düzeltildi; gerçekçi sayı %38,4.
   - **Sonuç:** kamerayla oyunda kullanıcı soruları cevaplamak zorunda. Soru sayısını düşürmek
     (daha iyi sınıflandırıcı, Faz 8 gerçek veri) yönlendirmenin de önündeki ana iş.
2. **Sorular sık ve bazıları yanlış tahmin.** `oyun-01-000`'da bir dakikada 9 soru birikti. Bazıları
   ıstakada olmayan bir taşı soruyordu (ör. "siyah 10" — sarı 10'un yanlış okuması). Bu durumlar
   için "Düzelt" var; yine de kullanıcıya yük.
3. **Soru eki düzeltildi.** "Bu taş siyah 2 mı?" yerine sayının okunuşuna göre "2 mi", "3 mü",
   "9 mu", "6 mı" (`tileQuestion`). Faz 10'dan kalmaydı.
4. **adb ile kopyalanan tekrar klasörlerini uygulama göremiyordu.**
   - `adb push`'un oluşturduğu klasörlerin sahibi `shell`, izni `drwxrws---`.
   - Uygulama içine giremiyor; liste boş görünüyordu.
   - Kopyaladıktan sonra `chmod -R a+rwX` gerekiyor. README'ye yazıldı.
5. **Kurulum ekranında "Video tekrarı" düğmesi kaydırmadan görünmüyor.** Küçük, açık bırakıldı.
6. **Yerel denetimde bir Python testi düşüyor:** `test_svgfaces.py::test_edge_renders_…`.
   - Edge başsız modda ekran görüntüsü üretmiyor; bilgisayarda Edge 158'den 159'a güncelleniyor.
   - Kod Faz 8'den beri değişmedi. CI'da Edge olmadığı için test orada atlanır.
   - Diğer 444 test geçti.

## Gözden geçirme

Bütün dal bir kez bağımsız gözden geçirildi (opus). Önemli bulunanlar düzeltildi; her birine önce
başarısız olan bir test yazıldı.

| # | Bulgu | Sonuç |
|---|---|---|
| 1 | Tekrarda vurgular dikeyde kayık (panel 4:3 sanılıyordu) | `panelHeight` ile düzeltildi |
| 2 | Eski talimat, aynı taşın ikinci kopyasını gösterebiliyordu | Istaka sayısı kapısı ve olay bekleme kapısı |
| 3 | Taşıma okları yanlış okunmuş taşı gösterebiliyordu | Uyuşmazlık eşiği 0; düşük güvenli ya da sorulu taşta ok yok |
| 4 | Eski tekrar döngüsünün gecikmiş kareleri | Kuşak numarasıyla kapılandı |
| 10 | "Başa koy" oku yanlış kata gidebiliyordu | Okuma sırasındaki ilk iz |
| 11 | Ölçümde yuva eşleşmesi gevşek | En yakın yuva |

Ertelenen küçükler:
- **#5:** 1080p videoda bellek hatası yakalanmıyor. Bizim videolar 640×480.
- **#6:** Kamera izni yoksa tekrar ekranına girilemiyor.
- **#7:** Motor hatasında bant "Hesaplanıyor…" der.
- **#8:** Video bitince vurgu son hâlinde kalır.
- **#9:** Kare başına birkaç yeniden çizim (pil, ısı).

## Bilinen sınırlar ve açık işler

- **5 kullanıcı kriteri** ve gerçek taşla deneme (takım yok).
- Vurgu ve oklar telefonda gözle görülmedi. Bunun için tekrarda soruları doğru cevaplamak gerekir.
  Masaüstü ölçümü (cevaplı, %88,7) bu yolu kapsıyor.
- Karşı oyuncunun eli dedektörde görünmüyor (Faz 10 bulgusu). Hâlâ açık.
- İkinci ekran ve iOS ertelendi (ADR 0012).
- Telefonda kare süresi ~158 ms. Faz 9 hedefi 60 ms.
