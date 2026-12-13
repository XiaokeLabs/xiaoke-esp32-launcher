"""Run the startup migration with production partition validation and simulated flash."""
from pathlib import Path
import subprocess
import tempfile
import unittest

from test_install_geometry import function

ROOT = Path(__file__).resolve().parents[2]


def build_test(folder):
    source = (ROOT / "main/network/http_client.cpp").read_text()
    names = ["bool valid_table_geometry(", "bool recovery_boundaries_match(", "bool read_current_table(",
             "bool same_label(", "bool dynamic_app(", "namespace legacy_pool {", "void http_reclaim_legacy_storage("]
    (folder / "migration.inc").write_text("\n".join(function(source, name) for name in names))
    manager = (ROOT / "main/app_manager/AppManager.hpp").read_text()
    constants = source[source.index("static constexpr uint8_t kTransitionCleanupProof"):
                       source.index("static bool matches_cleaned_transition")]
    (folder / "ota_resume.inc").write_text(
        function(manager, "struct PendingLayout") + ";\n"
        + constants + "\n"
        + function(source, "static bool matches_cleaned_transition") + "\n"
        + function(source, "static bool legacy_storage_complete() {") + "\n"
        + function(source, "static bool fetch_ota") + "\n"
        + function(source, "bool http_check_ota(") + "\n"
    )
    executable = folder / "migration"
    subprocess.run([
        "c++", "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror",
        "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
        "-I" + str(folder), "-I" + str(ROOT / "main"), "-I" + str(ROOT / "main/manifest"),
        str(ROOT / "scripts/tests/legacy_pool_cleanup.cc"), "-o", str(executable),
    ], check=True)
    return executable


class LegacyPoolCleanupTest(unittest.TestCase):
    def test_offline_sweep_ownership_and_retries(self):
        with tempfile.TemporaryDirectory() as tmp:
            subprocess.run([str(build_test(Path(tmp)))], check=True, timeout=30)
