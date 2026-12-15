package com.okeyasistani.vision

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.os.Build
import expo.modules.kotlin.exception.CodedException
import expo.modules.kotlin.modules.Module
import expo.modules.kotlin.modules.ModuleDefinition
import org.json.JSONObject
import org.tensorflow.lite.Interpreter
import java.nio.ByteBuffer
import java.nio.ByteOrder

/**
 * Faz 9 algı ölçümü (ADR 0010): INT8 TFLite dedektör + sınıflandırıcıyı cihazda koşturur.
 *
 * Ön işleme Python'daki vision/perception/{normalize,classifier}.py ile birebir aynıdır:
 * taş zemininden beyaz dengesi, OpenCV INTER_AREA ile 64×96'ya küçültme, ImageNet normalizasyonu.
 * Paketlenmiş örnek kırpıntılardaki doğruluk bu eşliği denetler.
 */
class OkeyVisionModule : Module() {
  private val context: Context
    get() = appContext.reactContext ?: throw CodedException("React bağlamı yok")

  override fun definition() = ModuleDefinition {
    Name("OkeyVision")

    AsyncFunction("benchmark") { runs: Int, threads: Int ->
      benchmark(runs.coerceIn(1, 500), threads.coerceIn(1, 8))
    }
  }

  private fun loadModel(name: String): ByteBuffer {
    val bytes = context.assets.open("models/$name").use { it.readBytes() }
    return ByteBuffer.allocateDirect(bytes.size).order(ByteOrder.nativeOrder()).apply {
      put(bytes)
      rewind()
    }
  }

  private fun loadBitmap(path: String): Bitmap =
    context.assets.open(path).use { BitmapFactory.decodeStream(it) }
      ?: throw CodedException("görüntü açılamadı: $path")

  private fun benchmark(runs: Int, threads: Int): Map<String, Any> {
    val opts = Interpreter.Options().setNumThreads(threads).setUseXNNPACK(true)
    val det = Interpreter(loadModel("detector_int8.tflite"), opts)
    val cls = Interpreter(loadModel("classifier_int8.tflite"), opts)
    try {
      val tiles = Classifier(cls)
      val detector = Detector(det)

      // 1) Eşlik denetimi: örnek kırpıntılar
      val labels = JSONObject(context.assets.open("samples/labels.json").bufferedReader().use { it.readText() })
      val names = labels.keys().asSequence().toList().sorted()
      var correct = 0
      for (name in names) {
        val want = labels.getJSONObject(name)
        val got = tiles.classify(Image.of(loadBitmap("samples/crops/$name")))
        val sayiOk = got[0] == want.getInt("sayi")
        val renkOk = want.getInt("renk") < 0 || got[1] == want.getInt("renk")
        if (sayiOk && renkOk) correct++
      }

      // 2) Örnek sahne: taş sayısı
      val sceneMeta = JSONObject(context.assets.open("samples/scene.json").bufferedReader().use { it.readText() })
      val scene = Image.of(loadBitmap("samples/scene.jpg"))
      val boxes = detector.detect(scene)
      val tileBoxes = boxes.filter { it.cls == 0 }

      // 3) Zamanlama: kare başına dedektör + taş başına kesim, ön işleme ve sınıflandırma
      val nTiles = maxOf(1, minOf(15, tileBoxes.size))
      val pre = DoubleArray(runs)
      val dt = DoubleArray(runs)
      val ct = DoubleArray(runs)
      for (i in -3 until runs) {
        val t0 = System.nanoTime()
        val input = detector.prepare(scene)
        val t1 = System.nanoTime()
        detector.run(input)
        val t2 = System.nanoTime()
        var prepNs = 0L
        for (k in 0 until nTiles) {
          val b = tileBoxes.getOrNull(k) ?: Box(0f, 0f, 100f, 140f, 0.0f, 0)
          val s0 = System.nanoTime()
          val x = tiles.prepare(scene.cut(b))
          prepNs += System.nanoTime() - s0
          tiles.run(x)
        }
        val t3 = System.nanoTime()
        if (i >= 0) {
          pre[i] = ((t1 - t0) + prepNs) / 1e6
          dt[i] = (t2 - t1) / 1e6
          ct[i] = ((t3 - t2) - prepNs) / 1e6
        }
      }
      val total = DoubleArray(runs) { pre[it] + dt[it] + ct[it] }
      return mapOf(
        "device" to "${Build.MANUFACTURER} ${Build.MODEL}",
        "abi" to (Build.SUPPORTED_ABIS.firstOrNull() ?: "?"),
        "threads" to threads,
        "runs" to runs,
        "tiles" to nTiles,
        "preprocessMs" to median(pre),
        "detectorMs" to median(dt),
        "classifierMs" to median(ct),
        "totalMs" to median(total),
        "totalP90Ms" to quantile(total, 0.9),
        "sampleCorrect" to correct,
        "sampleTotal" to names.size,
        "detected" to tileBoxes.size,
        "expected" to sceneMeta.getInt("tiles"),
      )
    } finally {
      det.close()
      cls.close()
    }
  }

  private fun median(a: DoubleArray) = quantile(a, 0.5)

  private fun quantile(a: DoubleArray, q: Double): Double {
    val s = a.sorted()
    return s[((s.size - 1) * q).toInt()]
  }
}

/** RGB görüntü, kanal başına float (0..255), satır öncelikli. */
class Image(val w: Int, val h: Int, val px: FloatArray) {
  fun cut(b: Box): Image {
    // vision/crops.py cut(): %8 pay, yatay kutuyu 90° çevir (PIL ROTATE_90 = saat yönünün tersine)
    val px0 = b.w * PAD
    val py0 = b.h * PAD
    val x0 = Math.round(b.x - px0).coerceIn(0, w)
    val y0 = Math.round(b.y - py0).coerceIn(0, h)
    val x1 = Math.round(b.x + b.w + px0).coerceIn(0, w)
    val y1 = Math.round(b.y + b.h + py0).coerceIn(0, h)
    val cw = maxOf(1, x1 - x0)
    val ch = maxOf(1, y1 - y0)
    val out = FloatArray(cw * ch * 3)
    for (y in 0 until ch) for (x in 0 until cw) for (c in 0 until 3) {
      val sx = (x0 + x).coerceAtMost(w - 1)
      val sy = (y0 + y).coerceAtMost(h - 1)
      out[(y * cw + x) * 3 + c] = px[(sy * w + sx) * 3 + c]
    }
    val crop = Image(cw, ch, out)
    return if (cw > 1.15 * ch) crop.rotate90ccw() else crop
  }

  fun rotate90ccw(): Image {
    val out = FloatArray(px.size)
    // yeni boyut h×w: yeni (x', y') = (y, w-1-x)
    for (y in 0 until h) for (x in 0 until w) for (c in 0 until 3) {
      val nx = y
      val ny = w - 1 - x
      out[(ny * h + nx) * 3 + c] = px[(y * w + x) * 3 + c]
    }
    return Image(h, w, out)
  }

  companion object {
    const val PAD = 0.08f

    fun of(bmp: Bitmap): Image {
      val w = bmp.width
      val h = bmp.height
      val argb = IntArray(w * h)
      bmp.getPixels(argb, 0, w, 0, 0, w, h)
      val px = FloatArray(w * h * 3)
      for (i in argb.indices) {
        val p = argb[i]
        px[i * 3] = ((p shr 16) and 0xFF).toFloat()
        px[i * 3 + 1] = ((p shr 8) and 0xFF).toFloat()
        px[i * 3 + 2] = (p and 0xFF).toFloat()
      }
      return Image(w, h, px)
    }
  }
}

/** OpenCV INTER_AREA ile aynı: küçültmede kesirli kutu ortalaması, büyütmede çift doğrusal. */
object Resize {
  private fun weights(src: Int, dst: Int): Array<List<Pair<Int, Float>>> {
    val scale = src.toDouble() / dst
    return Array(dst) { d ->
      if (scale <= 1.0) {
        val fx = (d + 0.5) * scale - 0.5
        val i0 = Math.floor(fx).toInt()
        val t = (fx - i0).toFloat()
        listOf(i0.coerceIn(0, src - 1) to (1 - t), (i0 + 1).coerceIn(0, src - 1) to t)
      } else {
        val a = d * scale
        val b = (d + 1) * scale
        val list = ArrayList<Pair<Int, Float>>()
        var s = Math.floor(a).toInt()
        while (s < b && s < src) {
          val overlap = minOf(b, s + 1.0) - maxOf(a, s.toDouble())
          if (overlap > 1e-9) list.add(s to (overlap / scale).toFloat())
          s++
        }
        list
      }
    }
  }

  fun area(img: Image, dw: Int, dh: Int): Image {
    val wx = weights(img.w, dw)
    val wy = weights(img.h, dh)
    val tmp = FloatArray(img.h * dw * 3)
    for (y in 0 until img.h) for (x in 0 until dw) for (c in 0 until 3) {
      var acc = 0f
      for ((s, k) in wx[x]) acc += img.px[(y * img.w + s) * 3 + c] * k
      tmp[(y * dw + x) * 3 + c] = acc
    }
    val out = FloatArray(dw * dh * 3)
    for (y in 0 until dh) for (x in 0 until dw) for (c in 0 until 3) {
      var acc = 0f
      for ((s, k) in wy[y]) acc += tmp[(s * dw + x) * 3 + c] * k
      out[(y * dw + x) * 3 + c] = Math.round(acc).coerceIn(0, 255).toFloat() // uint8'e yuvarla
    }
    return Image(dw, dh, out)
  }
}

/** vision/perception/normalize.py: taş zemininden beyaz dengesi. */
object WhiteBalance {
  private const val TARGET = 220f
  private const val MAX_GAIN = 4f

  fun apply(img: Image): Image {
    val y0 = (img.h * 0.1).toInt()
    val y1 = maxOf((img.h * 0.9).toInt(), 1)
    val x0 = (img.w * 0.15).toInt()
    val x1 = maxOf((img.w * 0.85).toInt(), 1)
    val n = (y1 - y0) * (x1 - x0)
    if (n <= 0) return img
    val lum = FloatArray(n)
    var k = 0
    for (y in y0 until y1) for (x in x0 until x1) {
      val i = (y * img.w + x) * 3
      lum[k++] = 0.299f * img.px[i] + 0.587f * img.px[i + 1] + 0.114f * img.px[i + 2]
    }
    val sorted = lum.sortedArray()
    // numpy.quantile (doğrusal ara değer)
    val pos = 0.8 * (n - 1)
    val lo = Math.floor(pos).toInt()
    val thr = sorted[lo] + (sorted[minOf(lo + 1, n - 1)] - sorted[lo]) * (pos - lo).toFloat()
    val sum = DoubleArray(3)
    var cnt = 0
    k = 0
    for (y in y0 until y1) for (x in x0 until x1) {
      if (lum[k++] >= thr) {
        val i = (y * img.w + x) * 3
        for (c in 0 until 3) sum[c] += img.px[i + c].toDouble()
        cnt++
      }
    }
    val face = FloatArray(3) { (sum[it] / maxOf(cnt, 1)).toFloat() }
    if (face.max() < 8f) return img
    val gain = FloatArray(3) { (TARGET / maxOf(face[it], 1f)).coerceIn(1f / MAX_GAIN, MAX_GAIN) }
    val out = FloatArray(img.px.size)
    for (i in img.px.indices) {
      out[i] = Math.floor((img.px[i] * gain[i % 3]).toDouble()).toFloat().coerceIn(0f, 255f) // uint8'e kes
    }
    return Image(img.w, img.h, out)
  }
}

class Classifier(private val it: Interpreter) {
  private val w = 64
  private val h = 96
  private val mean = floatArrayOf(0.485f, 0.456f, 0.406f)
  private val std = floatArrayOf(0.229f, 0.224f, 0.225f)
  private val outIdx: IntArray
  private val outs: Array<Array<FloatArray>>

  init {
    val heads = listOf("sayi", "renk", "yon")
    val byName = (0 until it.outputTensorCount).associateBy { i -> it.getOutputTensor(i).name() }
    outIdx = IntArray(3) { k -> byName.entries.first { e -> e.key.endsWith(heads[k]) }.value }
    outs = Array(3) { k -> arrayOf(FloatArray(it.getOutputTensor(outIdx[k]).shape().last())) }
  }

  fun prepare(crop: Image): ByteBuffer {
    val img = Resize.area(WhiteBalance.apply(crop), w, h)
    val buf = ByteBuffer.allocateDirect(w * h * 3 * 4).order(ByteOrder.nativeOrder())
    for (i in 0 until w * h) for (c in 0 until 3) {
      buf.putFloat((img.px[i * 3 + c] / 255f - mean[c]) / std[c])
    }
    buf.rewind()
    return buf
  }

  fun run(x: ByteBuffer): IntArray {
    val outputs = HashMap<Int, Any>()
    for (k in 0 until 3) outputs[outIdx[k]] = outs[k]
    it.runForMultipleInputsOutputs(arrayOf(x), outputs)
    return IntArray(3) { k -> outs[k][0].indices.maxBy { j -> outs[k][0][j] } }
  }

  fun classify(crop: Image): IntArray = run(prepare(crop))
}

data class Box(val x: Float, val y: Float, val w: Float, val h: Float, val score: Float, val cls: Int)

/** Ultralytics YOLO TFLite: giriş [1,640,640,3] (0..1), çıkış [1, 4+nc, N] (merkez xywh). */
class Detector(private val it: Interpreter) {
  private val size = it.getInputTensor(0).shape()[1]
  private val outShape = it.getOutputTensor(0).shape()
  private val out = Array(1) { Array(outShape[1]) { FloatArray(outShape[2]) } }
  private var scale = 1f
  private var padX = 0f
  private var padY = 0f

  /** Letterbox: oranı koruyarak 640'a sığdır, gri (114) dolgu — Ultralytics ile aynı. */
  fun prepare(img: Image): ByteBuffer {
    scale = minOf(size.toFloat() / img.w, size.toFloat() / img.h)
    val nw = Math.round(img.w * scale)
    val nh = Math.round(img.h * scale)
    padX = (size - nw) / 2f
    padY = (size - nh) / 2f
    val small = Resize.area(img, nw, nh)
    val buf = ByteBuffer.allocateDirect(size * size * 3 * 4).order(ByteOrder.nativeOrder())
    val ox = Math.round(padX - 0.1f)
    val oy = Math.round(padY - 0.1f)
    for (y in 0 until size) for (x in 0 until size) {
      val sx = x - ox
      val sy = y - oy
      if (sx in 0 until nw && sy in 0 until nh) {
        val i = (sy * nw + sx) * 3
        for (c in 0 until 3) buf.putFloat(small.px[i + c] / 255f)
      } else {
        for (c in 0 until 3) buf.putFloat(114f / 255f)
      }
    }
    buf.rewind()
    return buf
  }

  fun run(x: ByteBuffer) {
    it.run(x, out)
  }

  fun detect(img: Image, conf: Float = 0.4f, iou: Float = 0.7f): List<Box> {
    run(prepare(img))
    val o = out[0]
    val n = o[0].size
    val nc = o.size - 4
    val norm = (0 until minOf(n, 200)).all { j -> o[2][j] <= 2f }
    val k = if (norm) size.toFloat() else 1f
    val cands = ArrayList<Box>()
    for (j in 0 until n) {
      var best = 0
      for (c in 1 until nc) if (o[4 + c][j] > o[4 + best][j]) best = c
      val s = o[4 + best][j]
      if (s < conf) continue
      val cx = (o[0][j] * k - padX) / scale
      val cy = (o[1][j] * k - padY) / scale
      val bw = o[2][j] * k / scale
      val bh = o[3][j] * k / scale
      cands.add(Box(cx - bw / 2, cy - bh / 2, bw, bh, s, best))
    }
    cands.sortByDescending { it.score }
    val keep = ArrayList<Box>()
    for (b in cands) if (keep.none { it.cls == b.cls && iouOf(it, b) > iou }) keep.add(b)
    return keep
  }

  private fun iouOf(a: Box, b: Box): Float {
    val iw = maxOf(0f, minOf(a.x + a.w, b.x + b.w) - maxOf(a.x, b.x))
    val ih = maxOf(0f, minOf(a.y + a.h, b.y + b.h) - maxOf(a.y, b.y))
    val inter = iw * ih
    return inter / (a.w * a.h + b.w * b.h - inter)
  }
}
