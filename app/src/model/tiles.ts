// Taş kodlaması motorla aynıdır (engine/include/okey/tile.hpp, docs/kurallar.md madde 1.3):
//   normal taş = renk * 13 + (sayı - 1) -> 0..51, sahte okey = 52.

export const FAKE_OKEY = 52;
export const NUM_TILE_TYPES = 53;
export const COLOR_NAMES = ['sarı', 'mavi', 'siyah', 'kırmızı'] as const;
// Taş yüzündeki rakam rengi.
export const COLOR_INK = ['#C98A00', '#1565C0', '#212121', '#C62828'] as const;

export function tileId(color: number, number: number): number {
  return color * 13 + (number - 1);
}

export function colorOf(tile: number): number {
  return Math.floor(tile / 13);
}

export function numberOf(tile: number): number {
  return (tile % 13) + 1;
}

export function isFake(tile: number): boolean {
  return tile === FAKE_OKEY;
}

export function okeyOf(gosterge: number): number {
  return colorOf(gosterge) * 13 + (numberOf(gosterge) % 13);
}

// "sarı 5", "sahte okey" (motorun tile_name çıktısı).
export function tileName(tile: number): string {
  if (isFake(tile)) return 'sahte okey';
  return `${COLOR_NAMES[colorOf(tile)]} ${numberOf(tile)}`;
}

// Soru eki sayının okunuşuna uyar: bir/iki/beş/yedi/sekiz → mi, üç/dört → mü,
// dokuz/on → mu, altı → mı; 11–13 son kelimeye ("on bir", "on üç") bakar.
const SUFFIX = ['', 'mi', 'mi', 'mü', 'mü', 'mi', 'mı', 'mi', 'mi', 'mu', 'mu', 'mi', 'mi', 'mü'];

export function tileQuestion(tile: number): string {
  const ek = isFake(tile) ? 'mi' : SUFFIX[numberOf(tile)];
  return `Bu taş ${tileName(tile)} ${ek}?`;
}

// Cümle başı için: "Sarı 5", "Sahte okey".
export function tileTitle(tile: number): string {
  const n = tileName(tile);
  return n.charAt(0).toLocaleUpperCase('tr-TR') + n.slice(1);
}

export function sortTiles(tiles: readonly number[]): number[] {
  return [...tiles].sort((a, b) => a - b);
}

// Taş listesinden tip başına sayım (53 eleman).
export function countsOf(tiles: readonly number[]): number[] {
  const c = new Array<number>(NUM_TILE_TYPES).fill(0);
  for (const t of tiles) c[t] += 1;
  return c;
}
