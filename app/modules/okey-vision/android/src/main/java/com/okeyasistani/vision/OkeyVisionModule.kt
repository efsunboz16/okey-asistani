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
 * Faz 9 algı ölçümü (ADR 0010): TFLite dedektör + sınıflandırıcıyı cihazda koşturur.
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

    // Faz 11 video tekrarı: <dış dosyalar>/tekrar/<oyun>/{video.mp4, truth.json} (adb push ile).
    AsyncFunction("listReplays") {
      val root = context.getExternalFilesDir("tekrar") ?: return@AsyncFunction emptyList<Map<String, String>>()
      (root.listFiles() ?: emptyArray())
        .filter { it.isDirectory && java.io.File(it, "video.mp4").exists() && java.io.File(it, "truth.json").exists() }
        .sortedBy { it.name }
        .map {
          mapOf(
            "name" to it.name,
            "path" to java.io.File(it, "video.mp4").absolutePath,
            "truth" to java.io.File(it, "truth.json").readText(),
          )
        }
    }

    // Faz 10 kamera görünümü (OkeyCameraView.kt, ADR 0011).
    View(OkeyCameraView::class) {
      Events("onObservation", "onCameraError", "onReplayEnd")
      Prop("active") { view: OkeyCameraView, on: Boolean -> view.active = on }
      Prop("threads") { view: OkeyCameraView, n: Int -> view.threads = n.coerceIn(1, 8) }
      Prop("recordPath") { view: OkeyCameraView, path: String? -> view.recordPath = path }
      // Faz 11 video tekrarı (ADR 0012 §1): frameMs ve startAt, source'tan önce verilmeli.
      Prop("frameMs") { view: OkeyCameraView, ms: Int -> view.frameMs = ms.coerceIn(10, 2000) }
      Prop("startAt") { view: OkeyCameraView, ms: Double -> view.startAt = ms.toLong().coerceAtLeast(0) }
      Prop("stopAt") { view: OkeyCameraView, ms: Double -> view.stopAt = ms.toLong().coerceAtLeast(0) }
      Prop("source") { view: OkeyCameraView, path: String? -> view.source = path }
      AsyncFunction("saveCrop") { view: OkeyCameraView, box: List<Double>, path: String ->
        view.saveCrop(box, path)
      }
      OnViewDestroys { view: OkeyCameraView -> view.release() }
    }
  }

  private fun loadModel(name: String): ByteBuffer = loadModel(context, name)

  private fun loadBitmap(path: String): Bitmap =
    context.assets.open(path).use { BitmapFactory.decodeStream(it) }
      ?: throw CodedException("görüntü açılamadı: $path")

  private fun benchmark(runs: Int, threads: Int): Map<String, Any> {
    val opts = Interpreter.Options().setNumThreads(threads).setUseXNNPACK(true)
    val det = Interpreter(loadModel("detector.tflite"), opts)
    val cls = Interpreter(loadModel("classifier.tflite"), opts)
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
  /** Hedef d için kaynak dokunuşları: idx/w[start[d] until start[d+1]] (ilkel diziler, kutulama yok). */
  private class Taps(val start: IntArray, val idx: IntArray, val w: FloatArray)

  private fun taps(src: Int, dst: Int, linear: Boolean): Taps {
    val scale = src.toDouble() / dst
    val start = IntArray(dst + 1)
    val idx = ArrayList<Int>(dst * 2)
    val wt = ArrayList<Float>(dst * 2)
    for (d in 0 until dst) {
      start[d] = idx.size
      if (linear || scale <= 1.0) {
        val fx = (d + 0.5) * scale - 0.5
        val i0 = Math.floor(fx).toInt()
        val t = (fx - i0).toFloat()
        idx.add(i0.coerceIn(0, src - 1)); wt.add(1 - t)
        idx.add((i0 + 1).coerceIn(0, src - 1)); wt.add(t)
      } else {
        val a = d * scale
        val b = (d + 1) * scale
        var s = Math.floor(a).toInt()
        while (s < b && s < src) {
          val overlap = minOf(b, s + 1.0) - maxOf(a, s.toDouble())
          if (overlap > 1e-9) { idx.add(s); wt.add((overlap / scale).toFloat()) }
          s++
        }
      }
    }
    start[dst] = idx.size
    return Taps(start, idx.toIntArray(), wt.toFloatArray())
  }

  /** OpenCV INTER_AREA (küçültmede alan ortalaması, büyütmede çift doğrusal). */
  fun area(img: Image, dw: Int, dh: Int): Image = resize(img, dw, dh, linear = false)

  /** OpenCV INTER_LINEAR (her ölçekte yarım piksel merkezli çift doğrusal); Ultralytics letterbox. */
  fun linear(img: Image, dw: Int, dh: Int): Image = resize(img, dw, dh, linear = true)

  private fun resize(img: Image, dw: Int, dh: Int, linear: Boolean): Image {
    val tx = taps(img.w, dw, linear)
    val ty = taps(img.h, dh, linear)
    val src = img.px
    val tmp = FloatArray(img.h * dw * 3)
    for (y in 0 until img.h) {
      val row = y * img.w
      for (x in 0 until dw) {
        var a0 = 0f; var a1 = 0f; var a2 = 0f
        for (t in tx.start[x] until tx.start[x + 1]) {
          val i = (row + tx.idx[t]) * 3
          val k = tx.w[t]
          a0 += src[i] * k; a1 += src[i + 1] * k; a2 += src[i + 2] * k
        }
        val o = (y * dw + x) * 3
        tmp[o] = a0; tmp[o + 1] = a1; tmp[o + 2] = a2
      }
    }
    val out = FloatArray(dw * dh * 3)
    for (y in 0 until dh) {
      val t0 = ty.start[y]
      val t1 = ty.start[y + 1]
      for (x in 0 until dw) {
        var a0 = 0f; var a1 = 0f; var a2 = 0f
        for (t in t0 until t1) {
          val i = (ty.idx[t] * dw + x) * 3
          val k = ty.w[t]
          a0 += tmp[i] * k; a1 += tmp[i + 1] * k; a2 += tmp[i + 2] * k
        }
        val o = (y * dw + x) * 3
        out[o] = Math.round(a0).coerceIn(0, 255).toFloat() // uint8'e yuvarla
        out[o + 1] = Math.round(a1).coerceIn(0, 255).toFloat()
        out[o + 2] = Math.round(a2).coerceIn(0, 255).toFloat()
      }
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
    // Başlıklar boyutla eşlenir: sayı 14, renk 4, yön 2. onnx2tf çıktı adlarını güvenilir
    // biçimde korumuyor (Python tarafında export.head_outputs ile aynı kural).
    val sizes = intArrayOf(14, 4, 2)
    val bySize = (0 until it.outputTensorCount).associateBy { i -> it.getOutputTensor(i).shape().last() }
    outIdx = IntArray(3) { k -> bySize.getValue(sizes[k]) }
    outs = Array(3) { k -> arrayOf(FloatArray(it.getOutputTensor(outIdx[k]).shape().last())) }
  }

  fun prepare(crop: Image): ByteBuffer {
    val img = Resize.area(WhiteBalance.apply(crop), w, h)
    val arr = FloatArray(w * h * 3)
    for (i in arr.indices) arr[i] = (img.px[i] / 255f - mean[i % 3]) / std[i % 3]
    val buf = ByteBuffer.allocateDirect(arr.size * 4).order(ByteOrder.nativeOrder())
    buf.asFloatBuffer().put(arr)
    return buf
  }

  fun run(x: ByteBuffer): IntArray {
    val outputs = HashMap<Int, Any>()
    for (k in 0 until 3) outputs[outIdx[k]] = outs[k]
    it.runForMultipleInputsOutputs(arrayOf(x), outputs)
    return IntArray(3) { k -> outs[k][0].indices.maxBy { j -> outs[k][0][j] } }
  }

  fun classify(crop: Image): IntArray = run(prepare(crop))

  /** Başlık indeksleri ve sayı başlığının sıcaklıkla kalibre edilmiş güveni (softmax). */
  fun headsWithConf(crop: Image, sayiTemp: Float): Pair<IntArray, Float> {
    val heads = run(prepare(crop))
    val logits = outs[0][0]
    var max = Float.NEGATIVE_INFINITY
    for (v in logits) if (v / sayiTemp > max) max = v / sayiTemp
    var sum = 0.0
    for (v in logits) sum += Math.exp((v / sayiTemp - max).toDouble())
    val conf = (1.0 / sum).toFloat() // seçilen sınıfın olasılığı: exp(0) / toplam
    return Pair(heads, conf)
  }
}

data class Box(val x: Float, val y: Float, val w: Float, val h: Float, val score: Float, val cls: Int)

/** Ultralytics YOLO TFLite: giriş [1,640,640,3] (0..1), çıkış [1, 4+nc, N] (merkez xywh). */
class Detector(private val it: Interpreter) {
  private val size = it.getInputTensor(0).shape()[1]
  // Çıktılar: ayrı "boxes" [1, 4, N] (0–1) ve "scores" [1, nc, N] ya da tek birleşik [1, 4+nc, N];
  // sıra ve [1, N, k] devriği fark etmez (Python export.stack_outputs ile aynı kural).
  private val shapes = (0 until it.outputTensorCount).map { i -> it.getOutputTensor(i).shape() }
  private val outs = shapes.map { sh -> Array(1) { Array(sh[1]) { FloatArray(sh[2]) } } }
  private var scale = 1f
  private var padX = 0f
  private var padY = 0f

  /** Letterbox: oranı koruyarak 640'a sığdır, gri (114) dolgu — Ultralytics ile aynı. */
  fun prepare(img: Image): ByteBuffer {
    scale = minOf(size.toFloat() / img.w, size.toFloat() / img.h)
    val nw = Math.round(img.w * scale)
    val nh = Math.round(img.h * scale)
    // Python export.letterbox ile aynı: tam sayı kaydırma, INTER_LINEAR küçültme.
    val ox = Math.round((size - nw) / 2f - 0.1f)
    val oy = Math.round((size - nh) / 2f - 0.1f)
    padX = ox.toFloat()
    padY = oy.toFloat()
    val small = Resize.linear(img, nw, nh)
    val arr = FloatArray(size * size * 3)
    arr.fill(114f / 255f)
    for (sy in 0 until nh) {
      val dst = ((sy + oy) * size + ox) * 3
      val src = sy * nw * 3
      for (k in 0 until nw * 3) arr[dst + k] = small.px[src + k] / 255f
    }
    val buf = ByteBuffer.allocateDirect(arr.size * 4).order(ByteOrder.nativeOrder())
    buf.asFloatBuffer().put(arr)
    return buf
  }

  fun run(x: ByteBuffer) {
    val map = HashMap<Int, Any>()
    outs.forEachIndexed { i, o -> map[i] = o }
    it.runForMultipleInputsOutputs(arrayOf(x), map)
  }

  /** Çıktıları [4+nc][N] satırlarına çevirir: kutular önce. */
  private fun rows(): Array<FloatArray> {
    val parts = outs.map { o ->
      val a = o[0]
      if (a.size > a[0].size) Array(a[0].size) { k -> FloatArray(a.size) { j -> a[j][k] } } else a
    }
    return if (parts.size == 1) parts[0] else parts.sortedBy { p -> if (p.size == 4) 0 else 1 }.flatMap { it.toList() }.toTypedArray()
  }

  fun detect(img: Image, conf: Float = 0.4f, iou: Float = 0.7f): List<Box> {
    run(prepare(img))
    val o = rows()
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
