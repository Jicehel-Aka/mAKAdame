import serial
import struct
import numpy as np
import cv2
import time

PORT = "COM4"
BAUD = 921600
WIDTH, HEIGHT = 320, 240
FPS = 30

OUTPUT_FILE = "aka_capture.mp4"

def rle_decompress_rgb565(data, pixel_count):
    out = np.zeros(pixel_count, dtype=np.uint16)
    idx = 0
    pos = 0
    length = len(data)

    while pos + 4 <= length and idx < pixel_count:
        value = struct.unpack_from("<H", data, pos)[0]
        count = struct.unpack_from("<H", data, pos + 2)[0]
        pos += 4
        end = idx + count
        out[idx:end] = value
        idx = end

    return out

def rgb565_to_rgb888(arr):
    r = ((arr >> 11) & 0x1F).astype(np.uint8)
    g = ((arr >> 5)  & 0x3F).astype(np.uint8)
    b = (arr         & 0x1F).astype(np.uint8)
    return np.stack([
        r * 255 // 31,
        g * 255 // 63,
        b * 255 // 31
    ], axis=-1).reshape((HEIGHT, WIDTH, 3))

def main():
    ser = serial.Serial(PORT, BAUD, timeout=1)
    print(f"[OK] Port {PORT} ouvert.")

    recording = False
    out = None

    print("r = start, s = stop, q = quit")

    while True:
        header = ser.read(4)
        if header != b"FRM1":
            continue

        size_bytes = ser.read(4)
        if len(size_bytes) < 4:
            continue

        compressed_size = struct.unpack("<I", size_bytes)[0]
        payload = ser.read(compressed_size)
        if len(payload) < compressed_size:
            continue

        arr565 = rle_decompress_rgb565(payload, WIDTH * HEIGHT)
        frame_rgb = rgb565_to_rgb888(arr565)
        frame_bgr = cv2.cvtColor(frame_rgb, cv2.COLOR_RGB2BGR)

        cv2.imshow("AKA UART Stream", frame_bgr)
        key = cv2.waitKey(1) & 0xFF

        if key == ord('r') and not recording:
            print("Recording ON")
            fourcc = cv2.VideoWriter_fourcc(*"mp4v")
            out = cv2.VideoWriter(OUTPUT_FILE, fourcc, FPS, (WIDTH, HEIGHT))
            recording = True

        elif key == ord('s') and recording:
            print("Recording OFF")
            out.release()
            out = None
            recording = False

        elif key == ord('q'):
            break

        if recording:
            out.write(frame_bgr)

    if recording and out is not None:
        out.release()

    ser.close()
    cv2.destroyAllWindows()

if __name__ == "__main__":
    main()
