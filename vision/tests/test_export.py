import numpy as np
import pytest

torch = pytest.importorskip("torch")
pytest.importorskip("torchvision")
ort = pytest.importorskip("onnxruntime")

from vision.perception import classifier, export  # noqa: E402


def test_onnx_export_matches_torch(tmp_path):
    torch.manual_seed(0)
    model = classifier.TileClassifier(pretrained=False).eval()
    path = export.classifier_onnx(model, tmp_path / "c.onnx")
    sess = ort.InferenceSession(str(path), providers=["CPUExecutionProvider"])
    assert [i.name for i in sess.get_inputs()] == ["image"]
    assert [o.name for o in sess.get_outputs()] == ["sayi", "renk", "yon"]
    x = (
        np.random.default_rng(0)
        .normal(size=(1, 3, classifier.INPUT_H, classifier.INPUT_W))
        .astype(np.float32)
    )
    got = sess.run(None, {"image": x})
    with torch.no_grad():
        want = [t.numpy() for t in model(torch.from_numpy(x))]
    for g, w in zip(got, want, strict=True):
        assert np.allclose(g, w, atol=1e-4)


def test_calibration_batch_is_nhwc_unit_range(tmp_path):
    crops = [np.full((128, 90, 3), v, np.uint8) for v in (50, 200)]
    arr = export.calibration_array(crops)
    assert arr.shape == (2, classifier.INPUT_H, classifier.INPUT_W, 3)
    assert arr.dtype == np.float32 and 0.0 <= arr.min() and arr.max() <= 1.0


def test_letterbox_keeps_ratio_and_pads_grey():
    img = np.full((480, 640, 3), 200, np.uint8)
    out, scale, px, py = export.letterbox(img, 320)
    assert out.shape == (320, 320, 3) and scale == 0.5 and px == 0 and py == 40
    assert tuple(out[0, 0]) == (114, 114, 114) and tuple(out[160, 160]) == (200, 200, 200)


def test_decode_maps_back_to_image_and_suppresses_duplicates():
    # [4+nc, N] merkez-xywh, letterbox uzayında (piksel)
    out = np.zeros((6, 4), np.float32)
    out[:4, 0] = (100, 100, 20, 40)
    out[4, 0] = 0.9  # tas
    out[:4, 1] = (101, 101, 20, 40)
    out[4, 1] = 0.8  # aynı taşın kopyası: bastırılır
    out[:4, 2] = (200, 60, 30, 30)
    out[5, 2] = 0.7  # el
    out[:4, 3] = (10, 10, 5, 5)
    out[4, 3] = 0.1  # eşik altı
    boxes = export.decode(out, scale=0.5, pad=(0, 40), conf=0.4)
    assert [(c, round(s, 2)) for _, s, c in boxes] == [(0, 0.9), (1, 0.7)]
    (x, y, w, h), _, _ = boxes[0]
    assert (x, y, w, h) == pytest.approx((180, 80, 40, 80))


def test_decode_accepts_normalised_boxes():
    out = np.zeros((6, 1), np.float32)
    out[:4, 0] = (0.5, 0.5, 0.1, 0.2)
    out[4, 0] = 0.9
    ((box, _, _),) = export.decode(out, scale=1.0, pad=(0, 0), conf=0.4, size=640)
    assert box == pytest.approx((288, 256, 64, 128))


def test_yolo_labels_reads_pixel_boxes(tmp_path):
    img = tmp_path / "images" / "a.jpg"
    lab = tmp_path / "labels" / "a.txt"
    lab.parent.mkdir()
    lab.write_text("0 0.5 0.5 0.1 0.2\n1 0.25 0.25 0.5 0.5\n", encoding="utf-8")
    boxes = export.yolo_labels(img, w=200, h=100)
    assert [b.cls for b in boxes] == ["tas", "el"]
    assert boxes[0].bbox == pytest.approx((90, 40, 20, 20))
    assert boxes[1].bbox == pytest.approx((0, 0, 100, 50))
