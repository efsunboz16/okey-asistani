package com.okeyasistani.vision

import android.content.Context
import org.json.JSONObject
import org.tensorflow.lite.Interpreter
import java.nio.ByteBuffer
import java.nio.ByteOrder

/**
 * Faz 10 kamera hattının algı adımı (ADR 0011 madde 7): kareden gözlem.
 *
 * Gözlem biçimi uygulamadaki src/vision/observation.ts ile, değişiklik kuralı masaüstündeki
 * vision/synth/gamevideo.py (thumb/changed) ile aynıdır: dedektör yalnız kare değişince çalışır,
 * değişmeyen karede önceki gözlem yeni zamanla döner.
 */
class Perception(context: Context, threads: Int) : AutoCloseable {
  private val det: Interpreter
  private val cls: Interpreter
  private val detector: Detector
  private val classifier: Classifier
  private val sayiTemp: Float
  private var lastThumb: IntArray? = null
  private var last: Map<String, Any>? = null

  /** Son işlenen kare (düzeltme kırpıntıları için). */
  @Volatile var lastFrame: Image? = null
    private set

  init {
    val opts = Interpreter.Options().setNumThreads(threads).setUseXNNPACK(true)
    det = Interpreter(loadModel(context, "detector.tflite"), opts)
    cls = Interpreter(loadModel(context, "classifier.tflite"), Interpreter.Options().setNumThreads(1).setUseXNNPACK(true))
    detector = Detector(det)
    classifier = Classifier(cls)
    val meta = JSONObject(context.assets.open("models/classifier.json").bufferedReader().use { it.readText() })
    sayiTemp = meta.getJSONArray("temps").getDouble(0).toFloat()
  }

  fun process(img: Image, t: Long): Map<String, Any> {
    val th = thumb(img)
    val prev = last
    val prevThumb = lastThumb
    if (prev != null && prevThumb != null && !changed(prevThumb, th)) {
      return prev + mapOf("t" to t.toDouble(), "run" to false, "ms" to 0.0)
    }
    val t0 = System.nanoTime()
    val boxes = detector.detect(img, DET_CONF)
    val tiles = ArrayList<Map<String, Any>>()
    for (b in boxes) {
      if (b.cls != 0) continue
      val (heads, conf) = classifier.headsWithConf(img.cut(b), sayiTemp)
      tiles.add(
        mapOf(
          "b" to listOf(b.x.toDouble(), b.y.toDouble(), b.w.toDouble(), b.h.toDouble()),
          "s" to heads[0],
          "r" to heads[1],
          "c" to conf.toDouble(),
        ),
      )
    }
    val ms = (System.nanoTime() - t0) / 1e6
    val obs = mapOf(
      "t" to t.toDouble(),
      "w" to img.w,
      "h" to img.h,
      "el" to boxes.any { it.cls == 1 },
      "hands" to boxes.filter { it.cls == 1 }.map { listOf(it.x.toDouble(), it.y.toDouble(), it.w.toDouble(), it.h.toDouble()) },
      "tiles" to tiles,
    )
    last = obs
    lastThumb = th
    lastFrame = img
    return obs + mapOf("run" to true, "ms" to ms)
  }

  override fun close() {
    det.close()
    cls.close()
  }

  companion object {
    const val DET_CONF = 0.4f
    private const val CHANGE_LEVEL = 12
    private const val CHANGE_CELLS = 4

    /** 80×60 (dikeyde 60×80) gri küçük görüntü. */
    fun thumb(img: Image): IntArray {
      val small = if (img.w >= img.h) Resize.area(img, 80, 60) else Resize.area(img, 60, 80)
      val n = small.w * small.h
      return IntArray(n) { i ->
        val p = i * 3
        Math.round(0.299f * small.px[p] + 0.587f * small.px[p + 1] + 0.114f * small.px[p + 2])
      }
    }

    fun changed(a: IntArray, b: IntArray): Boolean {
      if (a.size != b.size) return true
      var n = 0
      for (i in a.indices) if (Math.abs(a[i] - b[i]) > CHANGE_LEVEL) n++
      return n >= CHANGE_CELLS
    }
  }
}

fun loadModel(context: Context, name: String): ByteBuffer {
  val bytes = context.assets.open("models/$name").use { it.readBytes() }
  return ByteBuffer.allocateDirect(bytes.size).order(ByteOrder.nativeOrder()).apply {
    put(bytes)
    rewind()
  }
}
