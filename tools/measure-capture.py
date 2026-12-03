"""Generate or verify the 1 Hz pulse train for the stage 02 WASAPI loopback run."""
import argparse
import array
import csv
import hashlib
import json
import struct
import wave

RATE = 44100
SECONDS = 1201
parser = argparse.ArgumentParser()
parser.add_argument("mode", choices=["generate", "measure"])
parser.add_argument("wav")
parser.add_argument("--trace", help="Write one row per expected marker to this CSV")
args = parser.parse_args()
if args.mode == "generate":
    with wave.open(args.wav, "wb") as output:
        output.setparams((2, 2, RATE, 0, "NONE", ""))
        block = bytes(22050*4) + struct.pack("<hh", 6400, 6400)*44 + bytes((22050-44)*4)
        for _ in range(SECONDS):
            output.writeframesraw(block)
else:
    with wave.open(args.wav, "rb") as capture:
        assert (capture.getnchannels(), capture.getsampwidth(), capture.getframerate()) == (2, 2, RATE)
        total = capture.getnframes()
        peaks, offsets, trace = [], [], []
        for i in range(SECONDS):
            data = array.array("h", capture.readframes(RATE))[::2]
            if not data:
                break
            peak = max(data)
            peaks.append(peak)
            expected = i*RATE + RATE//2
            if peak > 100:
                actual = i*RATE + next(j for j, v in enumerate(data) if v >= peak*0.5)
                offsets.append(actual-expected)
                trace.append((i,expected,actual,actual-expected,peak))
            else:
                trace.append((i,expected,"","",peak))
    if args.trace:
        with open(args.trace,"w",newline="") as log:
            writer=csv.writer(log)
            writer.writerow(("second","expected_frame","observed_frame","offset_frames","peak_pcm16"))
            writer.writerows(trace)
    if not offsets:
        raise ValueError("No markers detected")
    with open(args.wav, "rb") as source:
        digest=hashlib.sha256()
        for block in iter(lambda: source.read(1048576), b""):
            digest.update(block)
    print(json.dumps(dict(frames=total, seconds=total/RATE, sha256=digest.hexdigest(),
        expected_markers=SECONDS, detected_markers=len(offsets), min_peak=min(peaks), max_peak=max(peaks),
        first_offset_frames=offsets[0], last_offset_frames=offsets[-1],
        first_offset_ms=offsets[0]*1000/RATE, last_offset_ms=offsets[-1]*1000/RATE,
        drift_ms=(offsets[-1]-offsets[0])*1000/RATE,
        max_deviation_from_first_frames=max(abs(v-offsets[0]) for v in offsets)), indent=2))
