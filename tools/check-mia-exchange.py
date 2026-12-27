"""Exercise the installed local exchange in fresh processes and create a portable demo."""
import argparse
from array import array
from copy import deepcopy
import hashlib
import json
import math
from pathlib import Path
import shutil
import subprocess
import wave

RATE = 44100
PROJECT, TRACK, SOURCE, LEFT, TARGET, RIGHT, VERSION, OTHER = (
    f"60606060-6000-4000-8000-{i:012d}" for i in range(1, 9)
)
START, OFFSET, LENGTH = 66150, 33075, RATE


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def samples(path):
    with wave.open(str(path), "rb") as f:
        assert (f.getnchannels(), f.getsampwidth(), f.getframerate()) == (2, 2, RATE)
        return array("h", f.readframes(f.getnframes()))


def wav(path, pcm):
    with wave.open(str(path), "wb") as f:
        f.setparams((2, 2, RATE, 0, "NONE", ""))
        f.writeframes(pcm.tobytes())


def write_json(path, obj):
    path.write_text(json.dumps(obj, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")


def inventory(directory):
    return {f.name: digest(f) for f in directory.iterdir() if f.is_file()}


def verify(exe, out):
    out.mkdir(parents=True, exist_ok=False)
    demo, work = out / "Demo", out / "work"
    work.mkdir()
    project = work / "Fragment.maxstudio"
    original = work / (SOURCE + ".wav")
    pcm = array("h")
    for i in range(RATE * 3):
        frequency = (220, 275, 330, 385, 440, 495)[i // (RATE // 2)]
        phase = 2 * math.pi * frequency * i / RATE
        envelope = min(1, min(i % (RATE // 2), RATE // 2 - i % (RATE // 2)) / 100)
        pcm.extend(int(envelope * (5500 * math.sin(phase) + h * math.sin(2 * phase))) for h in (900, 1400))
    wav(original, pcm)
    project.write_text(
        f'MAXSTUDIO 4 {PROJECT} 1 0 "{TARGET}" 0 0\n'
        f'{TRACK} "Three phrases" "" 3 0 0 ""\n0 0 0 0 0\n'
        f'{LEFT} {SOURCE} 0 0 44100 0 132300 0 0 0\n'
        f'{TARGET} {SOURCE} 44100 11025 88200 0 132300 0 0 0\n'
        f'{RIGHT} {SOURCE} 132300 22050 44100 0 132300 0 0 0\n0\n',
        encoding="utf-8")
    def run(cmd, *args, error=None):
        result = subprocess.run([exe, cmd, project, *map(str, args)], capture_output=True)
        output = (result.stdout + result.stderr).decode("utf-8", "replace").strip()
        if error:
            assert result.returncode != 0 and error in output, (cmd, result.returncode, output)
        else:
            assert result.returncode == 0, (cmd, result.returncode, output)
        return output

    run("select", TRACK, TARGET, START, LENGTH)
    run("render", out / "before.wav")
    package, response = out / "request", out / "response"
    run("request", package, "Soften the selected phrase with a 5 Hz tremolo.")
    req = json.loads((package / "request.json").read_bytes())
    scope = req["scope"]
    for key, value in dict(projectId=PROJECT, trackId=TRACK, clipId=TARGET, sourceTakeId=SOURCE,
                           versionId=SOURCE, timelineStart=START, sourceOffset=OFFSET, duration=LENGTH,
                           timebaseHz=RATE, unit="frame", sourceSha256=digest(original),
                           versionSha256=digest(original), fragmentSha256=digest(package / "source.wav")).items():
        assert scope[key] == value, (key, scope[key], value)
    dry = samples(package / "source.wav")
    assert dry == pcm[OFFSET * 2:(OFFSET + LENGTH) * 2]
    shutil.copytree(work, demo)
    response.mkdir()
    processed = array("h", (int(v * (.45 + .25 * math.cos(2 * math.pi * 5 * (i // 2) / RATE)))
                            for i, v in enumerate(dry)))
    wav(response / "processed.wav", processed)
    reply = dict(schema="maxstudio.mia.response/1", requestId=req["requestId"], scope=scope,
                 newVersionId=VERSION, status="ready", audioFile="processed.wav",
                 audioSha256=digest(response / "processed.wav"), audioFormat=req["audioFormat"])
    write_json(response / "response.json", reply)
    bad = out / "invalid"
    shutil.copytree(response, bad)
    initial = inventory(work)
    rejection = {}
    for key, value, error in (
            ("requestId", OTHER, "Unknown request"), ("projectId", OTHER, "scope"),
            ("trackId", OTHER, "scope"), ("clipId", OTHER, "scope"), ("sourceTakeId", OTHER, "scope"),
            ("versionId", OTHER, "scope"), ("timelineStart", START + 1, "range"),
            ("sourceOffset", OFFSET + 1, "range"), ("duration", LENGTH - 1, "range"),
            ("timebaseHz", 48000, "range"), ("audioSha256", "0" * 64, "hash")):
        changed = deepcopy(reply)
        (changed["scope"] if key in scope else changed)[key] = value
        write_json(bad / "response.json", changed)
        rejection[key] = run("apply", bad, error=error)
        assert inventory(work) == initial
    wav(bad / "processed.wav", processed[:-2])
    write_json(bad / "response.json", {**reply, "audioSha256": digest(bad / "processed.wav")})
    rejection["shortWav"] = run("apply", bad, error="duration")
    assert inventory(work) == initial
    # Select another clip to prove that receiving targets the persisted request.
    run("select", TRACK, RIGHT, 132300, 100)
    prior = project.read_text(encoding="utf8").splitlines()
    run("apply", response)
    after = project.read_text(encoding="utf8").splitlines()
    assert after[0] == prior[0] and after[3] == prior[3] and after[5] == prior[5]
    assert after[4] == prior[4][:-2] + f'"{VERSION}"'
    active = samples(work / (VERSION + ".wav"))
    assert active == pcm[:2*OFFSET] + processed + pcm[2*(OFFSET+LENGTH):]
    assert digest(original) == initial[original.name]
    accepted = inventory(work)
    assert "already applied" in run("apply", response)
    assert accepted == inventory(work)
    shutil.copyfile(response / "processed.wav", bad / "processed.wav")
    write_json(bad / "response.json", {**reply, "newVersionId": OTHER})
    rejection["conflictingReplay"] = run("apply", bad, error="Conflicting")
    assert inventory(work) == accepted
    run("render", out / "after.wav")
    before, after = (samples(out / name) for name in ("before.wav", "after.wav"))
    begin, end = START * 2, (START + LENGTH) * 2
    assert len(before) == len(after) == 176400 * 2
    assert before[:begin] == after[:begin] and before[end:] == after[end:]
    peak = max(abs(a-b) for a, b in zip(before[begin:end], after[begin:end]))
    assert peak > 100
    run("undo")
    run("render", out / "undo.wav")
    assert digest(out / "undo.wav") == digest(out / "before.wav")
    undone = inventory(work)
    assert "already applied" in run("apply", response) and inventory(work) == undone
    report = dict(requestId=req["requestId"], scope=scope, newVersionId=VERSION, rejected=rejection,
                  originalWavSha256=digest(original), processedWavSha256=reply["audioSha256"],
                  beforeMixSha256=digest(out / "before.wav"), afterMixSha256=digest(out / "after.wav"),
                  undoMixSha256=digest(out / "undo.wav"), checkedMixFrames=len(before)//2,
                  changedRange=[START, START+LENGTH], maxDeltaInsidePCM16=peak, maxDeltaOutsidePCM16=0,
                  unchangedNeighborClips=[LEFT, RIGHT], repeatedApply="already applied")
    write_json(out / "evidence.json", report)
    print("PASS: saved selection, IDs, dry samples, validated replies, exact mix isolation and Undo")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("out", type=Path, help="new directory for demo, exchange and measurements")
    args = parser.parse_args()
    verify(args.exe.resolve(strict=True), args.out.resolve())
