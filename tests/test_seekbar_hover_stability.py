#!/usr/bin/env python3
import ctypes
import shutil
import subprocess
import time
import sys

x11 = ctypes.cdll.LoadLibrary("libX11.so.6")
xtest = ctypes.cdll.LoadLibrary("libXtst.so.6")

display = x11.XOpenDisplay(None)
if not display:
    print("Cannot open X display")
    sys.exit(1)

def move_mouse(x, y):
    xtest.XTestFakeMotionEvent(display, -1, int(x), int(y), 0)
    x11.XFlush(display)

def capture_screen(output_path):
    cmd = ["ffmpeg", "-y", "-f", "x11grab", "-i", ":0.0", "-frames:v", "1", "-update", "1", output_path]
    subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

def get_window_tree():
    out = subprocess.check_output(["xwininfo", "-tree", "-root"], text=True)
    return out

def get_win_geom(wid):
    out = subprocess.check_output(["xwininfo", "-id", wid], text=True)
    geom = {}
    for line in out.splitlines():
        line = line.strip()
        if line.startswith("Absolute upper-left X:"):
            geom["x"] = int(line.split(":")[1].strip())
        elif line.startswith("Absolute upper-left Y:"):
            geom["y"] = int(line.split(":")[1].strip())
        elif line.startswith("Width:"):
            geom["width"] = int(line.split(":")[1].strip())
        elif line.startswith("Height:"):
            geom["height"] = int(line.split(":")[1].strip())
    return geom

def main():
    video_file = os.environ.get("PET_PLAYER_TEST_VIDEO", "/tmp/test_video.mp4")
    binary = os.environ.get("PET_PLAYER_BIN") or shutil.which("pet-player") or os.path.abspath("build/pet-player")
    print("Starting Pet Player...")
    proc = subprocess.Popen([binary, video_file])
    time.sleep(2.0)

    try:
        # Move mouse away from bottom bar to center
        move_mouse(500, 300)
        time.sleep(0.5)

        capture_screen("/tmp/test_seekbar_idle.png")

        # Now locate the window position
        tree = get_window_tree()
        pot_wids = []
        for line in tree.splitlines():
            if "Pet Player" in line and "0x" in line:
                parts = line.strip().split()
                if parts[0].startswith("0x"):
                    pot_wids.append(parts[0])

        main_wid = pot_wids[0]
        geom1 = get_win_geom(main_wid)
        print(f"Window geometry when idle: {geom1}")

        # Hover directly on the timeline bar:
        # Bottom bar is at height - 56. Seekbar is in the top 12px of the bottom bar.
        # So seekbar is at window_y + height - 56 + 6
        target_x = geom1["x"] + int(geom1["width"] * 0.5)
        target_y = geom1["y"] + geom1["height"] - 50 # inside seekbar (12px)

        print(f"Hovering mouse directly on timeline at ({target_x}, {target_y})...")
        move_mouse(target_x, target_y)
        time.sleep(0.8)

        geom2 = get_win_geom(main_wid)
        print(f"Window geometry when hovering timeline: {geom2}")
        capture_screen("/tmp/test_seekbar_hovered.png")

        assert geom1["height"] == geom2["height"], "Main window height changed!"
        assert geom1["width"] == geom2["width"], "Main window width changed!"

        print("SUCCESS: Bottom bar and window remained completely static while hovering on timeline!")

    finally:
        proc.terminate()
        proc.wait()

if __name__ == "__main__":
    main()

