from vision.dataset import Box
from vision.perception import rackeval
from vision.schema import TileLabel

T5 = TileLabel("5", "mavi", "dik")
T7 = TileLabel("7", "sari", "dik")


def _gt():
    return [
        Box("tas", (0, 0, 10, 14), T5),
        Box("tas", (20, 0, 10, 14), T7),
        Box("el", (0, 30, 5, 5)),
    ]


def test_iou():
    assert rackeval.iou((0, 0, 10, 10), (0, 0, 10, 10)) == 1.0
    assert rackeval.iou((0, 0, 10, 10), (5, 0, 10, 10)) == 5 * 10 / (200 - 50)
    assert rackeval.iou((0, 0, 1, 1), (5, 5, 1, 1)) == 0.0


def test_match_pairs_by_iou_and_reports_leftovers():
    preds = [((21, 1, 10, 14), T7), ((0, 0, 10, 13), T5), ((50, 50, 9, 9), T5)]
    pairs, missed, extra = rackeval.match(_gt(), preds)
    assert pairs == {0: 1, 1: 0} and missed == [] and extra == [2]


def test_rack_correct_requires_all_tiles_right_and_no_extras():
    good = [((0, 0, 10, 14), T5), ((20, 0, 10, 14), T7)]
    assert rackeval.frame_labels(_gt(), good) == ([T5, T7], 0)
    assert rackeval.rack_ok(_gt(), [T5, T7], 0)
    assert not rackeval.rack_ok(_gt(), [T5, TileLabel("7", "sari", "ters")], 0)  # yön de sayılır
    assert not rackeval.rack_ok(_gt(), [T5, None], 0)  # kaçırılan taş
    assert not rackeval.rack_ok(_gt(), [T5, T7], 1)  # fazladan taş


def test_vote_takes_majority_per_tile_and_extras():
    frames = [([T5, T7], 0), ([T5, TileLabel("1", "sari", "dik")], 0), ([None, T7], 1)]
    labels, extra = rackeval.vote(frames)
    assert labels == [T5, T7] and extra == 0
    labels, extra = rackeval.vote([([T5], 1), ([T5], 1), ([T5], 0)])
    assert extra == 1


def test_unmatched_boxes_on_frame_edge_are_not_extra():
    # kadrajın kestiği taş etiketlenmemiş olabilir (görünür < %40): kenara değen fazla kutu sayılmaz
    preds = [
        ((0, 0, 10, 14), T5),
        ((20, 0, 10, 14), T7),
        ((95, 40, 5, 14), T5),  # sağ kenara değiyor
        ((50, 40, 9, 9), T5),  # ortada: gerçekten fazla
    ]
    _, extra = rackeval.frame_labels(_gt(), preds, size=(100, 80))
    assert extra == 1
    _, extra = rackeval.frame_labels(_gt(), preds)  # boyut verilmezse hepsi sayılır
    assert extra == 2


def test_game_view_drops_orientation_only():
    labels = [TileLabel("6", "mavi", "ters"), None, TileLabel("sahte", None, "dik")]
    assert rackeval.game_view(labels) == [
        TileLabel("6", "mavi", None),
        None,
        TileLabel("sahte", None, None),
    ]
    gt = [Box("tas", (0, 0, 1, 1), TileLabel("6", "mavi", "dik"))]
    assert not rackeval.rack_ok(gt, [TileLabel("6", "mavi", "ters")], 0)
    assert rackeval.rack_ok(gt, [TileLabel("6", "mavi", "ters")], 0, yon=False)
