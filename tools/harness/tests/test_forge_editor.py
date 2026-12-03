"""Forge 3D editor math, physics flags, nudge deltas, hold-to-delete, and catalog hashing."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, enum_with, function, mutated, read, run


def generated(fault=None):
    m3d = read("port/linux/game/forge_3d_mode.c")
    rt = read("port/linux/game/forge_runtime_tags.c")
    fe = read("port/linux/game/forge_engine.h")
    oh = read("source/objects/objects.h")

    types = "\n".join([
        enum_with(fe, "_forge_physics_phased"),
        enum_with(oh, "_object_forge_phased_bit"),
        "#ifndef SET_FLAG",
        "#define SET_FLAG(flags, bit, val) ((val) ? ((flags) |= (1UL << (bit))) : ((flags) &= ~(1UL << (bit))))",
        "#endif",
        "#ifndef TRUE",
        "#define TRUE 1",
        "#define FALSE 0",
        "#endif",
    ])

    code = "\n".join([
        function(m3d, "euler_to_forward_up"),
        function(m3d, "forward_up_to_euler"),
        function(m3d, "gametype_flags_label"),
        function(m3d, "cycle_gametype_flags"),
        function(m3d, "forge_should_suppress_editor_input"),
        function(m3d, "forge_apply_physics_mode_flags"),
        function(m3d, "forge_clamp_grab_distance"),
        function(m3d, "forge_item_unbury_decide_pass"),
        function(m3d, "forge_compute_nudge_delta"),
        function(m3d, "forge_compute_nudge_angle_step"),
        function(m3d, "forge_hold_to_delete_tick"),
        function(rt, "forge_compute_catalog_hash"),
    ])
    if fault:
        code = mutated(code, *fault)
    return (("under_test.inc", types + "\n" + code),)


@pytest.mark.parametrize("case", [
    "euler", "gametype", "hash", "input_suppress",
    "phased_flags", "grab_clamp", "item_unbury", "nudge_math", "hold_delete",
])
def test_case(case):
    status, output = run(build("forge_editor", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("fault,case", [
    (('up->k = cp * cr;', 'up->k = -cp * cr;'), 'euler'),
    (('cur = (cur + 6 + dir) % 6;', 'cur = (cur + 6) % 6;'), 'gametype'),
    (('if (c == \'/\')\n\t\t\t\tc = \'\\\\\';', 'if (0)\n\t\t\t\tc = \'\\\\\';'), 'hash'),
    (('(ui_active || chat_typing || console_active)', '(ui_active || console_active)'), 'input_suppress'),
    (('SET_FLAG(*io_flags, _object_forge_phased_bit, is_phased ? TRUE : FALSE);',
      'SET_FLAG(*io_flags, _object_forge_phased_bit, FALSE);'), 'phased_flags'),
    (('if (dist > max_d)\n\t\treturn max_d;', 'if (0)\n\t\treturn max_d;'), 'grab_clamp'),
    (('if (has_front_hit && front_t >= 0.0f && front_t < back_t - 0.0005f)', 'if (0)'), 'item_unbury'),
    (('dx = ((float)axis_y * fy + (float)axis_x * sy) * step_size;',
      'dx = (float)axis_x * step_size;'), 'nudge_math'),
    (('if (*io_timer >= 0.5f)', 'if (*io_timer >= 0.05f)'), 'hold_delete'),
])
def test_negative_control(fault, case):
    status, output = run(build("forge_editor", generated(fault)), case)
    assert status == CHECK_FAILED, output
