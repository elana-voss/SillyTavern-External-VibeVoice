"""cuda_redist.py - NVIDIA's CUDA toolkit parts for the release build, from
NVIDIA's own redistributable archives (developer.download.nvidia.com), and
the runtime libraries the built server needs, copied beside it.

  python tools/cuda_redist.py fetch <version> <folder> <component>...
      Reads redistrib_<version>.json, downloads each component's archive for
      this system, checks its sha256 and unpacks it into <folder> (one tree,
      as an installed toolkit: bin/, include/, lib/; on Linux also
      targets/x86_64-linux/ linking to them, where nvcc looks). Each component's
      licence text goes to <folder>/licenses/<component>.txt.

  python tools/cuda_redist.py bundle <toolkit folder> <installed folder>
      Every library in <installed folder>/bin needs (dumpbin /dependents on
      Windows, in the Visual Studio environment; readelf -d on Linux) that
      the toolkit holds (bin/ or, from CUDA 13, bin/x64/ on Windows; lib/ on
      Linux) or, on Windows,
      Visual Studio's C++ runtime folders (VCToolsRedistDir's
      x64/Microsoft.VC*.CRT and x64/Microsoft.VC*.OpenMP, never System32)
      hold is copied into bin/, its own dependencies followed. The system's
      own libraries (SYSTEM_DLLS, SYSTEM_SOS; the driver's nvcuda.dll and
      libcuda.so.1 among them) stay the system's. NVIDIA's licence texts go
      to <installed folder>/licenses/. Prints each copy; exits 1 naming any
      library found neither in those folders nor among the system's, or
      when nothing was copied.
"""
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tarfile
import urllib.request
import zipfile
from pathlib import Path

BASE = "https://developer.download.nvidia.com/compute/cuda/redist/"
WINDOWS = sys.platform == "win32"
PLATFORM = "windows-x86_64" if WINDOWS else "linux-x86_64"
# The system's own libraries, never bundled: Windows' DLLs (and its api-ms-win-*
# and ext-ms-win-* sets) with the driver's nvcuda.dll; glibc's, the GCC
# runtime every Linux has, the kernel's vdso and the driver's libcuda.so.1.
SYSTEM_DLLS = {"kernel32.dll", "advapi32.dll", "ws2_32.dll", "ntdll.dll", "user32.dll",
               "gdi32.dll", "shell32.dll", "ole32.dll", "oleaut32.dll", "bcrypt.dll",
               "crypt32.dll", "version.dll", "shlwapi.dll", "psapi.dll", "dbghelp.dll",
               "setupapi.dll", "iphlpapi.dll", "winmm.dll", "nvcuda.dll"}
SYSTEM_DLL_PREFIXES = ("api-ms-win-", "ext-ms-win-")
SYSTEM_SOS = {"libc.so.6", "libm.so.6", "libdl.so.2", "libpthread.so.0", "librt.so.1",
              "ld-linux-x86-64.so.2", "libstdc++.so.6", "libgcc_s.so.1",
              "linux-vdso.so.1", "libcuda.so.1"}


def is_system(name):
    if WINDOWS:
        name = name.lower()
        return name in SYSTEM_DLLS or name.startswith(SYSTEM_DLL_PREFIXES)
    return name in SYSTEM_SOS


def download(url, dest, sha256):
    digest = hashlib.sha256()
    with urllib.request.urlopen(url, timeout=60) as r, open(dest, "wb") as f:
        while chunk := r.read(1 << 20):
            digest.update(chunk)
            f.write(chunk)
    if digest.hexdigest() != sha256:
        sys.exit(f"{url}: sha256 {digest.hexdigest()}, the manifest says {sha256}")


def strip_top(name):
    """The archive's top folder (e.g. cuda_nvcc-...-archive/) dropped."""
    parts = name.split("/", 1)
    return parts[1] if len(parts) == 2 else ""


def unpack(archive, folder, component):
    """Unpacks into folder; the top-level LICENSE goes to licenses/."""
    licence = folder / "licenses" / f"{component}.txt"
    licence.parent.mkdir(parents=True, exist_ok=True)
    if archive.suffix == ".zip":
        with zipfile.ZipFile(archive) as z:
            for info in z.infolist():
                rel = strip_top(info.filename)
                if not rel or info.is_dir():
                    continue
                target = licence if rel == "LICENSE" else folder / rel
                target.parent.mkdir(parents=True, exist_ok=True)
                with z.open(info) as src, open(target, "wb") as dst:
                    shutil.copyfileobj(src, dst)
        return
    with tarfile.open(archive) as t:
        members = []
        for m in t.getmembers():
            rel = strip_top(m.name)
            if not rel:
                continue
            if rel == "LICENSE":
                licence.write_bytes(t.extractfile(m).read())
                continue
            m.name = rel
            if m.islnk():
                m.linkname = strip_top(m.linkname)
            members.append(m)
        t.extractall(folder, members=members, filter="data")


def fetch(version, folder, components):
    folder = Path(folder)
    folder.mkdir(parents=True, exist_ok=True)
    with urllib.request.urlopen(f"{BASE}redistrib_{version}.json", timeout=60) as r:
        manifest = json.load(r)
    for component in components:
        entry = manifest.get(component, {}).get(PLATFORM)
        version_of = manifest.get(component, {}).get("version")
        if entry is None:
            sys.exit(f"{component}: not in redistrib_{version}.json for {PLATFORM}")
        rel = entry["relative_path"]
        archive = folder / Path(rel).name
        download(BASE + rel, archive, entry["sha256"])
        unpack(archive, folder, component)
        archive.unlink()
        print(f"{component} {version_of}")
    if not WINDOWS:
        # nvcc.profile looks in targets/x86_64-linux/{include,lib} (an
        # installed toolkit's layout); the archives are flat.
        target = folder / "targets" / "x86_64-linux"
        target.mkdir(parents=True, exist_ok=True)
        for name in ("include", "lib"):
            if not (target / name).exists():
                (target / name).symlink_to(Path("..", "..", name), target_is_directory=True)


def dependencies(path):
    if WINDOWS:
        out = subprocess.run(["dumpbin", "/nologo", "/dependents", str(path)],
                             capture_output=True, text=True, check=True).stdout
        return set(re.findall(r"^\s+(\S+\.dll)\s*$", out, re.M | re.I))
    out = subprocess.run(["readelf", "-d", str(path)],
                         capture_output=True, text=True, check=True).stdout
    return set(re.findall(r"\(NEEDED\)\s+Shared library: \[([^\]]+)\]", out))


def bundle(toolkit, installed):
    toolkit, installed = Path(toolkit), Path(installed)
    bin_dir = installed / "bin"
    # CUDA 13 on Windows keeps its DLLs in bin/x64, 12.x in bin.
    sources = [toolkit / "bin", toolkit / "bin" / "x64"] if WINDOWS else [toolkit / "lib"]
    if WINDOWS:
        redist = Path(os.environ["VCToolsRedistDir"])
        sources += [*redist.glob("x64/Microsoft.VC*.CRT"), *redist.glob("x64/Microsoft.VC*.OpenMP")]
    pattern = "*.exe" if WINDOWS else "st-vibevoice-server"
    queue = [*bin_dir.glob(pattern), *bin_dir.glob("*.dll" if WINDOWS else "*.so*")]
    seen = {p.name.lower() for p in queue}
    copied, unfound = [], []
    while queue:
        for name in sorted(dependencies(queue.pop())):
            if name.lower() in seen:
                continue
            seen.add(name.lower())
            found = next((d / name for d in sources if (d / name).is_file()), None)
            if found:
                # copy2 follows a symlink: the file lands under its soname.
                shutil.copy2(found, bin_dir / name)
                copied.append(name)
                queue.append(bin_dir / name)
            elif not is_system(name):
                unfound.append(name)
    if unfound:
        sys.exit(f"needed, found neither in {', '.join(map(str, sources))} "
                 f"nor among the system's libraries: {', '.join(unfound)}")
    if not copied:
        sys.exit("no library of the toolkit is needed: was the build made with CUDA?")
    texts = {p.read_bytes() for p in (toolkit / "licenses").glob("*.txt")}
    licences = installed / "licenses"
    licences.mkdir(exist_ok=True)
    for i, text in enumerate(sorted(texts)):
        suffix = "" if len(texts) == 1 else f"-{i + 1}"
        (licences / f"NVIDIA-CUDA-LICENSE{suffix}.txt").write_bytes(text)
    for name in copied:
        print(f"copied {name}")
    print(f"{len(texts)} NVIDIA licence text(s) in licenses/")


if __name__ == "__main__":
    if len(sys.argv) >= 4 and sys.argv[1] == "fetch":
        fetch(sys.argv[2], sys.argv[3], sys.argv[4:])
    elif len(sys.argv) == 4 and sys.argv[1] == "bundle":
        bundle(sys.argv[2], sys.argv[3])
    else:
        sys.exit(__doc__)
