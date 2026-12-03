"""Sidecar `.txt` validation, checksum, `.prev` fallback/rotation, and summary parsing."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, enum_with, function, mutated, read, run, structure


def generated(fault=None):
    src = read("port/linux/game/custom_edition_maps.c")
    code = function(src, "custom_edition_map_format_forge_summary")

    fhb = read("port/linux/game/forge_cache_builder.h")
    types = "\n".join([
        "#define FORGE_TAG_PATH_MAX 256",
        "#define FORGE_MAX_DEFAULT_OBJECT_EDITS 256",
        enum_with(fhb, "FORGE_SCEN_CAT_NONE"),
    ])

    rt = read("port/linux/game/forge_runtime_tags.c")
    types += "\n" + structure(rt, "forge_prespawn_delete_rec") + "\n"

    fn_names = [
        "forge_validate_map_leaf",
        "forge_crc32_skip_cr",
        "parse_hex_u32_exact8",
        "forge_sidecar_verify_checksum",
        "forge_is_finite_float",
        "forge_valid_coord",
        "forge_valid_angle",
        "forge_clamp_int",
        "forge_read_sidecar_file_buf",
        "forge_load_verified_sidecar_with_fallback",
        "forge_prespawn_parse_buffer",
        "forge_atomic_write_txt_with_prev",
    ]
    rt_code = "\n".join(function(rt, name) for name in fn_names)

    if fault:
        if fault[0] in code:
            code = mutated(code, *fault)
        else:
            rt_code = mutated(rt_code, *fault)
    return (
        ("under_test.inc", code),
        ("sidecar_types.inc", types),
        ("sidecar_under_test.inc", rt_code),
    )


@pytest.mark.parametrize("case", [
    "basic", "modes", "sp_default", "invalid",
    "leaf_validation", "finite_and_clamp", "checksum_and_prev",
    "prespawn_index_and_clear", "atomic_write_prev",
])
def test_case(case):
    status, output = run(build("forge_sidecar", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("fault,case", [
    (('if (placed_obj_cnt == 0 && header_obj_cnt > 0', 'if (0 && header_obj_cnt > 0'), 'basic'),
    (('has_koth = 1;', 'has_koth = 0;'), 'modes'),
    (('is_sp_base = 1;', 'is_sp_base = 0;'), 'sp_default'),
    (('strstr(buf, "[OpenCE Forge Map]") == NULL && strstr(buf, "[ForgeState]") == NULL', '0'), 'invalid'),
    (('if (_stricmp(stem, reserved_names[i]) == 0)', 'if (0)'), 'leaf_validation'),
    (('return forge_is_finite_float(v) && v >= -50000.0f && v <= 50000.0f;', 'return 1;'), 'finite_and_clamp'),
    (('return forge_crc32_skip_cr(state_start, (size_t)(end - state_start)) == expected_crc;', 'return 1;'), 'checksum_and_prev'),
    (('if (strcmp(line, "ClearStockObjects=1") == 0)', 'if (0)'), 'prespawn_index_and_clear'),
    (('if (simulate_write_fail ||', 'if (0 ||'), 'atomic_write_prev'),
])
def test_negative_control(fault, case):
    status, output = run(build("forge_sidecar", generated(fault)), case)
    assert status == CHECK_FAILED, output
