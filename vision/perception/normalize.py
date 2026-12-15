"""Kırpıntıyı taşın kendi zemininden beyaz dengesine normalize eder (proje planı Faz 9).

Taş yüzü kırpıntının orta bölgesindeki en geniş parlak alandır. Bu bölgedeki en parlak piksellerin
ortalaması zemin rengini verir. Her kanal, zemin nötr ``TARGET`` grisine gelecek biçimde ölçeklenir.
Sarı ampulde sarı–kırmızı, loş ışıkta siyah–mavi karışıklığına karşıdır. Hesap telefonda da aynen
yapılabilecek kadar basittir: yüzdelik, ortalama ve kanal kazancı.
"""

from __future__ import annotations

import numpy as np

TARGET = 220.0
BRIGHT_QUANTILE = 0.8
MAX_GAIN = 4.0


def face_colour(img: np.ndarray) -> np.ndarray:
    h, w = img.shape[:2]
    centre = img[int(h * 0.1) : max(int(h * 0.9), 1), int(w * 0.15) : max(int(w * 0.85), 1)]
    px = centre.reshape(-1, 3).astype(np.float32)
    lum = px @ np.array([0.299, 0.587, 0.114], np.float32)
    bright = px[lum >= np.quantile(lum, BRIGHT_QUANTILE)]
    return bright.mean(axis=0)


def white_balance(img: np.ndarray) -> np.ndarray:
    face = face_colour(img)
    if face.max() < 8:
        return img.copy()
    gains = np.clip(TARGET / np.maximum(face, 1.0), 1.0 / MAX_GAIN, MAX_GAIN)
    return np.clip(img.astype(np.float32) * gains, 0, 255).astype(np.uint8)
