/*
FORGE_NETWORK.C (test)

Tests distributed Forge wire definitions (108/109), packet helpers,
Phased client flags, edit permission gating, and per-machine rate limits.
*/

#include "harness.h"

#include <math.h>
#include <stdint.h>

#define FORGE_TAG_PATH_MAX 256

#include "defs.inc"
#include "under_test.inc"

int main(int argc, char **argv)
{
	const char *case_name = argc > 1 ? argv[1] : "";

	CASE("wire")
	{
		CHECK(_distributed_message_forge_up == 108, "client->host message ID must be 108");
		CHECK(_distributed_message_forge_down == 109, "host->client message ID must be 109");
		CHECK(DISTRIBUTED_FORGE_PAYLOAD_SIZE == 64, "payload size must be 64");
		CHECK(sizeof(struct distributed_forge_message) == 68, "wire struct must be 68 bytes");
	}
	else CASE("coords")
	{
		CHECK(forge_net_coords_valid(10.0f, -25.5f, 3.0f, 157, -50, 0), "normal coordinates accepted");
		CHECK(!forge_net_coords_valid(NAN, 0.0f, 0.0f, 0, 0, 0), "NaN coordinate rejected");
		CHECK(!forge_net_coords_valid(60000.0f, 0.0f, 0.0f, 0, 0, 0), "out-of-range coordinate rejected");
		CHECK(!forge_net_coords_valid(0.0f, 0.0f, 0.0f, 200000, 0, 0), "out-of-range yaw rejected");
	}
	else CASE("props")
	{
		struct forge_live_instance inst;
		char buf[64];
		memset(&inst, 0, sizeof(inst));
		inst.team_designator = 1;
		inst.gametype_flags = 0x0002u;
		inst.physics_mode = 1;
		inst.respawn_timer_sec = 45;
		inst.group_id = 3;
		forge_format_props_packet(buf, sizeof(buf), 12, &inst);
		CHECK(strcmp(buf, "!FP:C:1:2:1:45:3") == 0,
			"expected compact 6-field !FP packet without AI or light fields");
	}
	else CASE("hash")
	{
		uint32_t a = forge_catalog_entry_hash('weap', "weapons/assault rifle/Assault Rifle");
		uint32_t b = forge_catalog_entry_hash('weap', "WEAPONS\\assault rifle\\assault rifle");
		CHECK(a != 0u && a == b, "network catalog hash must normalize slashes and ASCII case");
	}
	else CASE("phased_sync")
	{
		unsigned long flags = 0UL;
		forge_net_apply_linked_physics_flags(&flags, _forge_physics_phased, 0);
		CHECK((flags & (1UL << _object_no_collisions_bit)) != 0UL,
			"Phased client link must set no_collisions");
		CHECK((flags & (1UL << _object_forge_phased_bit)) != 0UL,
			"Phased client link must set forge_phased_bit");
		forge_net_apply_linked_physics_flags(&flags, _forge_physics_fixed, 0);
		CHECK((flags & (1UL << _object_no_collisions_bit)) == 0UL &&
			(flags & (1UL << _object_forge_phased_bit)) == 0UL,
			"Switching away from Phased clears both bits");
	}
	else CASE("edit_permissions")
	{
		CHECK(forge_net_client_edit_allowed(FORGE_PERM_ALL_PLAYERS, "!FS:1234:0:0:0:0:0:0:0") == 1, "all-players allows !FS:");
		CHECK(forge_net_client_edit_allowed(FORGE_PERM_ALL_PLAYERS, "!FW") == 1, "all-players allows !FW");

		CHECK(forge_net_client_edit_allowed(FORGE_PERM_HOST_ONLY, "!FT:0:1:0:0:0:0:0") == 1, "host-only still allows !FT:");
		CHECK(forge_net_client_edit_allowed(FORGE_PERM_HOST_ONLY, "!FQ") == 1, "host-only still allows !FQ");
		CHECK(forge_net_client_edit_allowed(FORGE_PERM_HOST_ONLY, "!FS:1:0:0:0:0:0:0:0") == 0, "host-only blocks !FS:");
		CHECK(forge_net_client_edit_allowed(FORGE_PERM_HOST_ONLY, "!FM:0:-1:0:0:0:0:0:0") == 0, "host-only blocks !FM:");
		CHECK(forge_net_client_edit_allowed(FORGE_PERM_HOST_ONLY, "!FD:0:-1") == 0, "host-only blocks !FD:");
		CHECK(forge_net_client_edit_allowed(FORGE_PERM_HOST_ONLY, "!FP:0:0:0:0:0:0") == 0, "host-only blocks !FP:");
		CHECK(forge_net_client_edit_allowed(FORGE_PERM_HOST_ONLY, "!FXA:0:123:0:0:0") == 0, "host-only blocks !FXA:");
		CHECK(forge_net_client_edit_allowed(FORGE_PERM_HOST_ONLY, "!FW") == 0, "host-only blocks !FW");
	}
	else CASE("rate_limits")
	{
		struct forge_machine_rate_bucket b;
		int i;
		memset(&b, 0, sizeof(b));

		CHECK(forge_net_packet_rate_kind("!FT:0:1:0:0:0:0:0") == -1, "!FT: exempt from rate limit");
		CHECK(forge_net_packet_rate_kind("!FM:0:0:0:0:0:0:0:0") == FORGE_RATE_TRANSFORM, "!FM: class");
		CHECK(forge_net_packet_rate_kind("!FS:1:0:0:0:0:0:0:0") == FORGE_RATE_MUTATION, "!FS: class");
		CHECK(forge_net_packet_rate_kind("!FQ") == FORGE_RATE_SYNC_REQ, "!FQ class");
		CHECK(forge_net_packet_rate_kind("!FW") == FORGE_RATE_SAVE_REQ, "!FW class");

		for (i = 0; i < 45; i++)
			CHECK(forge_net_rate_limit_allow(&b, 1000u, FORGE_RATE_TRANSFORM) == 1, "transform burst 45 allowed");
		CHECK(forge_net_rate_limit_allow(&b, 1000u, FORGE_RATE_TRANSFORM) == 0, "46th transform rejected");
		CHECK(forge_net_rate_limit_allow(&b, 1100u, FORGE_RATE_TRANSFORM) == 1, "transform refills after 100ms");

		for (i = 0; i < 20; i++)
			CHECK(forge_net_rate_limit_allow(&b, 1000u, FORGE_RATE_MUTATION) == 1, "mutation burst 20 allowed");
		CHECK(forge_net_rate_limit_allow(&b, 1000u, FORGE_RATE_MUTATION) == 0, "21st mutation rejected");
		CHECK(forge_net_rate_limit_allow(&b, 1200u, FORGE_RATE_MUTATION) == 1, "mutation refills after 200ms");

		CHECK(forge_net_rate_limit_allow(&b, 2000u, FORGE_RATE_SYNC_REQ) == 1, "first !FQ allowed");
		CHECK(forge_net_rate_limit_allow(&b, 3500u, FORGE_RATE_SYNC_REQ) == 0, "!FQ cooldown blocks at 1.5s");
		CHECK(forge_net_rate_limit_allow(&b, 4100u, FORGE_RATE_SYNC_REQ) == 1, "!FQ allowed after 2.1s");

		CHECK(forge_net_rate_limit_allow(&b, 5000u, FORGE_RATE_SAVE_REQ) == 1, "first !FW allowed");
		CHECK(forge_net_rate_limit_allow(&b, 20000u, FORGE_RATE_SAVE_REQ) == 0, "!FW cooldown blocks at 15s");
		CHECK(forge_net_rate_limit_allow(&b, 36000u, FORGE_RATE_SAVE_REQ) == 1, "!FW allowed after 31s");
	}
	else CASE("v45_join_isolation")
	{
		s_test_forge_net_ver = FORGE_NETWORK_VERSION;
		CHECK(HALO_PORT_JOIN_VERSION(0xC636u) == FORGE_NETWORK_VERSION,
			"Forge v2.15.6 join version with v45 capability bits unwraps to 0x4636");
		CHECK(HALO_PORT_NETWORK_VERSION_PLAYS(HALO_PORT_JOIN_VERSION(0xC636u), 0),
			"Forge host accepts Forge v2.15.6 client with v45 feature bits");
		CHECK(HALO_PORT_NETWORK_VERSION_PLAYS(HALO_PORT_JOIN_VERSION(0x4636u), 0),
			"Forge host accepts bare 0x4636 Forge client");
		CHECK(!HALO_PORT_NETWORK_VERSION_PLAYS(HALO_PORT_JOIN_VERSION(0xC02Du), 0),
			"Forge host rejects stock v45+features client");
		CHECK(!HALO_PORT_NETWORK_VERSION_PLAYS(45u, 0),
			"Forge host rejects plain stock v45 client");

		s_test_forge_net_ver = HALO_PORT_NETWORK_VERSION_STOCK;
		CHECK(HALO_PORT_JOIN_VERSION(0xC02Du) == 45u,
			"Stock host unwraps v45+features join version to 45");
		CHECK(HALO_PORT_NETWORK_VERSION_PLAYS(HALO_PORT_JOIN_VERSION(0xC02Du), 0),
			"Stock host accepts v45+features client");
		CHECK(HALO_PORT_NETWORK_VERSION_PLAYS(44u, 1),
			"Stock host accepts v44 MCC client");
		CHECK(HALO_PORT_NETWORK_VERSION_PLAYS(43u, 0),
			"Stock host accepts v43 client");
		CHECK(!HALO_PORT_NETWORK_VERSION_PLAYS(HALO_PORT_JOIN_VERSION(0xC636u), 0),
			"Stock host rejects Forge v2.15.6 client");
		CHECK(!HALO_PORT_NETWORK_VERSION_PLAYS(0x4636u, 0),
			"Stock host rejects bare Forge 0x4636 client");
	}
	return 0;
}
