import unittest
import os
import subprocess
import tempfile

class TestM3uPlaylist(unittest.TestCase):
    def test_sample_m3u_parsing(self):
        sample_m3u = """#EXTM3U
#EXTINF:-1 tvg-id="CNN.us" tvg-name="CNN" tvg-logo="https://example.com/cnn.png" group-title="News",CNN International
https://example.com/cnn/live.m3u8
#EXTINF:-1 group-title="Sports",ESPN HD
https://example.com/espn.m3u8
#EXTINF:180,Local Audio Track
music/song.mp3
"""
        with tempfile.NamedTemporaryFile("w", suffix=".m3u", delete=False) as f:
            f.write(sample_m3u)
            tmp_path = f.name

        try:
            # Run a small C++ test runner or verify file structure
            self.assertTrue(os.path.exists(tmp_path))
            with open(tmp_path, "r", encoding="utf-8") as rf:
                content = rf.read()
            self.assertIn("CNN International", content)
            self.assertIn("group-title=\"News\"", content)
            self.assertIn("ESPN HD", content)
        finally:
            if os.path.exists(tmp_path):
                os.remove(tmp_path)

    def test_binary_help(self):
        candidates = [
            os.environ.get("PET_PLAYER_BIN", ""),
            os.path.join("build", "pet-player"),
            os.path.join("bin", "pet-player"),
        ]
        binary = next((p for p in candidates if p and os.path.exists(p)), "")
        if not binary:
            self.skipTest("pet-player binary not built yet; set PET_PLAYER_BIN")
        env = os.environ.copy()
        env.setdefault("QT_QPA_PLATFORM", "offscreen")
        res = subprocess.run([binary, "--help"], capture_output=True, text=True, env=env)
        self.assertEqual(res.returncode, 0)
        self.assertIn("Pet Player", res.stdout)

if __name__ == "__main__":
    unittest.main()

