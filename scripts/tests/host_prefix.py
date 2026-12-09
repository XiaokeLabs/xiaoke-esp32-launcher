"""Find host C libraries without assuming one machine's install prefix."""
import os
import shutil
import subprocess
from pathlib import Path


def library_flags(package, link_name):
    """Return compiler and linker flags for a host library.

    `package` is the pkg-config module or Homebrew formula name.
    `link_name` is the library passed to the linker, without the lib prefix.
    """
    pkg_config = shutil.which("pkg-config")
    if pkg_config:
        for module in dict.fromkeys((link_name, "lib" + link_name, package, "lib" + package)):
            found = subprocess.run(
                [pkg_config, "--exists", module],
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
            if found.returncode != 0:
                continue
            raw = subprocess.check_output(
                [pkg_config, "--cflags", "--libs", module], text=True
            )
            flags = raw.split()
            if f"-l{link_name}" in flags:
                return flags

    roots = []
    if os.environ.get("HOMEBREW_PREFIX"):
        roots.append(Path(os.environ["HOMEBREW_PREFIX"]))
    roots.extend((Path("/opt/homebrew"), Path("/usr/local"), Path("/usr")))
    seen = set()
    for root in roots:
        if root in seen:
            continue
        seen.add(root)
        bases = (root / "opt" / package, root)
        for base in bases:
            include = base / "include" / "cjson" if package == "cjson" else base / "include"
            libdir = base / "lib"
            if not include.is_dir() or not libdir.is_dir():
                continue
            if not any(libdir.glob(f"lib{link_name}.*")):
                continue
            return [
                f"-I{include}",
                f"-L{libdir}",
                f"-Wl,-rpath,{libdir}",
                f"-l{link_name}",
            ]
    raise RuntimeError(
        f"Could not find {package} for -l{link_name}. "
        "Install the library and make it visible to pkg-config, or set HOMEBREW_PREFIX."
    )
