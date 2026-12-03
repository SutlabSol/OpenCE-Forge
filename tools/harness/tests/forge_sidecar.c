/*
FORGE_SIDECAR.C (test)

Tests sidecar `.txt` summary formatting, leaf validation, checksum verification,
`.prev` fallback/rotation, atomic write rollback, and prespawn index/clear parsing.
*/

#include "harness.h"

#include <math.h>
#include <stdint.h>

#ifndef _WIN32
#include <strings.h>
#define _stricmp strcasecmp
#define _strnicmp strncasecmp
#endif

#define MAXIMUM_FILENAME_LENGTH 256
#define DESCRIPTION_EXTENSION ".txt"
#define csprintf sprintf
#define csstrcpy(dst, src) strcpy((dst), (src))
#define csmemcpy memcpy

static int map_share_name_hashed(char const *name)
{
	(void)name;
	return 0;
}

static size_t map_share_name_base_length(char const *name)
{
	return strlen(name);
}

#ifdef _WIN32
#include <direct.h>
#define harness_mkdir(p) _mkdir(p)
static int forge_host_rename(char const *src, char const *dst)
{
	remove(dst);
	return rename(src, dst);
}
#else
#include <sys/stat.h>
#define harness_mkdir(p) mkdir((p), 0755)
static int forge_host_rename(char const *src, char const *dst)
{
	return rename(src, dst);
}
#endif

static char s_harness_root[256];

static void platform_translate_path(char const *xbox_path, char *out, unsigned long out_size)
{
	size_t i = 0;
	char normalized[256];

	if (strncmp(xbox_path, "d:\\", 3) == 0 || strncmp(xbox_path, "D:\\", 3) == 0)
		xbox_path += 3;
	while (xbox_path[i] && i + 1u < sizeof(normalized))
	{
#ifdef _WIN32
		normalized[i] = xbox_path[i];
#else
		normalized[i] = (xbox_path[i] == '\\') ? '/' : xbox_path[i];
#endif
		i++;
	}
	normalized[i] = '\0';
	snprintf(out, (size_t)out_size, "%s%s", s_harness_root, normalized);
}

#include "under_test.inc"
#include "sidecar_types.inc"

static int s_prespawn_active = 0;
static int s_prespawn_clear_stock = 0;
static struct forge_prespawn_delete_rec s_prespawn_deletes[FORGE_MAX_DEFAULT_OBJECT_EDITS];
static int s_prespawn_delete_count = 0;

#include "sidecar_under_test.inc"

static void write_temp_txt(char const *path, char const *content)
{
	FILE *f = fopen(path, "wb");
	CHECK(f != NULL, "failed to create temporary sidecar file");
	fwrite(content, 1, strlen(content), f);
	fclose(f);
}

static void build_tmp_prefix(char *dir_out, size_t dir_sz, char *full_out, size_t full_sz, char const *leaf)
{
#ifdef _WIN32
	char const *tmp = getenv("TEMP");
	if (!tmp || !tmp[0]) tmp = ".";
	snprintf(dir_out, dir_sz, "%s\\", tmp);
#else
	snprintf(dir_out, dir_sz, "/tmp/");
#endif
	snprintf(full_out, full_sz, "%s%s.txt", dir_out, leaf);
}

int main(int argc, char **argv)
{
	const char *case_name = argc > 1 ? argv[1] : "";
	char dir[256], path[256], summary[512];

	CASE("basic")
	{
		build_tmp_prefix(dir, sizeof(dir), path, sizeof(path), "forge_test_basic");
		write_temp_txt(path,
			"[OpenCE Forge Map]\r\n"
			"Map Name: forge_test_basic\r\n"
			"Base Map: bloodgulch\r\n"
			"Objects Placed: 4\r\n");
		CHECK(custom_edition_map_format_forge_summary(dir, "forge_test_basic", summary, sizeof(summary)),
			"header-only Forge sidecar should parse");
		remove(path);
		CHECK(strstr(summary, "Forge (Base: bloodgulch)") != NULL, "summary should name base map");
		CHECK(strstr(summary, "Objects Placed: 4") != NULL, "header object count should be preserved");
		CHECK(strstr(summary, "Modes: All Modes") != NULL, "default multiplayer map supports All Modes");
	}
	else CASE("modes")
	{
		build_tmp_prefix(dir, sizeof(dir), path, sizeof(path), "forge_test_modes");
		write_temp_txt(path,
			"[OpenCE Forge Map]\r\n"
			"Base Map: levels\\test\\sidewinder\\sidewinder\r\n"
			"[ForgeState]\r\n"
			"OBJECT|1935893870|3|0|0|0|0|0|0|0|0|scenery\\rock\\rock\r\n"
			"OBJECT_GAMETYPE|1\r\n"
			"REPLACE_NETGAME_FLAGS|1\r\n"
			"NETGAME_FLAG|0|0|0|0|0|0\r\n"
			"NETGAME_FLAG|1|0|0|0|0|1\r\n"
			"NETGAME_FLAG|2|0|0|0|8|0\r\n");
		CHECK(custom_edition_map_format_forge_summary(dir, "forge_test_modes", summary, sizeof(summary)),
			"ForgeState sidecar should parse");
		remove(path);
		CHECK(strstr(summary, "Base: sidewinder") != NULL, "directory prefix stripped from Base Map");
		CHECK(strstr(summary, "Objects Placed: 1") != NULL, "counted OBJECT| line");
		CHECK(strstr(summary, "Slayer, CTF, KOTH") != NULL && strstr(summary, "Oddball") == NULL,
			"detected Slayer + CTF + KOTH only");
	}
	else CASE("sp_default")
	{
		build_tmp_prefix(dir, sizeof(dir), path, sizeof(path), "forge_test_sp");
		write_temp_txt(path,
			"[OpenCE Forge Map]\r\n"
			"Base Map: a10\r\n"
			"[ForgeState]\r\n");
		CHECK(custom_edition_map_format_forge_summary(dir, "forge_test_sp", summary, sizeof(summary)),
			"single-player base map sidecar should parse");
		remove(path);
		CHECK(strstr(summary, "Modes: Slayer") != NULL && strstr(summary, "CTF") == NULL,
			"single-player base map defaults to Slayer unless objective flags exist");
	}
	else CASE("invalid")
	{
		build_tmp_prefix(dir, sizeof(dir), path, sizeof(path), "forge_test_invalid");
		write_temp_txt(path, "Just a plain text file without Forge headers.\r\n");
		CHECK(!custom_edition_map_format_forge_summary(dir, "forge_test_invalid", summary, sizeof(summary)),
			"non-Forge text file must be rejected");
		remove(path);
	}
	else CASE("leaf_validation")
	{
		CHECK(forge_validate_map_leaf("bloodgulch_arena"), "normal leaf should pass");
		CHECK(forge_validate_map_leaf("my-map_2.1"), "leaf with dots in middle should pass");
		CHECK(!forge_validate_map_leaf(NULL), "NULL leaf must fail");
		CHECK(!forge_validate_map_leaf(""), "empty leaf must fail");
		CHECK(!forge_validate_map_leaf(" bad"), "leading space must fail");
		CHECK(!forge_validate_map_leaf("bad "), "trailing space must fail");
		CHECK(!forge_validate_map_leaf(".bad"), "leading dot must fail");
		CHECK(!forge_validate_map_leaf("bad."), "trailing dot must fail");
		CHECK(!forge_validate_map_leaf("../evil"), "path traversal must fail");
		CHECK(!forge_validate_map_leaf("a/b"), "forward slash must fail");
		CHECK(!forge_validate_map_leaf("a\\b"), "backslash must fail");
		CHECK(!forge_validate_map_leaf("C:bad"), "colon must fail");
		CHECK(!forge_validate_map_leaf("CON"), "CON must fail");
		CHECK(!forge_validate_map_leaf("nul"), "nul must fail");
		CHECK(!forge_validate_map_leaf("COM1"), "COM1 must fail");
		CHECK(!forge_validate_map_leaf("LPT9"), "LPT9 must fail");
		CHECK(!forge_validate_map_leaf("con.txt"), "con.txt must fail");
	}
	else CASE("finite_and_clamp")
	{
		CHECK(forge_valid_coord(100.0f) && forge_valid_coord(-50000.0f) && forge_valid_coord(50000.0f),
			"valid coords in [-50000, 50000] must pass");
		CHECK(!forge_valid_coord(50000.5f) && !forge_valid_coord(-50000.5f),
			"out-of-range coords must fail");
		CHECK(!forge_valid_coord(NAN) && !forge_valid_coord(INFINITY),
			"NaN and Inf coords must fail");
		CHECK(forge_valid_angle(3.14f) && !forge_valid_angle(NAN) && !forge_valid_angle(-INFINITY),
			"finite angles pass and NaN/Inf fail");
		CHECK(forge_clamp_int(99, 0, 15) == 15 && forge_clamp_int(-5, 0, 15) == 0,
			"clamp_int bounds check");
	}
	else CASE("checksum_and_prev")
	{
		static char const body_lf[] = "[ForgeState]\nEND\n";
		static char const body_crlf[] = "[ForgeState]\r\nEND\r\n";
		uint32_t crc_lf = forge_crc32_skip_cr(body_lf, strlen(body_lf));
		uint32_t crc_crlf = forge_crc32_skip_cr(body_crlf, strlen(body_crlf));
		char valid_v2[256], bad_v2[256];
		static char const legacy_v1[] = "[OpenCE Forge Map]\nBase Map: bloodgulch\n\n[ForgeState]\nEND\n";
		char sub_cm[320], primary_p[360], prev_p[360];
		size_t out_sz = 0;
		int used_prev = 0;
		char *loaded = NULL;

		CHECK(crc_lf == crc_crlf && crc_lf != 0u, "CRC32 must be CRLF-invariant and non-zero");
		snprintf(valid_v2, sizeof(valid_v2),
			"[OpenCE Forge Map]\nFormatVersion=2\nChecksum=%08x\n\n%s",
			(unsigned)crc_lf, body_lf);
		snprintf(bad_v2, sizeof(bad_v2),
			"[OpenCE Forge Map]\nFormatVersion=2\nChecksum=%08x\n\n[ForgeState]\nTAMPERED\nEND\n",
			(unsigned)crc_lf);
		CHECK(forge_sidecar_verify_checksum(valid_v2, strlen(valid_v2)), "matching v2 checksum must pass");
		CHECK(!forge_sidecar_verify_checksum(bad_v2, strlen(bad_v2)), "tampered v2 body must fail checksum");
		CHECK(forge_sidecar_verify_checksum(legacy_v1, strlen(legacy_v1)), "legacy v1 without Checksum= must pass");

		build_tmp_prefix(dir, sizeof(dir), path, sizeof(path), "forge_prev_root");
		snprintf(s_harness_root, sizeof(s_harness_root), "%sforge_prev_test\\", dir);
		harness_mkdir(s_harness_root);
		snprintf(sub_cm, sizeof(sub_cm), "%scustom_maps\\", s_harness_root);
		harness_mkdir(sub_cm);
		snprintf(primary_p, sizeof(primary_p), "%sarena_prev.txt", sub_cm);
		snprintf(prev_p, sizeof(prev_p), "%sarena_prev.txt.prev", sub_cm);

		write_temp_txt(primary_p, bad_v2);
		write_temp_txt(prev_p, valid_v2);
		loaded = forge_load_verified_sidecar_with_fallback("arena_prev", &out_sz, &used_prev);
		CHECK(loaded != NULL && used_prev == 1, "corrupt primary must fall back to valid .prev");
		free(loaded);

		write_temp_txt(prev_p, bad_v2);
		loaded = forge_load_verified_sidecar_with_fallback("arena_prev", &out_sz, &used_prev);
		CHECK(loaded == NULL, "both corrupt primary and corrupt .prev must reject cleanly");
		remove(primary_p);
		remove(prev_p);
	}
	else CASE("prespawn_index_and_clear")
	{
		static char const txt[] =
			"[OpenCE Forge Map]\n"
			"FormatVersion=2\n"
			"ClearStockObjects=1\n\n"
			"[ForgeState]\n"
			"DEFAULT_EDIT|1935893870|1|10.0|20.0|1.0|10.0|20.0|1.0|0.0|0.0|0.0|scenery\\rock\\rock\n"
			"DEFAULT_INDEX|0|0|7\n"
			"DEFAULT_EDIT|1935893870|0|30.0|40.0|2.0|35.0|45.0|2.0|1.5|0.0|0.0|scenery\\tree\\tree\n"
			"DEFAULT_INDEX|1|0|12\n"
			"DEFAULT_EDIT|1935893870|1|50.0|60.0|3.0|50.0|60.0|3.0|0.0|0.0|0.0|scenery\\bush\\bush\n"
			"END\n";

		s_prespawn_active = 0;
		s_prespawn_clear_stock = 0;
		s_prespawn_delete_count = 0;
		forge_prespawn_parse_buffer(txt);
		CHECK(s_prespawn_active == 1 && s_prespawn_clear_stock == 1, "ClearStockObjects=1 must be captured");
		CHECK(s_prespawn_delete_count == 2, "expected 2 deleted DEFAULT_EDIT entries");
		CHECK(s_prespawn_deletes[0].scenario_category == 0 && s_prespawn_deletes[0].scenario_block_index == 7,
			"first deleted DEFAULT_EDIT must attach DEFAULT_INDEX 0|7");
		CHECK(s_prespawn_deletes[1].scenario_category == -1 && s_prespawn_deletes[1].scenario_block_index == -1,
			"legacy entry without DEFAULT_INDEX must stay -1");
	}
	else CASE("atomic_write_prev")
	{
		char sub_cm[320], target_p[360], prev_p[360], tmp_p[360];
		static char const h1[] = "[OpenCE Forge Map]\r\nFormatVersion=2\r\n";
		static char const b1[] = "[ForgeState]\r\nV1\r\nEND\r\n";
		static char const b2[] = "[ForgeState]\r\nV2\r\nEND\r\n";
		size_t rd1 = 0, rd2 = 0;
		char buf1[128], buf2[128];
		FILE *f;

		build_tmp_prefix(dir, sizeof(dir), path, sizeof(path), "forge_atomic_root");
		snprintf(s_harness_root, sizeof(s_harness_root), "%sforge_atomic_test\\", dir);
		harness_mkdir(s_harness_root);
		snprintf(sub_cm, sizeof(sub_cm), "%scustom_maps\\", s_harness_root);
		harness_mkdir(sub_cm);
		snprintf(target_p, sizeof(target_p), "%satomic_arena.txt", sub_cm);
		snprintf(prev_p, sizeof(prev_p), "%satomic_arena.txt.prev", sub_cm);
		snprintf(tmp_p, sizeof(tmp_p), "%satomic_arena.txt.tmp", sub_cm);
		remove(target_p);
		remove(prev_p);
		remove(tmp_p);

		CHECK(forge_atomic_write_txt_with_prev(target_p, h1, strlen(h1), b1, strlen(b1), 0) == 1,
			"initial atomic write must succeed");
		CHECK(forge_atomic_write_txt_with_prev(target_p, h1, strlen(h1), b2, strlen(b2), 0) == 1,
			"second atomic write must rotate previous live file to .prev");
		CHECK(!forge_atomic_write_txt_with_prev(target_p, h1, strlen(h1), "CORRUPT", 7, 1),
			"simulated write error must abort without clobbering live file");

		f = fopen(target_p, "rb");
		CHECK(f != NULL, "live file must remain intact after simulated write failure");
		rd1 = fread(buf1, 1, sizeof(buf1) - 1u, f);
		fclose(f);
		buf1[rd1] = '\0';
		CHECK(strstr(buf1, "V2") != NULL && strstr(buf1, "CORRUPT") == NULL,
			"live file must still contain V2");

		f = fopen(prev_p, "rb");
		CHECK(f != NULL, ".prev backup must contain rotated V1 contents");
		rd2 = fread(buf2, 1, sizeof(buf2) - 1u, f);
		fclose(f);
		buf2[rd2] = '\0';
		CHECK(strstr(buf2, "V1") != NULL, ".prev must hold V1");

		f = fopen(tmp_p, "rb");
		CHECK(f == NULL, "aborted write must clean up .tmp file");

		remove(target_p);
		remove(prev_p);
		remove(tmp_p);
	}
	return 0;
}
