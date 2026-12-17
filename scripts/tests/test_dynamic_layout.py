"""Exercise the production planner against an occupied Core partition table."""

from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from test_install_geometry import function

ROOT = Path(__file__).resolve().parents[2]


def compile_layout_test(path):
    source = (ROOT / "main/network/http_client.cpp").read_text()
    (path / "pending_layout.inc").write_text(function((ROOT / "main/app_manager/AppManager.hpp").read_text(), "struct PendingLayout") + ";")
    declarations = ["bool align_up(", "esp_partition_subtype_t data_subtype(",
                    "bool valid_table_geometry(", "bool protected_entry(",
                    "struct DynamicPlan", "bool same_label(", "bool dynamic_app(",
                    "bool normalize_ota_subtypes(", "bool plan_app_partitions(", "bool find_install_cache(",
                    "uint32_t layout_crc(", "struct LayoutRequirements", "bool build_dynamic_table(",
                    "bool claimed_by_app(", "bool removal_sector_blank(", "bool http_uninstall_artifact("]
    functions = [function(source, signature) + (";" if signature.startswith("struct") else "")
                 for signature in declarations]
    (path / "production_layout.inc").write_text('#include "app_manager/AppDisplayPartition.hpp"\n' + "\n".join(functions))
    cjson = ROOT / "components/cjson"
    executable = path / "test"
    subprocess.run([
        shutil.which("cc"), "-std=c11", "-O1", "-DCJSON_NESTING_LIMIT=32",
        "-fsanitize=address,undefined", "-I" + str(cjson),
        "-c", str(cjson / "cJSON.c"), "-o", str(path / "cjson.o"),
    ], check=True)
    subprocess.run([
        shutil.which("c++"), "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror",
        "-Wno-unused-const-variable", "-fsanitize=address,undefined",
        "-I" + str(path), "-I" + str(ROOT / "main"), "-I" + str(ROOT / "main/manifest"), "-I" + str(ROOT / "main/app_manager"),
        "-I" + str(cjson), str(ROOT / "scripts/tests/dynamic_layout.cc"),
        str(ROOT / "main/manifest/manifest_parser.cpp"), str(path / "cjson.o"), "-lz", "-o", str(executable),
    ], check=True)
    return executable


class DynamicLayoutTest(unittest.TestCase):
    def test_multiple_apps_slot_pressure_and_resource_names(self):
        with tempfile.TemporaryDirectory() as directory:
            subprocess.run([str(compile_layout_test(Path(directory)))], check=True, timeout=20)
