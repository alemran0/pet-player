#!/usr/bin/env python3
import ctypes
import os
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

def send_key(keysym_code):
    keycode = x11.XKeysymToKeycode(display, keysym_code)
    xtest.XTestFakeKeyEvent(display, keycode, True, 0)
    x11.XFlush(display)
    time.sleep(0.05)
    xtest.XTestFakeKeyEvent(display, keycode, False, 0)
    x11.XFlush(display)

def move_mouse(x, y):
    xtest.XTestFakeMotionEvent(display, -1, x, y, 0)
    x11.XFlush(display)

def capture_screen(output_path):
    cmd = ["ffmpeg", "-y", "-f", "x11grab", "-i", ":0.0", "-frames:v", "1", "-update", "1", output_path]
    subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

def find_player_windows():
    out = subprocess.check_output(["xwininfo", "-tree", "-root"], text=True)
    wids = []
    for line in out.splitlines():
        if "Pet Player" in line:
            parts = line.strip().split()
            if len(parts) >= 1 and parts[0].startswith("0x"):
                wids.append(parts[0])
    return wids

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
        elif line.startswith("Map State:"):
            geom["map_state"] = line.split(":")[1].strip()
    return geom

def main():
    video_file = os.environ.get("PET_PLAYER_TEST_VIDEO", "/tmp/test_video.mp4")
    if not os.path.exists(video_file):
        print(f"Error: {video_file} not found")
        sys.exit(1)

    binary = os.environ.get("PET_PLAYER_BIN") or shutil.which("pet-player") or os.path.abspath("build/pet-player")
    print("1. Launching Pet Player...")
    proc = subprocess.Popen([binary, video_file])
    time.sleep(2.0)

    try:
        wids = find_player_windows()
        print(f"Found Pet Player windows: {wids}")
        if not wids:
            print("Error: Pet Player window not found")
            proc.kill()
            sys.exit(1)

        main_wid = wids[0]
        geom_windowed = get_win_geom(main_wid)
        print(f"Windowed Pet Player Geom: {geom_windowed}")

        capture_screen("/tmp/petplayer_test_windowed.png")

        print("2. Toggling Fullscreen (Enter)...")
        send_key(0xFF0D) # XK_Return
        time.sleep(1.2)

        geom_fs_visible = get_win_geom(main_wid)
        print(f"Fullscreen (Controls Visible) Geom: {geom_fs_visible}")
        capture_screen("/tmp/petplayer_test_fs_visible.png")

        print("3. Waiting 3.2s for autohide...")
        time.sleep(3.2)

        geom_fs_hidden = get_win_geom(main_wid)
        print(f"Fullscreen (Controls Hidden) Geom: {geom_fs_hidden}")
        capture_screen("/tmp/petplayer_test_fs_hidden.png")

        print("4. Moving mouse to wake up controls...")
        move_mouse(500, 500)
        time.sleep(0.1)
        move_mouse(510, 510)
        time.sleep(0.5)

        geom_fs_reappeared = get_win_geom(main_wid)
        print(f"Fullscreen (Controls Reappeared) Geom: {geom_fs_reappeared}")
        capture_screen("/tmp/petplayer_test_fs_reappeared.png")

        print("5. Verifying geometries...")
        assert geom_fs_visible["width"] == geom_fs_hidden["width"] == geom_fs_reappeared["width"], "Width changed!"
        assert geom_fs_visible["height"] == geom_fs_hidden["height"] == geom_fs_reappeared["height"], "Height changed!"
        print("SUCCESS: Fullscreen window geometry remained 100% constant across all control visibility states!")

        send_key(0xFF0D) # Toggle back to windowed
        time.sleep(1.0)
    finally:
        proc.terminate()
        proc.wait()

    print("Test passed successfully!")

if __name__ == "__main__":
    main()

