"""Exercise both production HTTP install phases with deterministic I/O faults."""

from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from test_install_geometry import function

ROOT = Path(__file__).resolve().parents[2]


class InstallLifecycleTest(unittest.TestCase):
    def test_two_phase_install_failures_and_retry(self):
        source = (ROOT / "main/network/http_client.cpp").read_text()
        manager = (ROOT / "main/app_manager/AppManager.hpp").read_text()
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory)
            display = (ROOT / "main/app_manager/LocalAppDisplay.cpp").read_text()
            (path / "tail.inc").write_text("\n".join((
                function(display, "struct Header {") + ";",
                function(display, "static bool blank("),
                function(display, "bool reconcile_tail("),
            )))
            (path / "production_install.inc").write_text(
                "\n".join((function(source, "bool http_reconcile_installed_tail("),
                            function(source, "static bool erase_installed_partition("),
                            function(source, "static bool erase_package_cache("),
                            function(source, "static bool complete_app_install("),
                            function(source, "void http_recover_committed_install("),
                            function(source, "bool http_install_artifact("),
                            function(source, "bool local_install_artifact(")))
            )
            (path / "production_verify.inc").write_text("\n".join((
                function(source, "const char *finish_sha256("),
                function(source, "bool hash_matches("),
                function(source, "struct HashOnly") + ";",
                function(source, "bool hash_only_write("),
                function(source, "const char *verify_merged_sha256("),
                function(source, "bool finish_cached_app("),
            )))
            (path / "pending_layout.inc").write_text(
                function(manager, "struct PendingLayout") + ";"
            )
            (path / "cache_allocation.inc").write_text("\n".join((
                function(source, "bool find_install_cache("),
                function(source, "struct LayoutRequirements") + ";",
                function(source, "bool build_dynamic_table("),
            )))
            (path / "commit_identity.inc").write_text(function(source, "static bool install_matches_registry("))
            subprocess.run([
                shutil.which("c++"), "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror",
                "-Wno-unused-const-variable", "-fsanitize=address,undefined",
                "-I" + str(path), "-I" + str(ROOT / "main/manifest"),
                "-I" + str(ROOT / "main/app_manager"),
                "-I" + str(ROOT / "main/network"),
                str(ROOT / "scripts/tests/install_lifecycle.cc"), "-o", str(path / "test"),
            ], check=True)
            subprocess.run([str(path / "test")], check=True, timeout=20)
