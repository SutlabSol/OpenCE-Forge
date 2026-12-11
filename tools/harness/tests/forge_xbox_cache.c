/*
FORGE_XBOX_CACHE.C (test)

Tests catalog allow/exclude filters (no AI/lights) and loaded-map object tag safety
validation from port/linux/game/forge_runtime_tags.c.
*/

#include "harness.h"

#include <math.h>
#include <stdint.h>

#ifndef _WIN32
#include <strings.h>
#define _stricmp strcasecmp
#define _strnicmp strncasecmp
#endif

#define FORGE_TAG_PATH_MAX 256
#define MAXIMUM_NODES_PER_MODEL 64
#define MAXIMUM_GEOMETRIES_PER_MODEL 256
#define MAXIMUM_REGIONS_PER_MODEL 32

enum
{
	_object_type_biped = 0,
	_object_type_vehicle = 1,
	_object_type_weapon = 2,
	_object_type_equipment = 3,
	_object_type_scenery = 6,
	_object_type_machine = 7,
	_object_type_control = 8,
	_object_type_light_fixture = 9
};

struct tag_block_mock { int32_t count; void *address; };
struct tag_ref_mock { uint32_t group_tag; long index; };

struct _object_definition
{
	short type;
	real bounding_radius;
	real render_bounding_radius;
	real_point3d bounding_offset;
	real_point3d origin_offset;
	struct tag_block_mock attachments;
	struct tag_block_mock widgets;
	struct tag_ref_mock model;
	struct tag_ref_mock animation_graph;
	struct tag_ref_mock creation_effect;
};

struct model
{
	struct tag_block_mock nodes;
	struct tag_block_mock geometries;
	struct tag_block_mock regions;
};

struct animation_graph
{
	struct tag_block_mock nodes;
};

struct effect_part_definition
{
	struct tag_ref_mock reference;
};

struct effect_event_definition
{
	struct tag_block_mock parts;
};

struct effect_definition
{
	struct tag_block_mock events;
};

#include "defs.inc"

static struct forge_cache_file_tag_instance g_mock_tags[16];
static long g_mock_tag_count = 0;
static void *g_active_tag_ptr = g_mock_tags;

static void *cache_files_tag_instances(long *count)
{
	if (count)
		*count = g_mock_tag_count;
	return g_active_tag_ptr;
}

static void cache_files_set_tag_instances(void *instances, long count)
{
	g_active_tag_ptr = instances;
	g_mock_tag_count = count;
}

static void *g_test_heap_ptrs[64];
static int g_test_heap_count = 0;

static void *forge_session_calloc(size_t sz)
{
	void *p = calloc(1, sz);
	if (p && g_test_heap_count < 64)
		g_test_heap_ptrs[g_test_heap_count++] = p;
	return p;
}

static struct
{
	void *saved_base_instances;
	long saved_base_count;
	void *allocated_instances;
	long allocated_capacity;
} s_dyn_tags;

static void forge_test_unload_cleanup(void)
{
	int i;
	if (s_dyn_tags.saved_base_instances)
	{
		cache_files_set_tag_instances(s_dyn_tags.saved_base_instances, s_dyn_tags.saved_base_count);
		s_dyn_tags.saved_base_instances = NULL;
		s_dyn_tags.saved_base_count = 0;
	}
	if (s_dyn_tags.allocated_instances)
	{
		free(s_dyn_tags.allocated_instances);
		s_dyn_tags.allocated_instances = NULL;
	}
	s_dyn_tags.allocated_capacity = 0;
	for (i = 0; i < g_test_heap_count; i++)
		free(g_test_heap_ptrs[i]);
	g_test_heap_count = 0;
}

#ifndef DATUM_INDEX_TO_ABSOLUTE_INDEX
#define DATUM_INDEX_TO_ABSOLUTE_INDEX(i) ((i) & 0xFFFF)
#endif
#ifndef TEST_FLAG
#define TEST_FLAG(flags, bit) (((flags) & (1UL << (bit))) != 0)
#endif

#include "under_test.inc"

int main(int argc, char **argv)
{
	const char *case_name = argc > 1 ? argv[1] : "";

	CASE("catalog_filters")
	{
		struct forge_catalog_entry e;
		memset(&e, 0, sizeof(e));
		e.group_tag = 'weap';
		e.category = _forge_cat_weapons;
		strcpy(e.tag_path, "weapons\\pistol\\pistol");
		CHECK(compute_catalog_entry_allowed(&e), "stock pistol allowed");

		strcpy(e.tag_path, "weapons\\flamethrower\\flamethrower");
		CHECK(!compute_catalog_entry_allowed(&e), "flamethrower excluded");

		e.group_tag = 'lifi';
		e.category = _forge_cat_scenery;
		strcpy(e.tag_path, "levels\\a50\\devices\\light_ceiling\\light_ceiling");
		CHECK(!compute_catalog_entry_allowed(&e), "lifi rejected in Vanilla Forge");

		e.group_tag = 'ctrl';
		e.category = _forge_cat_barriers_devices;
		strcpy(e.tag_path, "levels\\b30\\devices\\control\\control");
		CHECK(!compute_catalog_entry_allowed(&e), "ctrl rejected from stock catalog");

		e.group_tag = 'mach';
		e.category = _forge_cat_barriers_devices;
		strcpy(e.tag_path, "levels\\a10\\devices\\door\\door small");
		CHECK(compute_catalog_entry_allowed(&e), "door mach allowed in barriers/doors");

		e.group_tag = 'scen';
		e.category = _forge_cat_scenery;
		e.source_cache_id = 3;
		strcpy(e.tag_path, "levels\\custom\\particle_my_prop");
		CHECK(compute_catalog_entry_allowed(&e), "[MAP] source_cache_id=3 always allowed");
	}
	else CASE("safe_tags")
	{
		struct _object_definition scen_def;
		struct model mod_def;
		memset(g_mock_tags, 0, sizeof(g_mock_tags));
		memset(&scen_def, 0, sizeof(scen_def));
		memset(&mod_def, 0, sizeof(mod_def));
		mod_def.nodes.count = 2;
		mod_def.geometries.count = 1;
		mod_def.regions.count = 1;

		scen_def.type = _object_type_scenery;
		scen_def.bounding_radius = 1.5f;
		scen_def.render_bounding_radius = 3.0f;
		scen_def.model.index = 1;
		scen_def.animation_graph.index = NONE;
		scen_def.creation_effect.index = NONE;

		g_mock_tags[0].group_tag = 'scen';
		g_mock_tags[0].tag_index = 0;
		g_mock_tags[0].base_address = &scen_def;
		g_mock_tags[1].group_tag = 'mod2';
		g_mock_tags[1].tag_index = 1;
		g_mock_tags[1].base_address = &mod_def;
		g_mock_tag_count = 2;

		CHECK(forge_validate_safe_object_tag(0), "valid scenery object passes safety check");
		CHECK(!forge_validate_safe_object_tag(NONE), "NONE rejected");

		scen_def.type = _object_type_vehicle;
		CHECK(!forge_validate_safe_object_tag(0), "mismatched odef->type rejected");
		scen_def.type = _object_type_scenery;

		scen_def.bounding_radius = NAN;
		CHECK(!forge_validate_safe_object_tag(0), "NaN bounding_radius rejected");
		scen_def.bounding_radius = 1.5f;

		mod_def.nodes.count = MAXIMUM_NODES_PER_MODEL + 1;
		CHECK(!forge_validate_safe_object_tag(0), "oversized model node count rejected");
	}
	else CASE("effect_refs")
	{
		struct _object_definition obj_def;
		struct effect_definition eff_def;
		struct effect_event_definition ev;
		struct effect_part_definition pt;
		memset(g_mock_tags, 0, sizeof(g_mock_tags));
		memset(&obj_def, 0, sizeof(obj_def));
		memset(&eff_def, 0, sizeof(eff_def));
		memset(&ev, 0, sizeof(ev));
		memset(&pt, 0, sizeof(pt));

		pt.reference.group_tag = 'ptcl';
		pt.reference.index = NONE;
		ev.parts.count = 1;
		ev.parts.address = &pt;
		eff_def.events.count = 1;
		eff_def.events.address = &ev;

		obj_def.type = _object_type_weapon;
		obj_def.bounding_radius = 0.5f;
		obj_def.render_bounding_radius = 1.0f;
		obj_def.model.index = NONE;
		obj_def.animation_graph.index = NONE;
		obj_def.creation_effect.index = 1;

		g_mock_tags[0].group_tag = 'weap';
		g_mock_tags[0].tag_index = 0;
		g_mock_tags[0].base_address = &obj_def;
		g_mock_tags[1].group_tag = 'effe';
		g_mock_tags[1].tag_index = 1;
		g_mock_tags[1].base_address = &eff_def;
		g_mock_tag_count = 2;

		CHECK(forge_validate_safe_object_tag(0), "benign creation_effect allowed");
		pt.reference.group_tag = 'actv';
		CHECK(!forge_validate_safe_object_tag(0), "creation_effect referencing AI actv rejected");
	}
	else CASE("catalog_validity")
	{
		CHECK(forge_xbox_catalog_text_is_valid("weap|0|0|weapons\\pistol\\pistol\n"), "base catalog line valid without lights or wraith");
		CHECK(forge_xbox_catalog_text_is_valid("vehi|2|0|vehicles\\warthog\\mp_warthog\n"), "vehicle catalog line valid");
		CHECK(!forge_xbox_catalog_text_is_valid("weap|0|3|weapons\\pistol\\pistol\n"), "map-local |3| entry does not validate Xbox cache");
		CHECK(!forge_xbox_catalog_text_is_valid("# comment only\n"), "comment-only catalog invalid");
		CHECK(!forge_xbox_catalog_text_is_valid(""), "empty string invalid");
		CHECK(!forge_xbox_catalog_text_is_valid(NULL), "NULL invalid");
	}
	else CASE("donor_inst_offset")
	{
		uint32_t out_off = 0;
		CHECK(forge_donor_inst_entry_offset(0x24u, 0, 0x100u, &out_off) && out_off == 0x24u,
			"pc-style inst_off 0x24 idx 0");
		CHECK(forge_donor_inst_entry_offset(0x28u, 3, 0x200u, &out_off) && out_off == (0x28u + 96u),
			"xbox stag inst_off 0x28 idx 3");
		CHECK(!forge_donor_inst_entry_offset(0x24u, -1, 0x200u, &out_off),
			"negative abs_idx rejected");
		CHECK(!forge_donor_inst_entry_offset(0x28u, 5, 0x28u + 5u * 32u + 16u, &out_off),
			"out-of-bounds entry rejected");
		CHECK(!forge_donor_inst_entry_offset(0x28u, 0x7FFFFFF0, 0x1000u, &out_off),
			"overflow abs_idx rejected");
	}
	else CASE("donor_budget")
	{
		size_t used = 100u;
		CHECK(forge_donor_budget_try_reserve(&used, 256u, 156u) && used == 256u,
			"exact remaining cap reserve succeeds");
		CHECK(!forge_donor_budget_try_reserve(&used, 256u, 1u) && used == 256u,
			"over-budget reserve rejected without mutating used");
		CHECK(!forge_donor_budget_try_reserve(&used, 256u, (size_t)-1) && used == 256u,
			"size_t wraparound reserve rejected");
		CHECK(!forge_donor_budget_try_reserve(NULL, 256u, 16u),
			"NULL used pointer rejected");
	}
	else CASE("donor_tag_gate")
	{
		CHECK(!forge_is_dynamic_donor_tag_index(NONE, 100u, 1), "NONE rejected");
		CHECK(!forge_is_dynamic_donor_tag_index(0xE1750064, 100u, 0), "no saved base rejected");
		CHECK(!forge_is_dynamic_donor_tag_index(0xE1750064, 0u, 1), "zero base_count rejected");
		CHECK(!forge_is_dynamic_donor_tag_index(0xE1740005, 100u, 1), "active map tag rejected");
		CHECK(forge_is_dynamic_donor_tag_index(0xE1750064, 100u, 1), "dynamic donor tag accepted");
	}
	else CASE("flyable_lift")
	{
		CHECK(forge_flyable_lift_compute(0, 1.0f, 0u, 0.75f) == 0.75f,
			"non-flyer returns stock_factor unchanged");
		CHECK(forge_flyable_lift_compute(1, 0.01f, 0u, 0.65f) == 0.65f,
			"unpowered donor flyer keeps stock_factor");
		CHECK(forge_flyable_lift_compute(1, 1.0f, 1UL << 2, 0.75f) == 0.25f,
			"descend flag returns 0.25f");
		CHECK(forge_flyable_lift_compute(1, 1.0f, 1UL << 3, 0.75f) == 1.15f,
			"climb flag boosted to 1.15f");
		CHECK(forge_flyable_lift_compute(1, 1.0f, 0u, 0.75f) == 0.77f,
			"neutral hover lifted slightly above 0.75f");
	}
	else CASE("pause_donor_tag_table")
	{
		int dummy_def = 1;
		long ustr_t, btn_t, donor_t, extra_t;

		memset(g_mock_tags, 0, sizeof(g_mock_tags));
		g_mock_tags[0].tag_index = (long)0xE1740000;
		g_mock_tags[1].tag_index = (long)0xE1750001;
		g_active_tag_ptr = g_mock_tags;
		g_mock_tag_count = 2;
		memset(&s_dyn_tags, 0, sizeof(s_dyn_tags));
		g_test_heap_count = 0;

		/* Append pause buttons first, then runtime donor tags (reproducing Forge -> Standard transition) */
		ustr_t = forge_append_runtime_tag_instance('ustr', NONE, NONE, "pc\\pause\\save_forge_button text", &dummy_def);
		btn_t = forge_append_runtime_tag_instance('DeLa', NONE, NONE, "pc\\pause\\save_forge_button", &dummy_def);
		donor_t = forge_append_runtime_tag_instance('vehi', NONE, NONE, "vehicles\\wraith\\wraith", &dummy_def);
		extra_t = forge_append_runtime_tag_instance('soso', NONE, NONE, "vehicles\\wraith\\shaders\\hull", &dummy_def);

		CHECK(ustr_t != NONE && btn_t != NONE && donor_t != NONE && extra_t != NONE,
			"mixed pause button + donor tag appends succeed");
		CHECK(g_mock_tag_count == 6 && g_active_tag_ptr == s_dyn_tags.allocated_instances,
			"tag table points to single unified allocation");
		CHECK(s_dyn_tags.saved_base_instances == g_mock_tags && s_dyn_tags.saved_base_count == 2,
			"saved_base_instances remains exact stock table");

		forge_test_unload_cleanup();
		CHECK(g_active_tag_ptr == g_mock_tags && g_mock_tag_count == 2,
			"unload restores original stock tag table without dangling pointer");
		CHECK(s_dyn_tags.allocated_instances == NULL && g_test_heap_count == 0,
			"unload frees unified allocation and tracked tag names");
	}
	return 0;
}
