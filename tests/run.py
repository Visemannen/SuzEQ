"""Build and check SuzEQ locally. No DAW, audio device, installation or test dependencies."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "out"
PROBE = OUT / "host/Release/probe.exe"
VST = Path("SuzEQ_artefacts/Release/VST3/SuzEQ.vst3")
def check(ok, message):
    if not ok:
        raise ValueError(message)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def build(source, dest, targets):
    subprocess.run(["cmake", "-S", source, "-B", dest, "-A", "x64",
                    "-DSUZEQ_JUCE:PATH=" + (ROOT/"third_party/JUCE").as_posix()],
                   cwd=ROOT, check=True, timeout=600)
    subprocess.run(["cmake", "--build", dest, "--config", "Release", "--target",
                    *targets, "--parallel", "1", "--", "/nr:false"],
                   cwd=ROOT, check=True, timeout=900)


def probe(plugin, folder, name, *options):
    result = subprocess.run([PROBE, plugin, *options], cwd=ROOT, text=True, timeout=120,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    (folder / name).write_text(result.stdout, encoding="utf-8")
    check(result.returncode == 0, f"probe failed ({result.returncode}): {folder / name}")
    lines = result.stdout.splitlines()
    check(lines and re.fullmatch(r"SuzEQ .+ / Wiseman", lines[0]), "incorrect product")
    return lines[1:]


def compare_params(actual, expected):
    check(len(actual) == len(expected) == 155, "missing or additional parameter")
    for idx, (row, old) in enumerate(zip(actual, expected)):
        check(row == old, f"parameter row {idx} changed: {old} -> {row}")
    check(len({row.split("\t")[1] for row in actual[1:]}) == 154, "duplicate parameter ID")


def parse_measurement(line):
    label, stats = line.split(" bad=", 1)
    count, *rest = stats.split()
    bad, size = map(int, count.split("/"))
    fields = dict(item.split("=") for item in rest)
    values = {key: float(value) for key, value in fields.items()}
    check(size > 0 and 0 <= bad <= size, "bad sample count: " + line)
    check(all(math.isfinite(x) for x in values.values()), "invalid metric: " + line)
    if bad == 0:
        check({"rmsGain_dB", "dc", "maxDiff", "peak"} <= values.keys(), "missing metric")
    return label, bad, size, values


def compare_audio(actual, expected, *, original=False):
    """Keep defects visible separately from measurements that must stay unchanged."""
    check(len(actual) == len(expected), "missing or unexpected output lines")
    known = {}
    measurements = 0

    def issue(group, index):
        known.setdefault(group, []).append(index)

    for index, (line, old) in enumerate(zip(actual, expected), start=2):
        if old.startswith("bench "):
            check(line.partition(" msPerBlock=")[0] == old.partition(" msPerBlock=")[0],
                  "missing benchmark")
            continue  # timing varies by system load
        if old.startswith("mono->2 "):
            if line == old:
                check(original, "mono should feed both outputs on new instances")
                issue("mono-stereo", index)
            else:
                check(line == "mono->2 L=0.1250000 R=0.1250000", line)
            continue
        if " bad=" not in old:
            check(line == old, f"line {index}: {old} -> {line}")
            continue
        measurements += 1
        name, bad, size, values = parse_measurement(line)
        old_name, old_bad, old_size, previous = parse_measurement(old)
        check((name, size) == (old_name, old_size), f"unexpected case on line {index}")
        if bad:
            check(original and old_bad == bad, f"unexpected invalid audio: {line}")
            issue("shelf-nonfinite", index)
            continue
        if old_bad:
            # Newly finite output still needs level and recovery checks.
            check(values["peak"] < 4, "unexpected recovered peak: " + line)
            if name.startswith("disabled after"):
                # The oversampler delays/rotates phase even with the band off.
                # shelfSweep checks samples against a matching flat signal.
                check(abs(values["rmsGain_dB"]) < .01, "bypass level: " + line)
            elif name.startswith("back to"):
                check(values["maxDiff"] < .0001, "failed to recover: " + line)
            else:
                check(values["peak"] > .0001, "silent shelf: " + line)
                # At the corner frequency a shelf must provide half its gain in dB.
                # Tilt combines equal and opposite shelves. The rate sweep uses sr/48.
                if match := re.match(r"type=(3|4|7) gain=(-?\d+) Q10", name):
                    target = 0 if match[1] == "7" else int(match[2]) / 2
                    check(abs(values["rmsGain_dB"] - target) < .01, "wrong corner: " + line)
                elif " sr=" not in name or " sr=48000 " in name:
                    check(abs(values["rmsGain_dB"] - 6) < .01, "wrong corner: " + line)
            continue
        if name == "after off-state recall + reprepare":
            if values["maxDiff"] < .0001 and abs(values["rmsGain_dB"]) < .01:
                continue
            check(original, "disabled band audible after reprepare: " + line)
            issue("off-state-recall", index)
        if cut := re.fullmatch(r"(Low|High)Cut slopeIndex=([02]) (@1k|stopband)", name):
            if not original:
                # Independent bilinear Butterworth magnitude, not the product cascade.
                low = cut[1] == "Low"
                hz = 1000 if cut[3] == "@1k" else (250 if low else 4000)
                ratio = math.tan(math.pi*hz/48000) / math.tan(math.pi*1000/48000)
                power = (1/ratio if low else ratio) ** (2 * (int(cut[2])+1))
                target = -10*math.log10(1+power)
                check(abs(values["rmsGain_dB"] - target) < .01 and abs(values["dc"]) < .00001
                      and 0 < values["peak"] < .101, "wrong cut response: " + line)
                continue
            issue("cut-6-18", index)
        if name.startswith("SAT 12dB char=1"):
            if not original:
                check(abs(values["dc"]) < .000001, "asymmetric DC: " + line)
                # Compare AC power with v1 after subtracting its measured DC power.
                offset = previous["dc"]
                power = .125 * 10**(previous["rmsGain_dB"]/10) - offset**2
                previous["rmsGain_dB"] = 10*math.log10(power/.125)
                previous["dc"] = 0.
                # A DC shift changes peak and max difference, plus a small phase term.
                for field in ("peak", "maxDiff"):
                    target = previous.pop(field) + offset
                    check(abs(values.pop(field)-target) < .001, "wrong SAT envelope: " + line)
            elif abs(values["dc"]) > .001:
                issue("asymmetric-dc", index)
        check(values.keys() == previous.keys(), "changed metrics: " + line)
        for key, baseline in previous.items():
            tolerance = .01 if "dB" in key else .00001
            if "dB" in key and baseline < -110:
                # The exact position of the numerical noise floor is not meaningful.
                check(values[key] < -110, f"noise floor rose: {line}")
            else:
                check(abs(values[key] - baseline) <= tolerance,
                      f"line {index}: {key} {baseline} -> {values[key]} ({name})")
    check(measurements == 119, "incomplete measurement set")
    return known


def test_plugin(plugin):
    label = "candidate"
    folder = OUT / "reports" / label
    folder.mkdir(parents=True, exist_ok=True)
    info = (plugin / "Contents/Resources/moduleinfo.json").read_text(encoding="utf-8")
    ids = re.findall(r'"CID"\s*:\s*"([A-Fa-f0-9]+)"', info)
    check(ids == ["ABCDEF019182FAEB57697365537A4551", "ABCDEF011234ABCD57697365537A4551"],
          "VST3 class ID changed")
    module_hash = digest((plugin / "Contents/x86_64-win/SuzEQ.vst3").read_bytes())
    print(f"\n{label}: {module_hash}", flush=True)
    params = probe(plugin, folder, "parameters.txt", "--parameters")
    compare_params(params, (ROOT / "audit/parameters.tsv").read_text().splitlines())
    extended = probe(plugin, folder, "extended.txt", "--extended")
    check(len(extended) == len(set(extended)) == 84 and all(s.startswith("PASS ") for s in extended),
          "extended test set incomplete")
    audio = probe(plugin, folder, "audio.txt")
    known = compare_audio(audio, (ROOT / "tests/reference/response.txt").read_text().splitlines()[1:])
    summary = dict(module_sha256=module_hash, parameters=154, extended=84,
                   measurements=119, known_issue_lines=known)
    transport = probe(plugin, folder, "transport.txt", "--transport")
    check(len(set(transport)) == 4 and len(transport) == 4, "incomplete VST3 transport matrix")
    summary["transport_cases"] = len(transport)
    dc = probe(plugin, folder, "dc.txt", "--dc")
    check(len(dc) == len(set(dc)) == 40 and all(s.startswith("PASS dc ") for s in dc),
          "incomplete DC matrix")
    summary["dc_cases"] = len(dc)
    summary["max_abs_dc"] = max(abs(float(n)) for row in dc for n in row.split()[-2:])
    print(f"40 DC cases, max residual {summary['max_abs_dc']:.9g}")
    sweeps = probe(plugin, folder, "shelves.txt", "--shelves")
    check(len(set(sweeps)) == 60 and all(s.startswith("PASS shelf ") for s in sweeps),
          "incomplete shelf sweeps")
    summary["shelf_sweeps"] = 60
    recalls = probe(plugin, folder, "recall.txt", "--recall")
    check(len(set(recalls)) == 40 and all(s.startswith("PASS recall ") for s in recalls),
          "incomplete recall checks")
    summary["recall_sequences"] = 40
    print("60 shelf sweeps, 40 recall sequences with four states each")
    (folder / "summary.json").write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    print("154 parameters, 2 class IDs, 84 extended checks, 119 measurement windows")
    for key, rows in known.items():
        print(f"KNOWN {key}: {len(rows)} affected rows")
    print(f"Reports: {folder}")
    return known


def release_bundle(path):
    built=OUT/"plugin"/VST
    if path is None:
        return built
    bundle=path.resolve()
    check(bundle.is_relative_to(OUT) and bundle.name=="SuzEQ.vst3","local release bundle required")
    for item in ("Contents/x86_64-win/SuzEQ.vst3","Contents/Resources/moduleinfo.json"):
        check((bundle/item).read_bytes()==(built/item).read_bytes(),
              "unpacked candidate differs from the current build: "+item)
    return bundle


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bundle", type=Path, help="test an unpacked local copy of the exact Release VST3")
    parser.add_argument("--strict", action="store_true", help="fail if known issues remain in candidate")
    args = parser.parse_args()
    subprocess.run([sys.executable, "-B", "-m", "unittest", "discover", "-s", "tests"],
                   cwd=ROOT, check=True)
    for name, expected in {
        "audit/parameters.tsv": "b911486a2e6877ca73561b680040822524904dd75a9949f6ef96efca4d37f5c7",
        "tests/reference/response.txt": "e460f8c3547c2cb789889d6ef66f1a05ef8a71ff3e304f480f95056304efbb47",
        "tests/reference/v1-scene-0.bin": "52b82b0a06fba3bff75d4c05bdcc86d691556c7e8ffdf7fc6a86ad63f1d21f1e",
        "tests/reference/v1-scene-1.bin": "3bb9c968d5674194c260be80f9bf7c41e3708c26933abdabd3b79e7cfdf920a0",
        "tests/reference/v1-scene-2.bin": "ae0e212f65ce52c9ca7f577b5cd89d81ae70abc5cf2c3b4ee60c0ee153ed8e69",
        "tests/reference/v1-scene-3.bin": "ded5182eb5c2063cbe5f6fa15ca9c4946807c212cbe2866d24ffb4470580eb62"
    }.items():
        check(digest((ROOT / name).read_bytes()) == expected, name + " changed")
    build("audit/host", "out/host", ["probe"])
    build(".", "out/plugin", ["SuzEQ_VST3", "SuzEQ_Standalone", "SuzEQChecks"])
    bundle = release_bundle(args.bundle)
    subprocess.run([OUT / "plugin/Release/SuzEQChecks.exe"], cwd=ROOT, check=True, timeout=120)
    subprocess.run([OUT / "plugin/Release/SuzEQChecks.exe", "--vst-export", bundle],
                   cwd=ROOT, check=True, timeout=120)
    subprocess.run([PROBE, bundle, "--recover-banks"], cwd=ROOT, check=True, timeout=120)
    subprocess.run([sys.executable, "-B", "tests/export_files.py"], cwd=ROOT, check=True, timeout=120)
    known = test_plugin(bundle)
    if known:
        print("No unexpected differences. Known v1.0 issues remain. Not a release approval.")
        return 2 if args.strict else 0
    print("All checks passed.")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        print(f"FAILED: {error}", file=sys.stderr)
        sys.exit(1)
