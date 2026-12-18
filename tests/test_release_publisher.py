"""Offline release publisher checks; no GitHub mutations."""

import contextlib
import hashlib
import importlib.util
import io
import json
import tempfile
import unittest
import zipfile
from pathlib import Path
from unittest.mock import patch

SOURCE = Path(__file__).resolve().parents[1] / "tools/publish_release.py"
spec = importlib.util.spec_from_file_location("release_publisher", SOURCE)
publisher = importlib.util.module_from_spec(spec)
spec.loader.exec_module(publisher)


class PublisherTests(unittest.TestCase):
    def package(self, folder):
        path = Path(folder) / "lumaseq-1.0.2+0.nlfw"
        image, initial = b"signed firmware fixture", b"hex fixture"
        manifest = {
            "schema": 1,
            "application": "lumaseq",
            "board": "nrf54lm20dk/nrf54lm20b/cpuapp",
            "version": "1.0.2+0",
            "source_commit": "abc",
            "source_dirty": False,
            "sha256": {
                "app.signed.bin": hashlib.sha256(image).hexdigest(),
                "initial.hex": hashlib.sha256(initial).hexdigest(),
            },
        }
        with zipfile.ZipFile(path, "w") as z:
            z.writestr("manifest.json", json.dumps(manifest))
            z.writestr("app.signed.bin", image)
            z.writestr("initial.hex", initial)
        return path

    def git(self, repo, *args):
        if args == ("rev-parse", "HEAD"):
            return "abc"
        if args == ("status", "--porcelain"):
            return ""
        if args == ("remote", "get-url", "origin"):
            return "https://github.com/wags058/lumaseq.git"
        if args == ("ls-remote", "origin", "refs/heads/main"):
            return "abc\trefs/heads/main"
        raise AssertionError(args)

    def test_review_requires_committed_pushed_source_matching_the_package(self):
        with (
            tempfile.TemporaryDirectory() as folder,
            patch.object(publisher, "git", side_effect=self.git),
        ):
            path = self.package(folder)
            result = publisher.review(path, Path(folder), "wags058/lumaseq")
            self.assertTrue(result["ready"])
            self.assertEqual(result["tag"], "v1.0.2+0")

            def dirty(repo, *args):
                return (
                    " M src/main.c" if args == ("status", "--porcelain") else self.git(repo, *args)
                )

            with patch.object(publisher, "git", side_effect=dirty):
                result = publisher.review(path, Path(folder), "wags058/lumaseq")
                self.assertFalse(result["ready"])

    def plan(self, path):
        return {
            "ready": True,
            "tag": "v1.0.2+0",
            "source_commit": "abc",
            "repository": "wags058/lumaseq",
            "version": "1.0.2+0",
        }

    def test_publishing_uploads_before_exposing_the_release_and_never_prints_token(self):
        with tempfile.TemporaryDirectory() as folder:
            path = self.package(folder)
            output = io.StringIO()
            with (
                patch("sys.argv", ["publish_release.py", str(path), "--publish"]),
                patch.object(publisher, "review", return_value=self.plan(path)),
                patch.object(publisher, "token", return_value="private-token-sentinel"),
                patch.object(
                    publisher, "api", side_effect=[{"id": 42}, {}, {"html_url": "release-url"}]
                ) as api,
                contextlib.redirect_stdout(output),
            ):
                self.assertEqual(publisher.main(), 0)
            calls = api.call_args_list
            self.assertTrue(calls[0].args[3]["draft"])
            self.assertIn("uploads.github.com", calls[1].args[1])
            self.assertFalse(calls[2].args[3]["draft"])
            self.assertNotIn("private-token-sentinel", output.getvalue())

    def test_failed_asset_upload_leaves_draft_unpublished(self):
        with tempfile.TemporaryDirectory() as folder:
            path = self.package(folder)
            with (
                patch("sys.argv", ["publish_release.py", str(path), "--publish"]),
                patch.object(publisher, "review", return_value=self.plan(path)),
                patch.object(publisher, "token", return_value="private-token-sentinel"),
                patch.object(
                    publisher, "api", side_effect=[{"id": 42}, ValueError("upload failed")]
                ) as api,
                contextlib.redirect_stdout(io.StringIO()),
            ):
                with self.assertRaisesRegex(ValueError, "upload failed"):
                    publisher.main()
                self.assertEqual(api.call_count, 2)

    def test_unready_release_never_contacts_github_for_mutations(self):
        with tempfile.TemporaryDirectory() as folder:
            path = self.package(folder)
            with (
                patch("sys.argv", ["publish_release.py", str(path), "--publish"]),
                patch.object(publisher, "review", return_value={"ready": False}),
                patch.object(publisher, "api") as api,
                contextlib.redirect_stdout(io.StringIO()),
            ):
                with self.assertRaisesRegex(ValueError, "not ready"):
                    publisher.main()
                api.assert_not_called()


if __name__ == "__main__":
    unittest.main()
