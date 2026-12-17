// Önizleme panelinin boyu (Faz 11 gözden geçirme): bölge ve vurgu katmanları normalize koordinatı
// panelin tamamına yayar; panel karenin en-boy oranında değilse (yatay video, dikey panel) görüntü
// kenar boşluklu gösterilir ve vurgular kayar. Kare bilinene kadar kameranın dikey 3:4'ü varsayılır.

export function panelHeight(width: number, frame: { w: number; h: number } | null): number {
  if (!frame || frame.w <= 0 || frame.h <= 0) return (width * 4) / 3;
  return (width * frame.h) / frame.w;
}
