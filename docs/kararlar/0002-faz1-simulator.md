# ADR 0002 — Faz 1 simülatör kararları

- **Tarih:** 2026-12-13
- **Durum:** Kabul edildi

## Bağlam

Faz 1, motoru ölçmek için hızlı ve deterministik bir Okey ortamı istiyor. Kabul kriterleri:
- tek çekirdekte dakikada en az 10.000 oyun,
- 1 milyon oyunda sıfır taş korunumu ihlali,
- 4 RandomBot arasında adil kazanma oranları.

Plan, motorun "önce Python, sonra C++" ya da "doğrudan C++" yazılmasını açık bırakmıştı.

## Kararlar

### 1. Oyun motoru doğrudan C++'ta
`engine/src/game.cpp` kuralların tamamını uygular:
- dağıtım,
- `DRAW → DISCARD → (bitiş?) → sonraki` durum makinesi,
- geçerli hamle üretimi ve kural ihlali reddi,
- bitiş doğrulama,
- puanlama,
- gözlem arayüzü,
- olay günlüğü.

Saf Python bu hıza ulaşamazdı. Ayrıca Faz 5'teki ISMCTS rollout'ları aynı motoru kullanacak.
Python yalnızca arenayı, raporları ve Python'da yazılan botların döngüsünü (`sim/game.py`) üstlenir.

### 2. Kendi RNG'miz: xoshiro256** + SplitMix64
`std::shuffle` ve `std::uniform_int_distribution` derleyiciye göre farklı sonuç verir.
Aynı seed her platformda aynı dağıtımı üretmelidir, bu yüzden kendi üretecimizi yazdık.
Sınırlı tam sayılar Lemire yöntemiyle yansız üretilir. Bağımsız bir saf Python referansı
(`sim/tests/test_game_binding.py`) çıktıyı birebir doğrular.

### 3. Hamle API'si koltuk alır
`Game::apply(seat, action)` biçimindedir; böylece "sırası olmayan oyuncunun hamlesi"
(kurallar madde 11) reddedilebilir. Reddedilen hamle durumu değiştirmez.

### 4. Bilgi sızıntısı yapısal olarak engellenir
- Botlar yalnızca `Observation` görür; bu yapıda başka oyuncuların eli yer almaz.
- Olaylarda başkasının desteden çektiği taş `-1` olarak gizlenir.
- `legal_actions` yalnızca sırası gelen oyuncuya dolu verilir.
- Tam günlük (`Game::log`, `initial_hands`) yalnızca simülatöre ve Faz 4 eğitim verisine açıktır.

### 5. Bitiş denetimi kesin arama + ön eleme
`can_form_groups`, kalan en küçük taşı içeren tüm per/seri adaylarını dener. Jokerler her konuma,
gerçek taşın yerine bile konabilir; 12-13-1 sarması da desteklenir.

Önce ucuz bir "yalnız taş" ön elemesi çalışır. `finish_options`, 15'lik elin tüm bitiren atışlarını
tek seferde bulur. Ön eleme sonucu değiştirmez; bunu iki test güvenceye alır:
- rastgele kurulmuş 5.000 kazanan el,
- 20.000 rastgele elde tek tek `win_type` ile karşılaştırma.

Faz 2'deki el çözücü bu denetimle çapraz doğrulanacak.

### 6. Botların tanımı
- **RandomBot:** Bitirebiliyorsa bitirir, aksi halde rastgele geçerli hamle yapar.
  Saf rastgele bir bot neredeyse hiç bitiremez.
- **GreedyBot:** Bağ skoru en düşük taşı atar ve okeyi asla atmaz. Soldaki taşı şu durumlarda alır:
  - taş okeyse,
  - taşla hemen bitirebiliyorsa,
  - taşın bağ skoru eşiği geçiyorsa ve alındıktan sonra atılacak taş o olmayacaksa.

  Son koşul, dört botun aynı taşı masada sonsuza dek döndürdüğü bir hatayı düzeltti
  (regresyon testi: `PlayGame.GreedyDoesNotCycleTilesAroundTheTable`).
- **HumanLikeBot:** Atışı `softmax(-skor/sıcaklık)` ile örnekler, alma kararını belli bir
  olasılıkla tersine çevirir.

### 7. Arena: iş parçacıkları + duplicate deal + kümelenmiş güven aralığı
- `okey_engine.play_games` GIL'i bırakır. Arena bu yüzden süreç yerine iş parçacığı kullanır;
  Windows'ta da sorunsuzdur.
- Duplicate deal'de oyuncu p, rotasyon r'de `(p + r) % 4` koltuğuna oturur.
- %95 güven aralıkları dağıtım bazında kümelenir. Aynı dağıtımın rotasyonları bağımsız
  olmadığından, her dağıtım tek bir gözlem sayılır.

### 8. Güvenlik sınırı
`max_turns` (varsayılan 1000 atış) bir kural değildir. Hatalı bir botun oyunu sonsuza dek
sürdürmesini engeller ve sonucu `Aborted` olarak raporlar. Arenada iptal sayısı 0 olmalıdır.

## Sonuçlar

Ölçülen değerler için bkz. [docs/raporlar/faz1.md](../raporlar/faz1.md).
