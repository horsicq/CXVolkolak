"""Exercise CXVolkolak against a local, opt-in corpus without publishing samples."""

import argparse
import concurrent.futures
import csv
import fnmatch
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


ROUTE = re.compile(r"^Script: ([^\r\n]+)", re.MULTILINE)


def digest(path):
    with path.open("rb") as source:
        sha256 = hashlib.sha256()
        for block in iter(lambda: source.read(1024 * 1024), b""):
            sha256.update(block)
    return sha256.hexdigest()


def candidate_files(root):
    """Use only application sources with a local provenance record."""
    catalog = root / "installers/catalog-originals"
    if (catalog / "manifest.json").is_file():
        rows = json.loads((catalog / "manifest.json").read_text(encoding="utf-8-sig"))
        yield from (catalog / row["origin"] for row in rows)
    staged = root / "volkolak-regressions/manifest.json"
    if staged.is_file():
        for row in json.loads(staged.read_text(encoding="utf-8-sig")):
            if row.get("kind") == "application":
                yield root / row["sample"]
    packers = root / "pe_packers"
    if (packers / "manifest.csv").is_file():
        with (packers / "manifest.csv").open(encoding="utf-8-sig", newline="") as records:
            for row in csv.DictReader(records):
                if row["Kind"] == "upstream self-packed example" and row["Origin"]:
                    yield packers / row["Path"]


def command(arguments, cwd, timeout):
    try:
        result = subprocess.run(arguments, cwd=cwd, stdin=subprocess.DEVNULL, capture_output=True,
                                timeout=timeout, encoding="utf-8", errors="replace")
        return result.returncode, result.stdout + result.stderr
    except subprocess.TimeoutExpired as error:
        output = [value.decode("utf-8", "replace") if isinstance(value, bytes) else (value or "")
                  for value in (error.stdout, error.stderr)]
        return None, "".join(output) + "\nTimed out\n"


def inspect(task):
    program, fixture, cwd, timeout = task
    code, output = command([*program, "--scan", str(fixture)], cwd, timeout)
    match = ROUTE.search(output)
    return fixture, match.group(1).strip().replace("\\", "/") if match and code == 0 else None, code, output


def stage_guest_files(source, guest, companion_directory, staged_inputs, guest_name):
    if companion_directory:
        companion = Path(companion_directory)
        for path in companion.rglob("*"):
            if path.is_symlink():
                continue
            target = guest / path.relative_to(companion)
            if path.is_dir():
                target.mkdir(parents=True, exist_ok=True)
            elif path.is_file():
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(path, target)
                staged_inputs[target] = digest(target)
    guest_input = guest / (guest_name or source.name)
    shutil.copyfile(source, guest_input)
    return guest_input


def unpack(task):
    program, source, script, settings, emulators, script_runner, scripts, cwd, timeout = task
    expected = settings.get("expected_sha256", {})
    timeout = int(settings.get("timeout", timeout))
    input_hash = digest(source)
    case_root = Path(tempfile.mkdtemp(prefix="case-", dir=cwd))
    output = case_root / "extracted"
    role = settings.get("emulator")
    staged_inputs = {}
    guest_input = None
    if settings.get("runner") == "script" and script_runner:
        output.mkdir()
        guest_input = stage_guest_files(source, output, settings.get("companion_directory"), staged_inputs,
                                       settings.get("guest_name"))
        argv = [str(script_runner), "--emul", "--script", str(scripts / script)]
        if settings.get("format"):
            argv += ["--format", settings["format"]]
        if settings.get("image_base"):
            argv += ["--image-base", settings["image_base"]]
        if settings.get("options"):
            argv += ["--options", settings["options"]]
        code, log = command([*argv, str(guest_input), *settings.get("arguments", [])], output, timeout)
    elif settings.get("runner") == "script":
        code, log = 3, "Configure xxdebug-script for direct fixture replays."
    elif role and role in emulators:
        guest = case_root / "guest"
        guest.mkdir()
        guest_input = stage_guest_files(source, guest, settings.get("companion_directory"), staged_inputs,
                                       settings.get("guest_name"))
        mode = settings.get("mode", "--script")
        if mode not in ("--script", "--ui-script"):
            raise ValueError(f"Unsupported emulator script mode: {mode}")
        argv = [str(emulators[role]), "--workdir", str(guest), "--max-steps", str(int(settings.get("max_steps", 250000000))),
                mode, str(scripts / script)]
        if settings.get("guest_admin"):
            argv.append("--guest-admin")
        if settings.get("guest_native_amd64"):
            argv.append("--guest-native-amd64")
        if settings.get("destination_drive") == "D":
            output.mkdir()
            argv += ["--mount", f"D={output}"]
        else:
            output = guest
        if settings.get("options"):
            argv += ["--script-options", settings["options"]]
        code, log = command([*argv, "--", str(guest_input), *settings.get("arguments", [])], case_root, timeout)
    elif role:
        code, log = 3, f"Configure the private {role} emulator to replay this fixture."
    else:
        argv = [*program, "--unpack", "--output-dir", str(output)]
        if settings.get("options"):
            argv += ["--script-options", settings["options"]]
        code, log = command([*argv, str(source)], case_root, timeout)
    (case_root / "run.txt").write_text(log, encoding="utf-8")
    files = {}
    for path in sorted(output.rglob("*")):
        if not path.is_file() or path.is_symlink() or path == guest_input:
            continue
        sha256 = digest(path)
        name = path.relative_to(output).as_posix()
        if sha256 != staged_inputs.get(path):
            files[name] = sha256
    if digest(source) != input_hash:
        status = "original-changed"
    elif code == 3:
        status = "external-emulator-required"
    elif code is None:
        status = "timeout"
    elif code != 0:
        status = "unpack-failed"
    elif settings.get("expected_log") and settings["expected_log"] not in log:
        status = "expected-log-missing"
    elif settings.get("expected_log") and not expected and not files:
        status = "verified-in-memory"
    elif not files or all(value == input_hash for value in files.values()):
        status = "no-unpacked-payload"
    elif any(not any(fnmatch.fnmatchcase(path.casefold(), name.casefold()) and digest == sha256.lower()
                     for path, digest in files.items()) for name, sha256 in expected.items()):
        status = "payload-mismatch"
    else:
        status = "verified" if expected else "payload-produced"
    return dict(script=script, status=status, exit_code=code, input_sha256=input_hash,
                outputs=files, provenance=settings.get("kind", "application"), log=str(case_root / "run.txt"))


def read_manifest(root, scripts, name):
    manifest = root / name
    if not manifest.exists():
        return {}
    entries = json.loads(manifest.read_text(encoding="utf-8-sig"))
    fixtures = {}
    for entry in entries:
        script = entry["script"]
        if script not in scripts:
            raise ValueError(f"Unknown script in private fixture manifest: {script}")
        sample = (root / entry["sample"]).resolve()
        if not sample.is_relative_to(root) or not sample.is_file():
            raise ValueError(f"Fixture is missing or outside the corpus: {entry['sample']}")
        if entry.get("input_sha256") and digest(sample) != entry["input_sha256"].lower():
            raise ValueError(f"Fixture input hash differs from the manifest: {entry['sample']}")
        guest_name = entry.get("guest_name")
        if guest_name is not None and (not isinstance(guest_name, str) or
                                       not re.fullmatch(r"[a-zA-Z0-9_-]+\.[a-zA-Z0-9]+", guest_name)):
            raise ValueError(f"Invalid staged guest name: {guest_name!r}")
        if entry.get("companion_directory"):
            companion = (root / entry["companion_directory"]).resolve()
            if not companion.is_relative_to(root) or not companion.is_dir():
                raise ValueError(f"Companion media is missing or outside the corpus: {companion}")
            entry["companion_directory"] = str(companion)
        fixtures[(script, sample)] = entry
    return fixtures


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("program", "database", "scripts", "samples", "report", "work"):
        parser.add_argument(f"--{name}", type=Path, required=True)
    parser.add_argument("--tier", choices=("applications", "fixtures", "all"), default="applications")
    parser.add_argument("--script-runner", type=Path)
    parser.add_argument("--emulator", action="append", default=[], metavar="ROLE=PROGRAM")
    parser.add_argument("--only-script", action="append", default=[], metavar="FORMAT/FILE.ds")
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--timeout", type=int, default=60)
    parser.add_argument("--audit-only", action="store_true", help="Discover fixtures without running unpack")
    options = parser.parse_args()
    root = options.samples.resolve(strict=True)
    scripts = {path.relative_to(options.scripts).as_posix() for path in options.scripts.rglob("*.ds")}
    if not scripts:
        parser.error("The script directory contains no .ds files")
    options.work.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix="private-", dir=options.work.resolve()))
    program = [str(options.program.resolve()), "--db", str(options.database.resolve()), "--scripts", str(options.scripts.resolve())]
    application_inputs = options.tier != "fixtures"
    explicit = read_manifest(root, scripts, "volkolak-private-fixtures.json") if application_inputs else {}
    if options.tier != "applications":
        supplement = read_manifest(root, scripts, "volkolak-unpackme-fixtures.json")
        if options.tier == "fixtures" and not supplement:
            parser.error("The fixture tier needs a populated volkolak-unpackme-fixtures.json")
        explicit.update(supplement)
    if options.only_script:
        requested = set(options.only_script)
        if not requested.issubset(scripts):
            parser.error("--only-script includes an unknown script")
        scripts = requested
        explicit = {key: value for key, value in explicit.items() if key[0] in scripts}
    emulators = {role: Path(path).resolve(strict=True) for role, path in
                 (option.split("=", 1) for option in options.emulator)}
    previous_hashes = set()
    candidates = []
    pinned = {path for (_, path) in explicit}
    only_pins = not application_inputs or (options.only_script and {script for script, _ in explicit} == scripts)
    available = pinned if only_pins else set(candidate_files(root)) | pinned
    for path in sorted(available):
        path = path.resolve()
        if not path.is_relative_to(root) or not path.is_file():
            raise ValueError(f"Real application fixture is missing or outside the corpus: {path}")
        sha256 = digest(path)
        if sha256 not in previous_hashes:
            candidates.append(path)
            previous_hashes.add(sha256)
    discovered = {script: [] for script in sorted(scripts)}
    scan_errors = []
    routes = {}
    pool_size = max(1, options.jobs)
    with concurrent.futures.ThreadPoolExecutor(pool_size) as pool:
        tasks = ((program, path, work, options.timeout) for path in candidates)
        for path, route, code, log in pool.map(inspect, tasks):
            routes[path] = route
            if code != 0:
                scan_errors.append({"sample": path.relative_to(root).as_posix(), "exit_code": code, "log": log})
            if route in scripts:
                discovered[route].append(path)
    results = []
    tasks = []
    known_routes = {digest(path): route for path, route in routes.items()}
    for script, matches in discovered.items():
        pinned = [path for routed, path in explicit if routed == script]
        case_paths = list(dict.fromkeys(pinned or matches[:1]))
        if not case_paths:
            results.append(dict(script=script, status="missing-fixture"))
        else:
            for path in case_paths:
                settings = explicit.get((script, path), {})
                if not (settings.get("emulator") or settings.get("runner") == "script") and path not in matches and not any(
                    digest(path) == digest(other) for other in matches):
                    results.append(dict(script=script, sample=path.relative_to(root).as_posix(), status="route-mismatch"))
                elif options.audit_only:
                    results.append(dict(script=script, sample=path.relative_to(root).as_posix(), status="mapped",
                                        provenance=settings.get("kind", "application"),
                                        die_route=known_routes.get(digest(path))))
                else:
                    tasks.append((program, path, script, settings, emulators,
                                  options.script_runner.resolve() if options.script_runner else None,
                                  options.scripts.resolve(), work, options.timeout))
    with concurrent.futures.ThreadPoolExecutor(pool_size) as pool:
        for task, result in zip(tasks, pool.map(unpack, tasks)):
            result["sample"] = task[1].relative_to(root).as_posix()
            result["die_route"] = known_routes.get(result["input_sha256"])
            results.append(result)
    results.sort(key=lambda result: (result["script"], result.get("sample", "")))
    options.report.parent.mkdir(parents=True, exist_ok=True)
    options.report.write_text(json.dumps({"unique_inputs": len(candidates), "scan_errors": scan_errors,
                                          "cases": results}, indent=2) + "\n", encoding="utf-8")
    passed = {"mapped"} if options.audit_only else {"verified", "verified-in-memory", "payload-produced"}
    if options.tier == "fixtures" and not options.only_script:
        # The fixture tier supplements the application tier. Combined auditing checks all gaps.
        passed.add("missing-fixture")
    print(f"Private corpus: {len(scripts)} scripts, {len(candidates)} unique inputs, {len(scan_errors)} scan failures")
    for status in sorted({result["status"] for result in results}):
        print(f"{status}: {sum(result['status'] == status for result in results)}")
    print(f"Report: {options.report}")
    return int(bool(scan_errors) or any(result["status"] not in passed for result in results))


if __name__ == "__main__":
    raise SystemExit(main())
