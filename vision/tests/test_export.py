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


def test_fold_dead_se_replaces_only_dead_blocks_and_keeps_outputs():
    import torch
    from torchvision.ops.misc import SqueezeExcitation

    torch.manual_seed(0)
    dead, live = SqueezeExcitation(8, 4), SqueezeExcitation(8, 4)
    with torch.no_grad():
        dead.fc1.weight.fill_(-1.0)  # pozitif girdide ReLU hep sıfır: blok sabit katsayı verir
        dead.fc1.bias.fill_(-1.0)
    model = torch.nn.Sequential(dead, live).eval()
    x = torch.rand(16, 8, 5, 4)
    with torch.no_grad():
        before = model(x)
    assert export.fold_dead_se(model, x) == ["0"]
    assert not isinstance(model[0], SqueezeExcitation) and isinstance(model[1], SqueezeExcitation)
    with torch.no_grad():
        assert torch.allclose(model(x), before, atol=1e-6)


def test_head_outputs_are_matched_by_size_not_name():
    details = [
        {"name": "PartitionedCall:1", "index": 7, "shape": np.array([1, 4])},
        {"name": "PartitionedCall:0", "index": 5, "shape": np.array([1, 14])},
        {"name": "PartitionedCall:2", "index": 9, "shape": np.array([1, 2])},
    ]
    assert export.head_outputs(details) == [5, 7, 9]  # sayı (14), renk (4), yön (2)


def test_split_outputs_separates_normalised_boxes_from_scores(tmp_path):
    onnx = pytest.importorskip("onnx")
    ort = pytest.importorskip("onnxruntime")
    from onnx import TensorProto, helper

    a = helper.make_tensor_value_info("kutu", TensorProto.FLOAT, [1, 4, 3])
    b = helper.make_tensor_value_info("skor", TensorProto.FLOAT, [1, 2, 3])
    y = helper.make_tensor_value_info("output0", TensorProto.FLOAT, [1, 6, 3])
    node = helper.make_node("Concat", ["kutu", "skor"], ["output0"], axis=1)
    graph = helper.make_graph([node], "g", [a, b], [y])
    path = tmp_path / "m.onnx"
    onnx.save(helper.make_model(graph, opset_imports=[helper.make_opsetid("", 17)]), path)

    export.split_outputs(path, size=640)

    sess = ort.InferenceSession(str(path))
    assert [o.name for o in sess.get_outputs()] == ["boxes", "scores"]
    boxes, scores = sess.run(
        None,
        {"kutu": np.full((1, 4, 3), 320, np.float32), "skor": np.full((1, 2, 3), 0.7, np.float32)},
    )
    assert np.allclose(boxes, 0.5) and np.allclose(scores, 0.7)


def test_stack_outputs_puts_boxes_first_whatever_the_order():
    n = 8  # gerçekte N = 8400; satır sayısından (4+nc) her zaman büyük
    boxes = np.arange(4 * n, dtype=np.float32).reshape(1, 4, n)
    scores = np.full((1, 2, n), 0.5, np.float32)
    want = np.concatenate([boxes[0], scores[0]])
    assert np.array_equal(export.stack_outputs([scores, boxes]), want)
    assert np.array_equal(export.stack_outputs([boxes.transpose(0, 2, 1), scores]), want)
    assert np.array_equal(export.stack_outputs([want[None]]), want)  # tek birleşik çıktı
