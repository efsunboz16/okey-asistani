import json

from vision.importers import fetch


def test_retry_delay_honours_numeric_retry_after():
    assert fetch.retry_delay(0, "17") == 17.0


def test_retry_delay_backs_off_exponentially_and_caps():
    assert fetch.retry_delay(0, None) == 30.0
    assert fetch.retry_delay(1, None) == 60.0
    assert fetch.retry_delay(10, None) == fetch.MAX_DELAY


def test_retry_delay_ignores_unparseable_header():
    assert fetch.retry_delay(1, "Wed, 21 Oct 2026 07:28:00 GMT") == 60.0


def test_files_from_version_reads_directory_labels():
    version = {
        "files": [
            {
                "dataFile": {"id": 1, "filename": "a.jpg", "filesize": 10},
                "directoryLabel": "images",
            },
            {"dataFile": {"id": 2, "filename": "rummikub.json", "filesize": 5}},
        ]
    }
    assert fetch.files_from_version(version) == [
        {"id": 1, "filename": "a.jpg", "filesize": 10, "directory": "images"},
        {"id": 2, "filename": "rummikub.json", "filesize": 5, "directory": ""},
    ]


def test_cached_listing_is_used_without_network(tmp_path, monkeypatch):
    version = {"files": [{"dataFile": {"id": 3, "filename": "x", "filesize": 1}}]}
    (tmp_path / "dataset.json").write_text(
        json.dumps({"data": {"latestVersion": version}}), encoding="utf-8"
    )

    def no_network(*_a, **_k):
        raise AssertionError("ağa çıkılmamalı")

    monkeypatch.setattr(fetch, "_get", no_network)
    got_version, files = fetch.listing(tmp_path, "https://example.invalid", "doi:x")
    assert got_version == version
    assert files[0]["id"] == 3
