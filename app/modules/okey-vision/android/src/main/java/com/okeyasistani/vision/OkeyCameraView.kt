package com.okeyasistani.vision

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Bitmap
import android.graphics.Matrix
import android.media.MediaMetadataRetriever
import android.os.Build
import android.os.SystemClock
import android.util.Log
import android.util.Size
import android.widget.ImageView
import androidx.camera.core.CameraSelector
import androidx.camera.core.ImageAnalysis
import androidx.camera.core.ImageProxy
import androidx.camera.core.Preview
import androidx.camera.core.UseCaseGroup
import androidx.camera.core.resolutionselector.AspectRatioStrategy
import androidx.camera.core.resolutionselector.ResolutionSelector
import androidx.camera.core.resolutionselector.ResolutionStrategy
import androidx.camera.lifecycle.ProcessCameraProvider
import androidx.camera.video.FileOutputOptions
import androidx.camera.video.Quality
import androidx.camera.video.QualitySelector
import androidx.camera.video.Recorder
import androidx.camera.video.Recording
import androidx.camera.video.VideoCapture
import androidx.camera.view.PreviewView
import androidx.core.content.ContextCompat
import androidx.lifecycle.LifecycleOwner
import expo.modules.kotlin.AppContext
import expo.modules.kotlin.viewevent.EventDispatcher
import expo.modules.kotlin.views.ExpoView
import java.io.File
import java.io.FileOutputStream
import java.util.concurrent.ExecutorService
import java.util.concurrent.Executors

/**
 * Faz 10 kamera görünümü (ADR 0011 madde 7).
 *
 * - Önizleme ile 640×480 analiz aynı görüş alanını paylaşır (UseCaseGroup + ViewPort). Böylece
 *   ekranda işaretlenen normalize bölgeler analiz karesinde de aynı yerdedir.
 * - Analiz karesi ekran yönüne döndürülür. Dedektör yalnız kare değişince çalışır (Perception).
 * - Her kare bir gözlem olarak JS'e gider (onObservation). Olay mantığı JS'tedir (src/vision).
 * - İsteğe bağlı düşük çözünürlüklü video kaydı (recordPath).
 * - Video tekrarı (Faz 11, ADR 0012 §1): `source` bir video yoluysa kamera bağlanmaz; video kare kare
 *   açılır, gösterilir ve aynı Perception ile işlenir. Gözlem zamanı videodaki zamandır.
 */
@SuppressLint("ViewConstructor")
class OkeyCameraView(context: Context, appContext: AppContext) : ExpoView(context, appContext) {
  override val shouldUseAndroidLayout = true

  private val onObservation by EventDispatcher()
  private val onCameraError by EventDispatcher()
  private val onReplayEnd by EventDispatcher()

  private val previewView = PreviewView(context).apply {
    scaleType = PreviewView.ScaleType.FIT_CENTER
    implementationMode = PreviewView.ImplementationMode.COMPATIBLE
  }
  private val imageView = ImageView(context).apply {
    scaleType = ImageView.ScaleType.FIT_CENTER
    visibility = GONE
  }
  private val executor: ExecutorService = Executors.newSingleThreadExecutor()

  /** Tekrar döngüsünün kuşağı: değişince eski döngü durur. */
  @Volatile private var replayGen = 0
  private var perception: Perception? = null
  private var provider: ProcessCameraProvider? = null
  private var videoCapture: VideoCapture<Recorder>? = null
  private var recording: Recording? = null

  var active = false
    set(value) {
      if (field == value) return
      field = value
      if (value) start() else stop()
    }
  var threads = 4
  var frameMs = 150
    set(value) {
      if (field == value) return
      field = value
      if (active && source != null) start()
    }
  var startAt = 0L
    set(value) {
      if (field == value) return
      field = value
      if (active && source != null) start()
    }
  var stopAt = 0L
    set(value) {
      if (field == value) return
      field = value
      if (active && source != null) start()
    }
  var source: String? = null
    set(value) {
      if (field == value) return
      field = value
      if (active) start()
    }
  var recordPath: String? = null
    set(value) {
      if (field == value) return
      field = value
      if (active) start() // yeniden bağla: video kullanım durumu eklenir ya da çıkarılır
    }

  init {
    addView(previewView, LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT))
    addView(imageView, LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT))
  }

  private fun start() {
    replayGen++
    val path = source
    if (path != null) {
      provider?.unbindAll()
      stopRecording()
      previewView.visibility = GONE
      imageView.visibility = VISIBLE
      startReplay(path, replayGen)
      return
    }
    imageView.visibility = GONE
    previewView.visibility = VISIBLE
    val owner = appContext.currentActivity as? LifecycleOwner
    if (owner == null) {
      onCameraError(mapOf("message" to "Etkinlik yaşam döngüsü yok"))
      return
    }
    val future = ProcessCameraProvider.getInstance(context)
    future.addListener({
      try {
        provider = future.get()
        // ViewPort ancak önizleme yerleşince hazır olur.
        previewView.post { bind(owner) }
      } catch (e: Exception) {
        onCameraError(mapOf("message" to (e.message ?: "kamera açılamadı")))
      }
    }, ContextCompat.getMainExecutor(context))
  }

  private fun bind(owner: LifecycleOwner) {
    val p = provider ?: return
    if (!active || source != null) return
    stopRecording()
    p.unbindAll()
    val fourThree = ResolutionSelector.Builder()
      .setAspectRatioStrategy(AspectRatioStrategy.RATIO_4_3_FALLBACK_AUTO_STRATEGY)
    val preview = Preview.Builder().setResolutionSelector(fourThree.build()).build()
    preview.surfaceProvider = previewView.surfaceProvider
    val analysis = ImageAnalysis.Builder()
      .setResolutionSelector(
        fourThree.setResolutionStrategy(
          ResolutionStrategy(Size(640, 480), ResolutionStrategy.FALLBACK_RULE_CLOSEST_HIGHER_THEN_LOWER),
        ).build(),
      )
      .setBackpressureStrategy(ImageAnalysis.STRATEGY_KEEP_ONLY_LATEST)
      .setOutputImageFormat(ImageAnalysis.OUTPUT_IMAGE_FORMAT_RGBA_8888)
      .build()
    executor.execute {
      if (perception == null) perception = Perception(context, threads)
    }
    analysis.setAnalyzer(executor) { image -> analyze(image) }
    val group = UseCaseGroup.Builder().addUseCase(preview).addUseCase(analysis)
    previewView.viewPort?.let { group.setViewPort(it) }
    val path = recordPath
    if (path != null) {
      val recorder = Recorder.Builder().setQualitySelector(QualitySelector.from(Quality.LOWEST)).build()
      val vc = VideoCapture.withOutput(recorder)
      videoCapture = vc
      group.addUseCase(vc)
    } else {
      videoCapture = null
    }
    try {
      p.bindToLifecycle(owner, CameraSelector.DEFAULT_BACK_CAMERA, group.build())
    } catch (e: Exception) {
      onCameraError(mapOf("message" to (e.message ?: "kamera bağlanamadı")))
      return
    }
    if (path != null) startRecording(path)
  }

  @SuppressLint("MissingPermission")
  private fun startRecording(path: String) {
    val vc = videoCapture ?: return
    val file = File(path.removePrefix("file://"))
    file.parentFile?.mkdirs()
    recording = vc.output.prepareRecording(context, FileOutputOptions.Builder(file).build())
      .start(ContextCompat.getMainExecutor(context)) { }
  }

  private fun stopRecording() {
    recording?.stop()
    recording = null
  }

  private fun analyze(image: ImageProxy) {
    try {
      val per = perception ?: return
      val frame = toFrame(image)
      val obs = per.process(Image.of(frame), System.currentTimeMillis())
      post { onObservation(obs) }
    } catch (e: Exception) {
      Log.e(TAG, "analiz", e)
    } finally {
      image.close()
    }
  }

  private fun startReplay(path: String, gen: Int) {
    if (Build.VERSION.SDK_INT < Build.VERSION_CODES.P) {
      onCameraError(mapOf("message" to "Video tekrarı Android 9 ya da üstünü gerektirir"))
      return
    }
    val step = frameMs.coerceAtLeast(1)
    val from = startAt
    val until = stopAt
    executor.execute {
      val r = MediaMetadataRetriever()
      try {
        r.setDataSource(path.removePrefix("file://"))
        val count = r.extractMetadata(MediaMetadataRetriever.METADATA_KEY_VIDEO_FRAME_COUNT)?.toIntOrNull()
          ?: throw IllegalStateException("videonun kare sayısı okunamadı")
        val per = perception ?: Perception(context, threads).also { perception = it }
        val t0 = SystemClock.elapsedRealtime() - from
        var i = (from / step).toInt()
        while (replayGen == gen && i < count) {
          // Sıralı kareler toplu açılır (tek tek açmak her seferinde anahtar kareden başlar).
          val batch = r.getFramesAtIndex(i, minOf(BATCH, count - i))
          var k = 0
          while (replayGen == gen && k < batch.size) {
            if (until > 0 && (i + k).toLong() * step > until) {
              i = count // kurulum karesine gelindi: son kare ekranda kalır
              break
            }
            val bmp = batch[k]
            // Eski döngünün gecikmiş kareleri yeni döngünün zamanına karışmasın (prop sırası).
            post { if (replayGen == gen) imageView.setImageBitmap(bmp) }
            val obs = per.process(Image.of(bmp), (i + k).toLong() * step)
            post { if (replayGen == gen) onObservation(obs + mapOf("replay" to true)) }
            val due = (i + k + 1).toLong() * step
            val elapsed = SystemClock.elapsedRealtime() - t0
            if (elapsed < due) {
              Thread.sleep(due - elapsed)
              k++
            } else if (until > 0) {
              // Kurulum okuması: kare atlanmaz. Algı ilk karede yavaşsa (ısınma) okuma kareleri
              // atlanıp durma noktası geçilirdi ve el hiç okunmazdı.
              k++
            } else {
              // Geride kaldıysa ara kareler atlanır (kameradaki "en sonuncuyu tut" gibi).
              k = maxOf(k + 1, (elapsed / step).toInt() - i)
            }
          }
          if (i < count) i += maxOf(k, batch.size)
        }
        if (replayGen == gen) post { onReplayEnd(mapOf("t" to minOf(i, count).toLong() * step)) }
      } catch (e: Exception) {
        Log.e(TAG, "tekrar", e)
        if (replayGen == gen) post { onCameraError(mapOf("message" to (e.message ?: "video açılamadı"))) }
      } finally {
        r.release()
      }
    }
  }

  /** Görüş alanı kırpması ve ekran yönüne döndürme. */
  private fun toFrame(image: ImageProxy): Bitmap {
    val full = image.toBitmap()
    val crop = image.cropRect
    val m = Matrix().apply { postRotate(image.imageInfo.rotationDegrees.toFloat()) }
    return Bitmap.createBitmap(full, crop.left, crop.top, crop.width(), crop.height(), m, true)
  }

  /** Son işlenen kareden kutuyu keser ve PNG yazar (düzeltmeler etiketli veri olur). */
  fun saveCrop(box: List<Double>, path: String): Boolean {
    val img = perception?.lastFrame ?: return false
    if (box.size != 4) return false
    val crop = img.cut(Box(box[0].toFloat(), box[1].toFloat(), box[2].toFloat(), box[3].toFloat(), 1f, 0))
    val argb = IntArray(crop.w * crop.h) { i ->
      val r = crop.px[i * 3].toInt()
      val g = crop.px[i * 3 + 1].toInt()
      val b = crop.px[i * 3 + 2].toInt()
      (0xFF shl 24) or (r shl 16) or (g shl 8) or b
    }
    val bmp = Bitmap.createBitmap(argb, crop.w, crop.h, Bitmap.Config.ARGB_8888)
    val file = File(path.removePrefix("file://"))
    file.parentFile?.mkdirs()
    FileOutputStream(file).use { bmp.compress(Bitmap.CompressFormat.PNG, 100, it) }
    return true
  }

  private fun stop() {
    replayGen++
    stopRecording()
    provider?.unbindAll()
  }

  fun release() {
    stop()
    executor.execute {
      perception?.close()
      perception = null
    }
    executor.shutdown()
  }

  companion object {
    private const val TAG = "OkeyCamera"
    private const val BATCH = 16
  }
}
