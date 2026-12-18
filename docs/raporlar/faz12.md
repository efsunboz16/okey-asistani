# Faz 12 raporu — Kapanış

- **Tarih:** 2026-12-18
- **Karar:** [ADR 0013](../kararlar/0013-faz12-motor-arka-planda.md)
- **Plan:** [docs/superpowers/plans/2026-12-17-faz12-kapanis.md](../superpowers/plans/2026-12-17-faz12-kapanis.md)

Uygulama kişisel kullanım için bitirildi; mağazaya konmayacak. Bu fazın denemeleri emülatörde ve
yapay oyun videosuyla yapıldı. Son sürüm aynı gün telefona (Poco X6 Pro) kuruldu; orada yalnız video
tekrarının kurulum okuması denendi. **Gerçek taşla hiç denenmedi.**

## Yapılanlar

| İş | Sonuç |
|---|---|
| Karar motoru arka planda | Derin analiz sürerken arayüz artık donmuyor (ölçüm aşağıda) |
| Soru beklerken bant | Eski duruma göre hamle söylemek yerine "Önce aşağıdaki soruyu cevapla" diyor; öneri ve ses susuyor |
| Motor hatası | Bant "Hesaplanıyor…"da takılmıyor, hatayı söylüyor |
| Derin analiz süresi | Ana ekranda 0,2 / 0,4 / 1 sn seçimi |
| Video tekrarı | "0 taş" okunmasının olası nedeni giderildi; video bitince vurgu sönüyor; düğme kaydırmadan görünüyor |
| "Neden?" düğmesi | Koyu zeminde okunmuyordu, yazısı beyaz yapıldı |
| README | Ekran görüntüleri, akış şeması ve sonuçlarla yeniden yazıldı |

## Ölçüm: karar sırasında arayüzün bekleyişi

Emülatör, release derlemesi. "Bekleyiş", hesap sürerken arayüz iş parçacığının en uzun
duraklaması.

| Mod | Karar | Motor süresi | En uzun bekleyiş | Hedef |
|---|---:|---:|---:|---:|
| Derin analiz (0,4 sn) | 7 | 355–394 ms | ortanca 30 ms, en çok 35 ms | ≤ 50 ms ✅ |
| Normal | 1 | – | 11 ms | – |

Önceki sürümde çağrı eşzamanlıydı, yani arayüz hesap boyunca dururdu. Eski sürümün bekleyişi
ayrıca ölçülmedi. 7 karar az bir örnek ve telefonda ölçüm yok.

## Emülatörde denenenler (`oyun-01-000`)

- Istaka okuması 3 denemenin 3'ünde doğru.
- "Kırmızı 13 at" bandı ve ıstakadaki taşın kırmızı çerçevesi birlikte göründü. Vurgunun uygulamada
  gözle görüldüğü ilk deneme bu.
- Sorular beklerken bant uyarıya döndü. Video 68 bekleyen olayla, çökmeden bitti.
- 4 soruya "Doğru" dendi. Sırada başka sorular olduğu için olaylar beklemeye devam etti. Bütün
  soruların cevaplanıp oyunun güncele yetişmesi uygulamada görülmedi; birim testi var.
- "Geri al" bekleyen olayları temizledi, bant yeniden sırayı gösterdi.

## "0 taş" sorunu

Faz 11'de telefonda üç kez video tekrarının kurulum okuması boş kalmıştı. Koda göre olası neden:
canlı kameradan geç gelen bir kare, video başladıktan sonra işleniyor. Canlı karenin saati videonunkinden
çok ileride olduğu için ekran bir daha yenilenmiyor. Kareler artık kaynağıyla işaretleniyor ve öteki
kaynağın kareleri atılıyor. Hata doğrudan yeniden üretilemedi.

Son sürümde kullanıcı telefonda video tekrarını denedi ve 15 taş okundu. Önceki üç deneme boş kalmıştı.
Tek deneme olduğu için sorunun tamamen bittiği kesin değil.

## Denetimler

- Uygulama: lint ve tip denetimi temiz, 143 test geçti.
- Python: 445 test geçti, 7 bilinen başarısızlık (xfail).
- Bu faz bağımsız gözden geçirilmedi; yalnız yazarı gözden geçirdi.

## Açık kalanlar

- Gerçek taşla deneme, 50 oyunluk saha testi ve 5 kullanıcı denemesi (taş takımı yok).
- Son sürümle telefonda baştan sona oyun ve gecikmenin orada ölçülmesi.
- Kamera çok soru soruyor. En büyük iyileştirme, gerçek Okey taşı fotoğraflarıyla eğitim olur.
- Yapılmayanlar: düşük güç modu, kural profili seçimi, hata raporu paylaşma, ikinci ekran, iOS.
