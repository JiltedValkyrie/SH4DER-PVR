# SH4DER-PVR (the soft character shadows are in this library: src/sh4dow_dc.c, src/sh4dow_foot.c, include/sh4dow_dc.h, include/sh4dow_heightfield.h)
#
#   make test                       host check, on SH4ZAM's software back-end (needs third_party/sh4zam or SH4ZAM=<checkout>; runs check-sh4zam first): test/shade_test, test/foot_test, example/example, example/quickstart, example/feet, test/core_test, test/blade_test, test/holo_test, test/bloom_test, test/look_test, test/taa_test, test/frame_test, test/glow_test, test/warp_test, test/trail_test, test/lens_test, test/focus_test, test/visor_test, test/torch_test, test/ao_test, test/guard_test, test/sss_test, test/spark_test, test/bolt_test, test/motes_test, test/fxbase_test, test/emit_test, test/splash_test, test/puddle_test, test/fxcam_test, test/deform_test, test/pl4nar_test, test/pool_test, test/ramp_test, test/distfade_test, test/depthfade_test, test/campath_test, test/costsweep_test, test/aolook_test, test/viewcull_test, test/psm_test, test/psm_raster_test, test/psm_raster_split_test, test/psm_raster_uniform_test, test/colour_test, test/psm_pvr_test, test/page_test, test/fxlabel_test, test/fakeaf_test, test/ground_test, example/blade
#   make test-shz                   the same as make test
#   make dc SH4ZAM=<checkout>       Dreamcast library build/libsh4der_core.a (KallistiOS environment sourced; includes the soft character shadows and foot cones)
#   make bench SH4ZAM=<checkout>    Dreamcast timing program build/bench.elf (bench/bench.c, the soft shadows' three vertex loops); run it on the console
#   make test-dc SH4ZAM=<checkout>  build/*_test.elf: every test on the Dreamcast path
#   make demo SH4ZAM=<checkout>     the demo disc out/cdi/sh4der-demo.cdi (KallistiOS environment sourced; needs python and mkdcdisc)
#   make dc DEMO=1 SH4ZAM=<checkout> the library, and with the flag DEMO=1 the demo disc as well
#   make clean

CC      ?= cc
CFLAGS  ?= -O3
BUILD    = build
SRC      = src/sh4dow_dc.c src/sh4dow_foot.c src/sh4der_hiscore.c src/sh4der_rumble.c src/sh4der_core.c src/sh4der_blade.c src/sh4der_holo.c src/sh4der_bloom.c src/sh4der_glow.c src/sh4der_frame.c src/sh4der_warp.c src/sh4der_trail.c src/sh4der_lens.c src/sh4der_focus.c src/sh4der_visor.c src/sh4der_torch.c src/sh4der_ca.c src/sh4der_shafts.c src/sh4der_spark.c src/sh4der_pl4nar.c src/sh4der_bolt.c src/sh4der_motes.c src/sh4der_pvrx.c src/sh4der_dmaq.c src/sh4der_psm_a.c src/sh4der_impact.c src/sh4der_emit.c src/sh4der_splash.c src/sh4der_puddle.c src/sh4der_depthfade.c
HDR      = include/sh4der_core.h include/sh4der_menu.h include/sh4der_hiscore.h include/sh4der_fakeaf.h include/sh4der_ground.h include/sh4der_hexheat.h include/sh4der_pvrx.h include/sh4der_dmaq.h include/sh4der_sqsend.h include/sh4der_blade.h include/sh4der_holo.h include/sh4der_bloom.h include/sh4der_look.h include/sh4der_taa.h include/sh4der_frame.h include/sh4der_glow.h include/sh4der_warp.h include/sh4der_trail.h include/sh4der_lens.h include/sh4der_focus.h include/sh4der_visor.h include/sh4der_torch.h include/sh4der_ao.h include/sh4der_ca.h include/sh4der_shafts.h include/sh4der_guard.h include/sh4der_tilecut.h include/sh4der_split.h include/sh4der_fault.h include/sh4der_aobake.h include/sh4der_aosky.h include/sh4der_uvwarp.h include/sh4der_sss.h include/sh4der_spark.h include/sh4der_pl4nar.h include/sh4der_pool.h include/sh4der_ramp.h include/sh4der_distfade.h include/sh4der_depthfade.h include/sh4der_campath.h include/sh4der_costsweep.h include/sh4der_aolook.h include/sh4der_viewcull.h include/sh4der_colour.h include/sh4der_psm.h include/sh4der_psm_raster.h include/sh4der_psm_pvr.h include/sh4der_psm_a.h include/sh4der_bolt.h include/sh4der_motes.h include/sh4der_deform.h include/sh4der_mist.h include/sh4der_rise.h include/sh4der_film.h include/sh4der_timebase.h include/sh4der_cloudvolume.h include/sh4dow_dc.h include/sh4dow_heightfield.h demo/matchlight/matchlight_scene.h include/sh4der_aomesh.h include/sh4der_raytri.h include/sh4der_normalmap.h include/sh4der_bump.h include/sh4der_fxlabel.h include/sh4der_page.h include/sh4der_qrpage.h include/sh4der_softfade.h include/sh4der_suite.h include/sh4der_water.h include/sh4der_fxbase.h include/sh4der_emit.h include/sh4der_splash.h include/sh4der_puddle.h include/sh4der_fxcam.h

# kos-cc and kos-ar are the KallistiOS wrappers: they add its flags, its include paths and, when linking, its libraries.
# Not named KOS_CC / KOS_AR: the KallistiOS environment already sets those to the bare compiler and archiver.
# Each Dreamcast compile first runs tools/check_kos_abi.py: it refuses a shell where environ.sh fell back to
# -m4-single-only (KallistiOS itself is -m4-single, so float arguments would land in the wrong registers).
DC_CC   ?= $(PYTHON) tools/check_kos_abi.py && kos-cc
DC_AR   ?= kos-ar
# SH4ZAM (MIT, Falco Girgis) is a git submodule of this repository at third_party/sh4zam, pinned to one commit of its master (0.11.0 now): `git submodule update --init` fetches it, `make check-sh4zam` says so when it is empty.
# Override SH4ZAM to use another checkout.
SH4ZAM  ?= third_party/sh4zam
# KOSMOS Maths (header-only, on top of SH4ZAM) is included in third_party/kosmaths; the ocean demo needs it. Override KOSMATHS to use another checkout.
KOSMATHS ?= third_party/kosmaths
DCE_INC  = $(if $(KOSMATHS),-I$(KOSMATHS)/include)
# Every host test and host tool builds the one way: SH4ZAM's headers with its software back-end (its source/sw files linked), gnu11 as SH4ZAM needs.
HOST_SW  = $(wildcard $(SH4ZAM)/source/sw/*.c)
HOST_CC  = $(CC) $(CFLAGS) -std=gnu11 -Wall -Wextra -DSH4DER_TEST_TOL=0.0005f -DSH4DOW_TEST_TOL=0.0005f -Iinclude -I$(SH4ZAM)/include $(DCE_INC)
# The soft character shadows are in this repository (src/sh4dow_dc.c, src/sh4dow_foot.c; the column feather every effect here uses is include/sh4dow_dc.h)
DC_FLAGS = -O3 -Wall -Wextra -Iinclude -I$(SH4ZAM)/include $(DCE_INC) -ffast-math -ffp-contract=fast -mfsrra -mfsca -fno-math-errno
TESTS    = core_test blade_test holo_test bloom_test look_test taa_test frame_test glow_test warp_test trail_test lens_test focus_test visor_test torch_test ao_test ca_test shafts_test guard_test tilecut_test split_test pvrx_test dmaq_test uvwarp_test water_test ocean_scene_test sss_test spark_test pl4nar_test pool_test softfade_test ramp_test distfade_test depthfade_test campath_test costsweep_test aolook_test viewcull_test psm_test psm_raster_test psm_raster_split_test psm_raster_uniform_test colour_test psm_pvr_test psm_a_test psm_scene_test psm_mapsrc_test psm_town_test fault_test bolt_test motes_test fxbase_test emit_test splash_test puddle_test fxcam_test deform_test mist_test rise_test film_test timebase_test vhs_test hexheat_test cloudvolume_test matchlight_scene_test boxfig_test skate_test shake_test impact_test aobake_test aomesh_test aosky_test fakeaf_test dofmip_test ground_test shade_test foot_test suite_test raytri_test menu_test hiscore_test waitrun_test music_test beat_test curve_test sqsend_test fur_test boxfur_test chase_test xray_test bakeview_test bumplit_test cells_test blobs_test ripple_test negative_test fogcurve_test clampblend_test mipmask_test mipzone_test modbox_test quaddiv_test passcol_test
# Soft character shadows: examples (make test builds and runs them; defined before the test: rule reads it)
EXAMPLES_SH4DOW = $(BUILD)/example $(BUILD)/quickstart $(BUILD)/feet $(BUILD)/sqsend

.PHONY: test test-shz dc dc-check test-dc demo clean pl4nar-demo psm-demo check-sh4zam check-tuning test-demo

# Fails, with the git clone line, when SH4ZAM is missing or older than 0.10 (or has no shz_opaquef); also runs the script's own self-test.
check-sh4zam:
	$(PYTHON) tools/check_kosmaths.py --self-test
	$(PYTHON) tools/check_kosmaths.py
	$(PYTHON) tools/check_sh4zam.py --self-test
	$(PYTHON) tools/check_kos_abi.py --self-test
	$(PYTHON) tools/check_elf_abi.py --self-test
	$(PYTHON) tools/check_sh4zam.py $(SH4ZAM)

# Fails when a README tuning table row is not its header's SH4DER_* value, names nothing, or is not a number; a macro with no
# row fails too (--strict). Also runs the script's own self-test. Standard library python only.
check-tuning:
	$(PYTHON) tools/check_tuning.py --self-test
	$(PYTHON) tools/check_tuning.py --strict

# The street driving demo (demo/pl4nar): planar reflection, light pools and halos. One script from a clean checkout to an image:
# it fetches CC0 art, cuts it in Blender, bakes, compiles and runs mkdcdisc. PL4NAR_ARGS: e.g. --rtt --pin (see demo/pl4nar/README.md).
pl4nar-demo:
	test -n "$(SH4ZAM)" || { echo "set SH4ZAM to your SH4ZAM checkout"; exit 1; }
	$(PYTHON) demo/pl4nar/build.py --sh4zam $(SH4ZAM) $(PL4NAR_ARGS)

# The software perspective shadow map demo (demo/psm): host only. Fetches Spot (CC0) once, renders a uniform map and a PSM
# with the same map size to demo/psm/out, and joins them (needs python and Pillow for the sheet).
psm-demo: $(BUILD)/psm_demo
	$(PYTHON) demo/psm/tools/fetch.py
	mkdir -p demo/psm/out
	$(BUILD)/psm_demo $(PSM_ARGS)
	$(PYTHON) demo/psm/tools/sheet.py demo/psm/out 2

$(BUILD)/psm_demo: demo/psm/psm_demo.c include/sh4der_psm.h
	@mkdir -p $(BUILD)
	@$(PYTHON) tools/check_sh4zam.py $(SH4ZAM)
	$(HOST_CC) $< src/sh4der_core.c $(HOST_SW) -lm -o $@

test: check-sh4zam check-tuning test-demo $(addprefix $(BUILD)/,$(TESTS)) $(BUILD)/blade $(BUILD)/page_test $(BUILD)/fxlabel_test $(EXAMPLES_SH4DOW)
	$(BUILD)/core_test
	$(PYTHON) tools/page_crc.py --self-test
	$(PYTHON) tools/qr_check.py --self-test
	$(PYTHON) tools/make_credits.py --self-test
	$(PYTHON) tools/grit_gen.py --self-test
	$(PYTHON) tools/check_coupe.py --self-test
	$(PYTHON) tools/check_credits.py --self-test
	for d in $(CREDITS_DIRS); do $(PYTHON) tools/check_credits.py --root $$d || exit 1; done
	$(BUILD)/page_test
	$(BUILD)/fxlabel_test
	$(BUILD)/blade_test
	$(BUILD)/holo_test
	$(BUILD)/bloom_test
	$(BUILD)/look_test
	$(BUILD)/taa_test
	$(BUILD)/frame_test
	$(BUILD)/glow_test
	$(BUILD)/warp_test
	$(BUILD)/trail_test
	$(BUILD)/lens_test
	$(BUILD)/focus_test
	$(BUILD)/visor_test
	$(BUILD)/torch_test
	$(BUILD)/ao_test
	$(BUILD)/ca_test
	$(BUILD)/shafts_test
	$(BUILD)/guard_test
	$(BUILD)/tilecut_test
	$(BUILD)/split_test
	$(BUILD)/aobake_test
	$(BUILD)/aomesh_test
	$(BUILD)/suite_test
	$(BUILD)/raytri_test
	$(BUILD)/menu_test
	$(BUILD)/hiscore_test
	$(BUILD)/aosky_test
	$(BUILD)/fakeaf_test
	$(BUILD)/dofmip_test
	$(BUILD)/ground_test
	$(BUILD)/pvrx_test
	$(BUILD)/dmaq_test
	$(BUILD)/waitrun_test
	$(BUILD)/music_test
	$(BUILD)/beat_test
	$(BUILD)/curve_test
	$(BUILD)/sqsend_test
	$(BUILD)/water_test
	$(BUILD)/ocean_scene_test
	$(BUILD)/sss_test
	$(BUILD)/uvwarp_test
	$(BUILD)/spark_test
	$(BUILD)/pl4nar_test
	$(BUILD)/pool_test
	$(BUILD)/softfade_test
	$(BUILD)/ramp_test
	$(BUILD)/distfade_test
	$(BUILD)/depthfade_test
	$(BUILD)/campath_test
	$(BUILD)/costsweep_test
	$(BUILD)/aolook_test
	$(BUILD)/viewcull_test
	$(BUILD)/psm_test
	$(BUILD)/psm_raster_test
	$(BUILD)/psm_raster_split_test
	$(BUILD)/psm_raster_uniform_test
	$(BUILD)/colour_test
	$(BUILD)/psm_pvr_test
	$(BUILD)/psm_a_test
	$(BUILD)/psm_scene_test
	$(BUILD)/psm_mapsrc_test
	$(BUILD)/psm_town_test
	$(BUILD)/fault_test
	$(BUILD)/bolt_test
	$(BUILD)/motes_test
	$(BUILD)/fxbase_test
	$(BUILD)/emit_test
	$(BUILD)/splash_test
	$(BUILD)/puddle_test
	$(BUILD)/fxcam_test
	$(PYTHON) tools/check_nodes.py --self-test
	$(PYTHON) tools/check_nodes.py
	$(PYTHON) tools/check_waits.py --self-test
	$(PYTHON) tools/check_waits.py
	$(PYTHON) tools/check_slowcalls.py --self-test
	$(PYTHON) tools/check_slowcalls.py
	$(PYTHON) tools/check_clears.py --self-test
	$(PYTHON) tools/check_clears.py
	$(PYTHON) tools/check_sends.py
	$(BUILD)/deform_test
	$(BUILD)/mist_test
	$(BUILD)/rise_test
	$(BUILD)/fur_test
	$(BUILD)/boxfur_test
	$(BUILD)/chase_test
	$(BUILD)/boxfig_test
	$(BUILD)/xray_test
	$(BUILD)/bakeview_test
	$(BUILD)/bumplit_test
	$(BUILD)/cells_test
	$(BUILD)/blobs_test
	$(BUILD)/ripple_test
	$(BUILD)/negative_test
	$(BUILD)/fogcurve_test
	$(BUILD)/clampblend_test
	$(BUILD)/mipmask_test
	$(BUILD)/mipzone_test
	$(BUILD)/modbox_test
	$(BUILD)/quaddiv_test
	$(BUILD)/passcol_test
	$(BUILD)/skate_test
	$(BUILD)/shake_test
	$(BUILD)/impact_test
	$(BUILD)/film_test
	$(BUILD)/timebase_test
	$(BUILD)/vhs_test
	$(BUILD)/hexheat_test
	$(BUILD)/cloudvolume_test
	$(BUILD)/matchlight_scene_test
	$(BUILD)/shade_test
	$(BUILD)/foot_test
	$(BUILD)/example
	$(BUILD)/quickstart
	$(BUILD)/feet
	$(BUILD)/sqsend
	$(BUILD)/blade

$(BUILD)/%: $(SRC) $(HDR)
	@$(PYTHON) tools/check_sh4zam.py $(SH4ZAM)
	@mkdir -p $(BUILD)
	$(HOST_CC) $(filter %.c,$^) $(HOST_SW) -lm -o $@

$(BUILD)/core_test: test/core_test.c
$(BUILD)/blade_test: test/blade_test.c
$(BUILD)/holo_test: test/holo_test.c
$(BUILD)/bloom_test: test/bloom_test.c
$(BUILD)/look_test: test/look_test.c
$(BUILD)/taa_test: test/taa_test.c
$(BUILD)/frame_test: test/frame_test.c
$(BUILD)/glow_test: test/glow_test.c
$(BUILD)/warp_test: test/warp_test.c
$(BUILD)/trail_test: test/trail_test.c
$(BUILD)/lens_test: test/lens_test.c
$(BUILD)/focus_test: test/focus_test.c
$(BUILD)/visor_test: test/visor_test.c
$(BUILD)/torch_test: test/torch_test.c
$(BUILD)/ao_test: test/ao_test.c
$(BUILD)/ca_test: test/ca_test.c
$(BUILD)/shafts_test: test/shafts_test.c
$(BUILD)/guard_test: test/guard_test.c
$(BUILD)/tilecut_test: test/tilecut_test.c
$(BUILD)/split_test: test/split_test.c
$(BUILD)/aobake_test: test/aobake_test.c include/sh4der_aobake.h tools/ao_bake_core.h
$(BUILD)/aomesh_test: test/aomesh_test.c include/sh4der_aomesh.h include/sh4der_raytri.h
$(BUILD)/raytri_test: test/raytri_test.c include/sh4der_raytri.h include/sh4der_core.h
$(BUILD)/suite_test: test/suite_test.c include/sh4der_suite.h include/sh4der_menu.h include/sh4der_music.h
$(BUILD)/menu_test: test/menu_test.c include/sh4der_menu.h
$(BUILD)/hiscore_test: test/hiscore_test.c include/sh4der_hiscore.h
$(BUILD)/page_test: test/page_test.c include/sh4der_page.h
$(BUILD)/fxlabel_test: test/fxlabel_test.c include/sh4der_fxlabel.h
$(BUILD)/aosky_test: test/aosky_test.c include/sh4der_aosky.h
$(BUILD)/fakeaf_test: test/fakeaf_test.c include/sh4der_fakeaf.h include/sh4der_ramp.h
$(BUILD)/dofmip_test: test/dofmip_test.c include/sh4der_dofmip.h
$(BUILD)/ground_test: test/ground_test.c include/sh4der_ground.h
$(BUILD)/pvrx_test: test/pvrx_test.c include/sh4der_pvrx.h
$(BUILD)/dmaq_test: test/dmaq_test.c include/sh4der_dmaq.h
$(BUILD)/waitrun_test: test/waitrun_test.c include/sh4der_waitrun.h
$(BUILD)/music_test: test/music_test.c include/sh4der_music.h
$(BUILD)/beat_test: test/beat_test.c include/sh4der_beat.h
$(BUILD)/curve_test: test/curve_test.c include/sh4der_curve.h
$(BUILD)/sqsend_test: test/sqsend_test.c include/sh4der_sqsend.h $(KOSMATHS)/include/ksma_sqsend.h
	@$(PYTHON) tools/check_sh4zam.py $(SH4ZAM)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -std=gnu11 -Wall -Wextra -Iinclude -I$(SH4ZAM)/include $(DCE_INC) $< $(SH4ZAM)/source/sw/shz_xmtrx_sw.c -lm -o $@
$(BUILD)/water_test: test/water_test.c include/sh4der_water.h include/sh4der_sss.h include/sh4dow_heightfield.h
$(BUILD)/sss_test: test/sss_test.c include/sh4der_sss.h
$(BUILD)/uvwarp_test: test/uvwarp_test.c
$(BUILD)/spark_test: test/spark_test.c
$(BUILD)/pl4nar_test: test/pl4nar_test.c include/sh4der_water.h include/sh4der_sss.h
$(BUILD)/pool_test: test/pool_test.c include/sh4der_pool.h include/sh4der_ramp.h
$(BUILD)/softfade_test: test/softfade_test.c include/sh4der_softfade.h include/sh4der_pool.h include/sh4der_ramp.h
$(BUILD)/ramp_test: test/ramp_test.c include/sh4der_ramp.h
$(BUILD)/distfade_test: test/distfade_test.c include/sh4der_distfade.h include/sh4der_ramp.h
$(BUILD)/depthfade_test: test/depthfade_test.c include/sh4der_depthfade.h
$(BUILD)/campath_test: test/campath_test.c include/sh4der_campath.h
$(BUILD)/costsweep_test: test/costsweep_test.c include/sh4der_costsweep.h include/sh4der_campath.h
$(BUILD)/aolook_test: test/aolook_test.c include/sh4der_aolook.h
$(BUILD)/viewcull_test: test/viewcull_test.c include/sh4der_viewcull.h include/sh4der_psm.h
$(BUILD)/psm_test: test/psm_test.c
$(BUILD)/psm_raster_test: test/psm_raster_test.c include/sh4der_psm_raster.h
$(BUILD)/psm_raster_split_test: test/psm_raster_split_test.c include/sh4der_psm_raster.h
$(BUILD)/psm_raster_uniform_test: test/psm_raster_uniform_test.c include/sh4der_psm_raster.h
$(BUILD)/colour_test: test/colour_test.c include/sh4der_colour.h
$(BUILD)/psm_pvr_test: test/psm_pvr_test.c include/sh4der_psm_pvr.h include/sh4der_psm_raster.h
$(BUILD)/psm_a_test: test/psm_a_test.c include/sh4der_psm_a.h include/sh4der_psm_pvr.h include/sh4der_psm.h include/sh4der_psm_raster.h
$(BUILD)/psm_scene_test: test/psm_scene_test.c demo/psm/psm_scene.h demo/psm/psm_town.h include/sh4der_psm_pvr.h include/sh4der_psm_raster.h include/sh4der_guard.h
$(BUILD)/psm_mapsrc_test: test/psm_mapsrc_test.c demo/psm/psm_mapsrc.h demo/psm/psm_scene.h demo/psm/psm_town.h include/sh4der_psm_pvr.h include/sh4der_psm_raster.h include/sh4der_guard.h
$(BUILD)/fault_test: test/fault_test.c include/sh4der_fault.h
# The town (demo/psm/psm_town.h) needs its mesh: demo/psm/tools/bake_town.py writes it into the build folder, from the
# Modular Village zip (CC0, demo/psm/fetch_table.json) when demo/psm/tools/fetch.py has fetched it, from stand-in boxes when
# not. The kit's props are cut by third_party/dc-forerunner/tools/lod/qem_decimate.py, imported from there.
# SQUARE=square: the walled square in its place (demo/psm/tools/bake_square.py, the same header; its pieces from the
# Fantasy Town Kit, CC0, fetch_table.json; stand-ins when the zip is missing), into $(BUILD)/psm_square. The default is
# the town. PSM_SQUARE_ZIP= points at a copy elsewhere. The square's build also starts psm_dc.c with the lazy shed plan
# and all three placement options (PSM_PLAN_LAZY 1, PSM_PLACE_DEFAULT 7: psm_dc.c); PSM_DC_EXTRA= adds more flags.
SQUARE       ?= town
PSM_DC_EXTRA ?=
PSM_SQUARE_ZIP ?= demo/psm/assets/_dl/kenney_fantasy-town-kit_2.0.zip
# SQUARE=closed: the same square shut all round (bake_square.py --closed: gates, the faces no eye in the walk sees left
# out, the ground that can be seen in the header), into $(BUILD)/psm_closed; psm_dc.c's PSM_WORLD_BOUND then has its bound.
PSM_TOWN_BAKE_ARGS =
ifeq ($(SQUARE),square)
PSM_TOWN_ZIP  = $(PSM_SQUARE_ZIP)
PSM_TOWN_DIR  = $(BUILD)/psm_square
PSM_TOWN_BAKE = demo/psm/tools/bake_square.py
PSM_SQUARE_FLAGS = -DPSM_PLAN_LAZY=1 -DPSM_PLACE_DEFAULT=7u
else ifeq ($(SQUARE),closed)
PSM_TOWN_ZIP  = $(PSM_SQUARE_ZIP)
PSM_TOWN_DIR  = $(BUILD)/psm_closed
PSM_TOWN_BAKE = demo/psm/tools/bake_square.py
PSM_TOWN_BAKE_ARGS = --closed
PSM_SQUARE_FLAGS = -DPSM_PLAN_LAZY=1 -DPSM_PLACE_DEFAULT=7u
else
PSM_TOWN_ZIP  = demo/psm/assets/_dl/modular_village_collection.zip
PSM_TOWN_DIR  = $(BUILD)/psm_town
PSM_TOWN_BAKE = demo/psm/tools/bake_town.py
endif
PSM_TOWN_H    = $(PSM_TOWN_DIR)/psm_town_mesh.h
# Its air (demo/psm/psm_sky.h): the sky band's texture, baked by demo/psm/tools/bake_sky.py from the Poly Haven sky (CC0,
# fetch_table.json) when it has been fetched, a gradient stand-in when not.
PSM_SKY_HDR   = demo/psm/assets/_dl/kloofendal_48d_partly_cloudy_puresky_2k.hdr
PSM_SKY_H     = $(BUILD)/psm_sky/psm_sky_tex.h
PSM_TOWN_DEPS = demo/psm/psm_scene.h demo/psm/psm_town.h demo/psm/psm_sky.h demo/psm/psm_send.h include/sh4der_psm_pvr.h include/sh4der_psm_raster.h include/sh4der_guard.h include/sh4der_tilecut.h $(PSM_TOWN_H) $(PSM_SKY_H)
PSM_TOWN_INC  = -DPSM_HAVE_TOWN -I$(PSM_TOWN_DIR) -I$(BUILD)/psm_sky
$(PSM_TOWN_H): $(PSM_TOWN_BAKE) demo/psm/tools/bake_town.py $(wildcard $(PSM_TOWN_ZIP))
	@mkdir -p $(PSM_TOWN_DIR)
	$(PYTHON) -I $(PSM_TOWN_BAKE) $(if $(wildcard $(PSM_TOWN_ZIP)),$(PSM_TOWN_ZIP),-) $@ --json $(PSM_TOWN_DIR)/psm_town_mesh.json $(PSM_TOWN_BAKE_ARGS)
# the closed square for its host test (psm_bound_test), whatever SQUARE is: stand-in boxes when the kit's zip is missing
PSM_CLOSED_H  = $(BUILD)/psm_closed_test/psm_town_mesh.h
$(PSM_CLOSED_H): demo/psm/tools/bake_square.py demo/psm/tools/bake_town.py demo/psm/psm_town.h $(wildcard $(PSM_SQUARE_ZIP))
	@mkdir -p $(BUILD)/psm_closed_test
	$(PYTHON) -I demo/psm/tools/bake_square.py $(if $(wildcard $(PSM_SQUARE_ZIP)),$(PSM_SQUARE_ZIP),-) $@ --json $(BUILD)/psm_closed_test/psm_town_mesh.json --closed
$(PSM_SKY_H): demo/psm/tools/bake_sky.py $(wildcard $(PSM_SKY_HDR))
	@mkdir -p $(BUILD)/psm_sky
	$(PYTHON) -I demo/psm/tools/bake_sky.py $(if $(wildcard $(PSM_SKY_HDR)),$(PSM_SKY_HDR),-) $@ --json $(BUILD)/psm_sky/psm_sky_tex.json
$(BUILD)/psm_town_test: test/psm_town_test.c $(PSM_TOWN_DEPS) $(SRC) $(HDR)
	@mkdir -p $(BUILD)
	@$(PYTHON) tools/check_sh4zam.py $(SH4ZAM)
	$(HOST_CC) $(PSM_TOWN_INC) $(filter %.c,$^) $(HOST_SW) -lm -o $@

# The demos' own host tests (their headers and build tools, not the library's): `make test` runs them through test-demo.
# Plain C, and python's standard library only (no Pillow, no Blender, no KallistiOS). The two town tests use the town's
# mesh and sky as psm_town_test does (stand-ins when nothing was fetched). The hero street's replay needs its set, baked
# from the Space Kit zip (CC0, a download by hand, sha256 checked by demo/psm/hero/tools/bake_strip.py): with no zip at
# HERO_STRIP_ZIP it is not run and a line says so. Not wired, it needs Pillow: demo/psm/tools/suite_skin.py.
# The street demo's controls table is checked in each of its seven builds. Its snap test (the autorun never snaps the
# car) is the demo itself on the host: it needs the baked assets (demo/pl4nar/build/gen/assets_gen.c, from build.py or
# tools/bake.py: fetched art, Pillow, Blender) and SH4ZAM's software matrix file; without either it is not run and a
# line says so. The street layout only. psm_place_cmp draws 432 pictures: about 20 s.
DEMO_T          = $(BUILD)/demo_test
# every demo folder with a CREDITS.md; tools/check_credits.py checks each one's terms (and its art rows)
CREDITS_DIRS    = demo/bioinvaders demo/fur demo/matchlight demo/pl4nar demo/psm demo/psm/ao demo/psm/corr demo/psm/suite/boxart demo/pvrhacks demo/skater demo/thepaperdancers demo/weather
DEMO_CC         = $(HOST_CC) $(HOST_SW)
DEMO_TESTS      = heat_test heat_hex_test suite_ui_test suite_view_test psm_viewcost_test psm_viewcost8_test psm_viewcost8s_test psm_viewcost9_test psm_colour_test psm_plan_test psm_plan_inline_test psm_keep_test psm_bound_test psm_mapfast_test psm_gsize_test psm_fade_test psm_uv16_test psm_gtex_test psm_ao_test psm_place_cmp ao_bake_test fx_tables_test skater_scene_test weather_scene_test ph_scene_test ph_craft_test ph_blocks_test ph_cells_test ph_lava_test ph_rain_test ph_neg_test ph_fog_test ph_clamp_test ph_mip_test ph_box_test ph_div_test ph_bio_test bi_sim_test bi_view_test ph_credit_test ph_menu_test
CONTROLS_TESTS  = controls_street controls_map controls_hills controls_wet controls_street_drive controls_map_drive controls_hills_drive
controls_street_F       =
controls_map_F          = -DPL4NAR_MAP
controls_hills_F        = -DPL4NAR_MAP -DPL4NAR_HILLS
controls_wet_F          = -DPL4NAR_WET
controls_street_drive_F = -DPL4NAR_DRIVE
controls_map_drive_F    = -DPL4NAR_MAP -DPL4NAR_DRIVE
controls_hills_drive_F  = -DPL4NAR_MAP -DPL4NAR_HILLS -DPL4NAR_DRIVE
SNAP_GEN        = demo/pl4nar/build/gen
SNAP_SW         = $(HOST_SW)
SNAP_TEST       = $(if $(wildcard $(SNAP_GEN)/assets_gen.c),$(if $(wildcard $(SNAP_SW)),$(DEMO_T)/snap_test))
HERO_STRIP_ZIP ?= demo/pl4nar/assets/_dl/spacekit_2.0.zip
HERO_STRIP_TEST = $(if $(wildcard $(HERO_STRIP_ZIP)),$(DEMO_T)/hero_strip_test)
QRPAGE_TEST     = $(if $(wildcard demo/psm/assets/_dl/qrcodegen.c),$(DEMO_T)/qrpage_test)
test-demo: $(addprefix $(DEMO_T)/,$(DEMO_TESTS) $(CONTROLS_TESTS)) $(HERO_STRIP_TEST) $(SNAP_TEST) $(QRPAGE_TEST)
	$(PYTHON) demo/psm/hero/tools/bake_strip.py --self-test
	$(PYTHON) -I demo/psm/suite/test/suite_list_test.py
	$(DEMO_T)/heat_test
	$(DEMO_T)/heat_hex_test
	$(DEMO_T)/suite_ui_test
	$(DEMO_T)/suite_view_test
	$(DEMO_T)/psm_colour_test
	$(DEMO_T)/psm_plan_test
	$(DEMO_T)/psm_plan_inline_test
	$(DEMO_T)/psm_keep_test
	$(DEMO_T)/psm_bound_test
	$(DEMO_T)/psm_mapfast_test
	$(DEMO_T)/psm_gsize_test
	$(DEMO_T)/psm_fade_test
	$(DEMO_T)/psm_uv16_test
	$(DEMO_T)/psm_gtex_test
	$(DEMO_T)/psm_viewcost_test
	$(DEMO_T)/psm_viewcost8_test
	$(DEMO_T)/psm_viewcost8s_test
	$(DEMO_T)/psm_viewcost9_test
	$(DEMO_T)/psm_ao_test
	$(DEMO_T)/psm_place_cmp
	$(DEMO_T)/ao_bake_test
	$(DEMO_T)/fx_tables_test
	$(DEMO_T)/skater_scene_test
	$(DEMO_T)/weather_scene_test
	$(DEMO_T)/ph_scene_test
	$(DEMO_T)/ph_craft_test
	$(DEMO_T)/ph_blocks_test
	$(DEMO_T)/ph_cells_test
	$(DEMO_T)/ph_lava_test
	$(DEMO_T)/ph_rain_test
	$(DEMO_T)/ph_neg_test
	$(DEMO_T)/ph_fog_test
	$(DEMO_T)/ph_clamp_test
	$(DEMO_T)/ph_mip_test
	$(DEMO_T)/ph_box_test
	$(DEMO_T)/ph_div_test
	$(DEMO_T)/ph_bio_test
	$(DEMO_T)/bi_sim_test
	$(DEMO_T)/bi_view_test
	$(DEMO_T)/ph_credit_test
	$(DEMO_T)/ph_menu_test
	$(foreach c,$(CONTROLS_TESTS),$(DEMO_T)/$(c) &&) true
	$(if $(QRPAGE_TEST),mkdir -p $(DEMO_T)/qrpage && $(QRPAGE_TEST) $(DEMO_T)/qrpage && $(PYTHON) tools/qr_check.py --matrices $(DEMO_T)/qrpage/qr_matrices.txt,@echo "qrpage_test: NOT RUN, no demo/psm/assets/_dl/qrcodegen.c (demo/psm/tools/fetch.py)")
	$(if $(HERO_STRIP_TEST),$(HERO_STRIP_TEST),@echo "hero_strip_test: NOT RUN, no $(HERO_STRIP_ZIP)")
	$(if $(SNAP_TEST),$(SNAP_TEST),@echo "snap_test: NOT RUN, no $(SNAP_GEN)/assets_gen.c or no $(SNAP_SW)")

$(DEMO_T)/heat_test: demo/pl4nar/host/heat_test.c demo/pl4nar/src/heat.h include/sh4der_core.h
$(DEMO_T)/heat_hex_test: demo/pl4nar/host/heat_hex_test.c demo/pl4nar/src/heat_hex.h demo/pl4nar/src/heat.h include/sh4der_hexheat.h include/sh4der_core.h
$(DEMO_T)/suite_ui_test: demo/psm/suite/test/suite_ui_test.c demo/psm/suite/suite_ui.h demo/psm/suite/suite_skin.h demo/psm/suite/suite_nav.h demo/psm/psm_credits.h
$(DEMO_T)/suite_view_test: demo/psm/suite/test/suite_view_test.c demo/psm/suite/suite_view.h demo/psm/suite/suite_ui.h demo/psm/suite/suite_nav.h include/sh4der_menu.h include/sh4der_suite.h
$(DEMO_T)/heat_test $(DEMO_T)/heat_hex_test $(DEMO_T)/suite_ui_test $(DEMO_T)/suite_view_test:
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) $(filter %.c,$^) -lm -o $@
$(DEMO_T)/psm_viewcost_test: demo/psm/test/psm_viewcost_test.c demo/psm/psm_viewcost.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -Idemo/psm $(filter %.c,$^) -lm -o $@
$(DEMO_T)/psm_viewcost8_test: demo/psm/test/psm_viewcost_test.c demo/psm/psm_viewcost.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -DVC_PART=8 -Idemo/psm $(filter %.c,$^) -lm -o $@   # the turn plan's step 0 script (vc-g)
$(DEMO_T)/psm_viewcost8s_test: demo/psm/test/psm_viewcost_test.c demo/psm/psm_viewcost.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -DVC_PART=8 -DVC_SHIP_OPT=56u -Idemo/psm $(filter %.c,$^) -lm -o $@   # the same with the shipping options (turncost --ship)
$(DEMO_T)/psm_viewcost9_test: demo/psm/test/psm_viewcost_test.c demo/psm/psm_viewcost.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -DVC_PART=9 -DVC_SHIP_OPT=212920u -Idemo/psm $(filter %.c,$^) -lm -o $@   # the short run (vc-h): four ground sizes, the fast turn
$(addprefix $(DEMO_T)/,$(CONTROLS_TESTS)): demo/pl4nar/host/controls_test.c demo/pl4nar/src/controls.h demo/pl4nar/src/demo.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) $($(notdir $@)_F) -Idemo/pl4nar/src $(filter %.c,$^) -lm -o $@
$(DEMO_T)/snap_test: demo/pl4nar/host/snap_test.c demo/pl4nar/src/demo.c demo/pl4nar/src/gfx.c demo/pl4nar/src/hud.c demo/pl4nar/host/gfx_host.c $(SNAP_GEN)/assets_gen.c $(SNAP_SW) demo/pl4nar/src/demo.h demo/pl4nar/src/heat.h demo/pl4nar/src/controls.h
	@mkdir -p $(DEMO_T)
	$(CC) $(CFLAGS) -std=gnu11 -Wall -Wextra -DDEMO_HOST -Idemo/pl4nar/src -I$(SNAP_GEN) -Iinclude -I$(SH4ZAM)/include $(filter %.c,$^) -lm -o $@
$(DEMO_T)/fx_tables_test: demo/psm/test/fx_tables_test.c include/sh4der_fxlabel.h demo/psm/ao/ao_fx.h demo/psm/hero/hero_fx.h demo/pl4nar/src/pl4nar_fx.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) $(filter %.c,$^) -lm -o $@
$(DEMO_T)/skater_scene_test: demo/skater/test/skater_scene_test.c demo/skater/skater_scene.h include/sh4der_boxfig.h include/sh4der_skate.h include/sh4der_fur.h include/sh4der_psm_raster.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -Idemo/skater $(filter %.c,$^) -lm -o $@
$(DEMO_T)/weather_scene_test: demo/weather/test/weather_scene_test.c demo/weather/weather_scene.h test/fx_harness.h src/sh4der_emit.c src/sh4der_splash.c src/sh4der_puddle.c include/sh4der_fxbase.h include/sh4der_emit.h include/sh4der_splash.h include/sh4der_puddle.h include/sh4der_costsweep.h include/sh4der_campath.h include/sh4der_chase.h include/sh4der_fxcam.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -Idemo/weather $(filter %.c,$^) -lm -o $@
$(DEMO_T)/ph_scene_test: demo/pvrhacks/test/ph_scene_test.c demo/pvrhacks/ph_scene.h include/sh4der_boxfig.h include/sh4der_chase.h include/sh4der_xray.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -Idemo/pvrhacks $(filter %.c,$^) -lm -o $@
$(DEMO_T)/ph_craft_test: demo/pvrhacks/test/ph_craft_test.c demo/pvrhacks/ph_craft.h demo/pvrhacks/ph_common.h include/sh4der_bakeview.h include/sh4der_chase.h include/sh4der_xray.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -Idemo/pvrhacks $(filter %.c,$^) -lm -o $@
$(DEMO_T)/ph_blocks_test: demo/pvrhacks/test/ph_blocks_test.c demo/pvrhacks/ph_blocks.h demo/pvrhacks/ph_common.h include/sh4der_bumplit.h include/sh4der_chase.h include/sh4der_normalmap.h include/sh4der_xray.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -Idemo/pvrhacks $(filter %.c,$^) -lm -o $@
$(DEMO_T)/ph_cells_test: demo/pvrhacks/test/ph_cells_test.c demo/pvrhacks/ph_cells.h demo/pvrhacks/ph_common.h include/sh4der_cells.h include/sh4der_chase.h include/sh4der_xray.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -Idemo/pvrhacks $(filter %.c,$^) -lm -o $@
$(DEMO_T)/ph_lava_test: demo/pvrhacks/test/ph_lava_test.c demo/pvrhacks/ph_lava.h demo/pvrhacks/ph_common.h include/sh4der_blobs.h include/sh4der_chase.h include/sh4der_xray.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -Idemo/pvrhacks $(filter %.c,$^) -lm -o $@
$(DEMO_T)/ph_rain_test: demo/pvrhacks/test/ph_rain_test.c demo/pvrhacks/ph_rain.h demo/pvrhacks/ph_common.h include/sh4der_ripple.h include/sh4der_bumplit.h include/sh4der_chase.h include/sh4der_xray.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -Idemo/pvrhacks $(filter %.c,$^) -lm -o $@
$(DEMO_T)/ph_neg_test: demo/pvrhacks/test/ph_neg_test.c demo/pvrhacks/ph_neg.h demo/pvrhacks/ph_common.h include/sh4der_negative.h include/sh4der_chase.h include/sh4der_xray.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -Idemo/pvrhacks $(filter %.c,$^) -lm -o $@
$(DEMO_T)/ph_fog_test: demo/pvrhacks/test/ph_fog_test.c demo/pvrhacks/ph_fog.h demo/pvrhacks/ph_common.h include/sh4der_fogcurve.h include/sh4der_chase.h include/sh4der_guard.h include/sh4der_sqsend.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -Idemo/pvrhacks $(filter %.c,$^) -lm -o $@
$(DEMO_T)/ph_clamp_test: demo/pvrhacks/test/ph_clamp_test.c demo/pvrhacks/ph_clamp.h demo/pvrhacks/ph_common.h include/sh4der_clampblend.h include/sh4der_negative.h include/sh4der_chase.h include/sh4der_guard.h include/sh4der_sqsend.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -Idemo/pvrhacks $(filter %.c,$^) -lm -o $@
$(DEMO_T)/ph_mip_test: demo/pvrhacks/test/ph_mip_test.c demo/pvrhacks/ph_mip.h demo/pvrhacks/ph_common.h include/sh4der_mipmask.h include/sh4der_negative.h include/sh4der_chase.h include/sh4der_xray.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -Idemo/pvrhacks $(filter %.c,$^) -lm -o $@
$(DEMO_T)/ph_box_test: demo/pvrhacks/test/ph_box_test.c demo/pvrhacks/ph_box.h demo/pvrhacks/ph_common.h include/sh4der_modbox.h include/sh4der_guard.h include/sh4der_sqsend.h include/sh4der_xray.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -Idemo/pvrhacks $(filter %.c,$^) -lm -o $@
$(DEMO_T)/ph_div_test: demo/pvrhacks/test/ph_div_test.c demo/pvrhacks/ph_div.h demo/pvrhacks/ph_common.h include/sh4der_quaddiv.h include/sh4der_chase.h include/sh4der_guard.h include/sh4der_sqsend.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -Idemo/pvrhacks $(filter %.c,$^) -lm -o $@
$(DEMO_T)/ph_bio_test: demo/pvrhacks/test/ph_bio_test.c demo/pvrhacks/ph_bio.h demo/pvrhacks/ph_common.h include/sh4der_cells.h include/sh4der_blobs.h include/sh4der_ripple.h include/sh4der_bumplit.h include/sh4der_normalmap.h include/sh4der_fogcurve.h include/sh4der_sqsend.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -Idemo/pvrhacks $(filter %.c,$^) -lm -o $@
$(DEMO_T)/bi_sim_test: demo/bioinvaders/test/bi_sim_test.c demo/bioinvaders/bi_sim.h include/sh4der_core.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) $(filter %.c,$^) -lm -o $@
$(DEMO_T)/bi_view_test: demo/bioinvaders/test/bi_view_test.c demo/bioinvaders/bi_view.h demo/bioinvaders/bi_sim.h include/sh4der_core.h include/sh4der_blobs.h include/sh4der_cells.h include/sh4der_hiscore.h include/sh4der_sqsend.h include/sh4der_fogcurve.h include/sh4der_ripple.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) $(filter %.c,$^) -lm -o $@
$(DEMO_T)/ph_credit_test: demo/pvrhacks/test/ph_credit_test.c demo/pvrhacks/ph_credit.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) $(filter %.c,$^) -o $@
$(DEMO_T)/ph_menu_test: demo/pvrhacks/test/ph_menu_test.c demo/pvrhacks/ph_menu.h demo/pvrhacks/ph_songs.h demo/pvrhacks/ph_credit.h demo/pvrhacks/ph_credits.h demo/pvrhacks/ph_qr.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) $(filter %.c,$^) -o $@
$(DEMO_T)/qrpage_test: test/qrpage_test.c include/sh4der_page.h include/sh4der_qrpage.h demo/psm/assets/_dl/qrcodegen.c
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -Idemo/psm/assets/_dl $(filter %.c,$^) -lm -o $@
$(DEMO_T)/psm_colour_test: demo/psm/test/psm_colour_test.c
$(DEMO_T)/psm_plan_test: demo/psm/test/psm_plan_test.c
$(DEMO_T)/psm_keep_test: demo/psm/test/psm_keep_test.c
$(DEMO_T)/psm_ao_test: demo/psm/test/psm_ao_test.c demo/psm/psm_ao.h include/sh4der_aomesh.h include/sh4der_raytri.h
$(DEMO_T)/psm_place_cmp: demo/psm/test/psm_place_cmp.c
$(DEMO_T)/psm_colour_test $(DEMO_T)/psm_plan_test $(DEMO_T)/psm_keep_test $(DEMO_T)/psm_ao_test $(DEMO_T)/psm_place_cmp: src/sh4der_core.c $(PSM_TOWN_DEPS) include/sh4der_core.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) $(PSM_TOWN_INC) $(filter %.c,$^) -lm -o $@
$(DEMO_T)/psm_bound_test: demo/psm/test/psm_bound_test.c src/sh4der_core.c demo/psm/psm_scene.h demo/psm/psm_town.h $(PSM_CLOSED_H) $(PSM_SKY_H) include/sh4der_core.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -DPSM_HAVE_TOWN -I$(BUILD)/psm_closed_test -I$(BUILD)/psm_sky $(filter %.c,$^) -lm -o $@   # the closed square: PSM_WORLD_BOUND
$(DEMO_T)/psm_mapfast_test: demo/psm/test/psm_mapfast_test.c src/sh4der_core.c demo/psm/psm_scene.h demo/psm/psm_send.h demo/psm/psm_town.h $(PSM_CLOSED_H) $(PSM_SKY_H) include/sh4der_core.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -DPSM_HAVE_TOWN -I$(BUILD)/psm_closed_test -I$(BUILD)/psm_sky $(filter %.c,$^) -lm -o $@   # route A's map pass, the fast form against the plain
$(DEMO_T)/psm_gsize_test: demo/psm/test/psm_gsize_test.c src/sh4der_core.c demo/psm/psm_scene.h demo/psm/psm_send.h demo/psm/psm_viewcost.h demo/psm/psm_town.h $(PSM_CLOSED_H) $(PSM_SKY_H) include/sh4der_core.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -DPSM_HAVE_TOWN -I$(BUILD)/psm_closed_test -I$(BUILD)/psm_sky $(filter %.c,$^) -lm -o $@   # the ground's four sizes: the same lattice, no hole, the same lists
$(DEMO_T)/psm_fade_test: demo/psm/test/psm_fade_test.c src/sh4der_core.c demo/psm/psm_scene.h demo/psm/psm_send.h demo/psm/psm_fade_sweep.h demo/psm/psm_town.h include/sh4der_distfade.h include/sh4der_campath.h include/sh4der_costsweep.h $(PSM_CLOSED_H) $(PSM_SKY_H) include/sh4der_core.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -DPSM_HAVE_TOWN -I$(BUILD)/psm_closed_test -I$(BUILD)/psm_sky $(filter %.c,$^) -lm -o $@   # the shadow fade test's tables: the walk clear, the layer's vertices a reach
$(DEMO_T)/psm_uv16_test: demo/psm/test/psm_uv16_test.c src/sh4der_core.c demo/psm/psm_scene.h demo/psm/psm_send.h demo/psm/psm_viewcost.h demo/psm/psm_town.h $(PSM_CLOSED_H) $(PSM_SKY_H) include/sh4der_core.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -DPSM_HAVE_TOWN -I$(BUILD)/psm_closed_test -I$(BUILD)/psm_sky $(filter %.c,$^) -lm -o $@   # sqb10: what 16-bit UVs would do to the ground's texels
$(DEMO_T)/psm_gtex_test: demo/psm/test/psm_gtex_test.c src/sh4der_core.c demo/psm/psm_scene.h demo/psm/psm_town.h include/sh4der_psm_raster.h $(PSM_CLOSED_H) $(PSM_SKY_H) include/sh4der_core.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -DPSM_HAVE_TOWN -I$(BUILD)/psm_closed_test -I$(BUILD)/psm_sky $(filter %.c,$^) -lm -o $@   # route B's ground picture: the same as made whole, the vertex compare's shares
$(DEMO_T)/psm_plan_inline_test:demo/psm/test/psm_plan_test.c src/sh4der_core.c $(PSM_TOWN_DEPS) include/sh4der_core.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -DPSM_SINK_INLINE=1 -DPSM_COLD=1 $(PSM_TOWN_INC) $(filter %.c,$^) -lm -o $@   # the sink's hot path inline and the cold marks (the turn plan's 2 b, 4 c): the same counts
$(DEMO_T)/ao_bake_test: test/ao_bake_test.c tools/ao_bake_core.h demo/psm/ao/room_data.h
	@mkdir -p $(DEMO_T)/room
	$(PYTHON) demo/psm/ao/build.py --room-only --out $(DEMO_T)/room
	$(DEMO_CC) -Itools -Idemo/psm/ao -I$(DEMO_T)/room $(filter %.c,$^) -lm -o $@
$(DEMO_T)/hero/hero_strip_data.h: demo/psm/hero/tools/bake_strip.py $(wildcard $(HERO_STRIP_ZIP))
	@mkdir -p $(DEMO_T)/hero
	$(PYTHON) -I demo/psm/hero/tools/bake_strip.py $(DEMO_T)/hero --zip $(HERO_STRIP_ZIP)
$(DEMO_T)/hero/hero_hens.h: demo/psm/hero/tools/hero_hens.py $(PSM_TOWN_H)
	@mkdir -p $(DEMO_T)/hero
	$(PYTHON) -I demo/psm/hero/tools/hero_hens.py $(PSM_TOWN_H) $(DEMO_T)/hero
$(DEMO_T)/hero_strip_test: demo/psm/hero/test/hero_strip_test.c demo/psm/hero/hero_strip.h demo/psm/hero/hero_view.h demo/psm/hero/hero_model.h $(DEMO_T)/hero/hero_strip_data.h $(DEMO_T)/hero/hero_hens.h
	@mkdir -p $(DEMO_T)
	$(DEMO_CC) -Idemo/psm/hero -I$(DEMO_T)/hero $(filter %.c,$^) -lm -o $@
$(BUILD)/bolt_test: test/bolt_test.c
$(BUILD)/motes_test: test/motes_test.c
$(BUILD)/fxbase_test: test/fxbase_test.c test/fx_harness.h
$(BUILD)/emit_test: test/emit_test.c test/fx_harness.h
$(BUILD)/splash_test: test/splash_test.c test/fx_harness.h
$(BUILD)/puddle_test: test/puddle_test.c test/fx_harness.h include/sh4der_fxcam.h
$(BUILD)/fxcam_test: test/fxcam_test.c test/fx_harness.h include/sh4der_fxcam.h include/sh4der_campath.h include/sh4der_chase.h
$(BUILD)/deform_test: test/deform_test.c
$(BUILD)/mist_test: test/mist_test.c
$(BUILD)/rise_test: test/rise_test.c
$(BUILD)/fur_test: test/fur_test.c include/sh4der_fur.h
$(BUILD)/boxfur_test: test/boxfur_test.c include/sh4der_boxfur.h include/sh4der_critter.h include/sh4der_fur.h
$(BUILD)/chase_test: test/chase_test.c include/sh4der_chase.h
$(BUILD)/boxfig_test: test/boxfig_test.c include/sh4der_boxfig.h
$(BUILD)/xray_test: test/xray_test.c include/sh4der_xray.h
$(BUILD)/bakeview_test: test/bakeview_test.c include/sh4der_bakeview.h include/sh4der_normalmap.h
$(BUILD)/bumplit_test: test/bumplit_test.c include/sh4der_bumplit.h
$(BUILD)/cells_test: test/cells_test.c include/sh4der_cells.h include/sh4der_sqsend.h include/sh4der_xray.h
$(BUILD)/blobs_test: test/blobs_test.c include/sh4der_blobs.h include/sh4der_sqsend.h
$(BUILD)/ripple_test: test/ripple_test.c include/sh4der_ripple.h include/sh4der_bumplit.h include/sh4der_normalmap.h include/sh4der_sqsend.h
$(BUILD)/negative_test: test/negative_test.c include/sh4der_negative.h include/sh4der_sqsend.h
$(BUILD)/fogcurve_test: test/fogcurve_test.c include/sh4der_fogcurve.h
$(BUILD)/clampblend_test: test/clampblend_test.c include/sh4der_clampblend.h include/sh4der_negative.h include/sh4der_sqsend.h
$(BUILD)/mipmask_test: test/mipmask_test.c include/sh4der_mipmask.h include/sh4der_sqsend.h
$(BUILD)/mipzone_test: test/mipzone_test.c include/sh4der_mipzone.h include/sh4der_mipmask.h include/sh4der_sqsend.h
$(BUILD)/modbox_test: test/modbox_test.c include/sh4der_modbox.h include/sh4der_guard.h include/sh4der_core.h
$(BUILD)/quaddiv_test: test/quaddiv_test.c include/sh4der_quaddiv.h include/sh4der_sqsend.h include/sh4der_guard.h
$(BUILD)/passcol_test: test/passcol_test.c include/sh4der_passcol.h include/sh4der_sqsend.h
$(BUILD)/skate_test: test/skate_test.c include/sh4der_skate.h
$(BUILD)/shake_test: test/shake_test.c include/sh4der_shake.h
$(BUILD)/impact_test: test/impact_test.c include/sh4der_impact.h include/sh4der_impact_rocket.h include/sh4der_shake.h include/sh4der_spark.h include/sh4der_motes.h
$(BUILD)/film_test: test/film_test.c
$(BUILD)/timebase_test: test/timebase_test.c
$(BUILD)/vhs_test: test/vhs_test.c include/sh4der_vhs.h include/sh4der_timebase.h include/sh4der_film.h
$(BUILD)/hexheat_test: test/hexheat_test.c
$(BUILD)/cloudvolume_test: test/cloudvolume_test.c
$(BUILD)/matchlight_scene_test: test/matchlight_scene_test.c
$(BUILD)/blade: example/blade.c
$(BUILD)/shade_test: test/shade_test.c
$(BUILD)/foot_test: test/foot_test.c

# The soft character shadows' examples (run by make test) and their bench (bench/bench.c: the every-column, list and packed loops timed on
# the Dreamcast). make bench SH4ZAM=<checkout>.
$(BUILD)/example: example/example.c
$(BUILD)/quickstart: example/quickstart.c
$(BUILD)/feet: example/feet.c
$(BUILD)/sqsend: example/sqsend.c include/sh4der_sqsend.h $(KOSMATHS)/include/ksma_sqsend.h
	@$(PYTHON) tools/check_sh4zam.py $(SH4ZAM)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -std=gnu11 -Wall -Wextra -Iinclude -I$(SH4ZAM)/include $(DCE_INC) $< $(SH4ZAM)/source/sw/shz_xmtrx_sw.c -lm -o $@

.PHONY: bench
bench: $(BUILD)/bench.elf
$(BUILD)/bench.elf: bench/bench.c $(BUILD)/libsh4der_core.a
	@test -n "$(SH4ZAM)" || { echo "set SH4ZAM to your SH4ZAM checkout"; exit 1; }
	@mkdir -p $(BUILD)
	$(DC_CC) $(DC_FLAGS) $(DCE_INC) bench/bench.c $(BUILD)/libsh4der_core.a $(SH4ZAM_LIB) -o $@

# One host path: test-shz is a name for make test.
test-shz: test

dc: $(BUILD)/libsh4der_core.a dc-check

# Inline routines that no Dreamcast program calls, compiled by kos-cc at every level, with and without -ffast-math
# (test/dc_inline_check.c); nothing is linked.
DC_CHECK_FLAGS = -Wall -Wextra -Iinclude -I$(SH4ZAM)/include $(DCE_INC) -mfsrra -mfsca -fno-math-errno
.PHONY: dc-check
dc-check: $(BUILD)/dc_inline_check.stamp
$(BUILD)/dc_inline_check.stamp: test/dc_inline_check.c $(HDR) include/sh4der_impact.h include/sh4der_shake.h third_party/kosmaths/include/ksma_exp.h
	@mkdir -p $(BUILD)
	@for o in -O1 -O2 -O3 -Os; do for f in -fno-fast-math -ffast-math; do 	  echo "dc-check $$o $$f"; $(DC_CC) $$o $$f $(DC_CHECK_FLAGS) -c test/dc_inline_check.c -o $(BUILD)/dc_inline_check.o || exit 1; 	done; done
	@touch $@

$(BUILD)/libsh4der_core.a: $(SRC) $(HDR)
	@$(PYTHON) tools/check_sh4zam.py $(SH4ZAM)
	@mkdir -p $(BUILD)
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_core.c -o $(BUILD)/sh4der_core.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_blade.c -o $(BUILD)/sh4der_blade.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_holo.c -o $(BUILD)/sh4der_holo.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_bloom.c -o $(BUILD)/sh4der_bloom.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_glow.c -o $(BUILD)/sh4der_glow.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_frame.c -o $(BUILD)/sh4der_frame.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_warp.c -o $(BUILD)/sh4der_warp.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_trail.c -o $(BUILD)/sh4der_trail.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_lens.c -o $(BUILD)/sh4der_lens.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_focus.c -o $(BUILD)/sh4der_focus.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_visor.c -o $(BUILD)/sh4der_visor.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_torch.c -o $(BUILD)/sh4der_torch.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_ca.c -o $(BUILD)/sh4der_ca.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_shafts.c -o $(BUILD)/sh4der_shafts.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_pl4nar.c -o $(BUILD)/sh4der_pl4nar.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_spark.c -o $(BUILD)/sh4der_spark.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_bolt.c -o $(BUILD)/sh4der_bolt.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_motes.c -o $(BUILD)/sh4der_motes.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_pvrx.c -o $(BUILD)/sh4der_pvrx.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_dmaq.c -o $(BUILD)/sh4der_dmaq.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_psm_a.c -o $(BUILD)/sh4der_psm_a.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_impact.c -o $(BUILD)/sh4der_impact.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_emit.c -o $(BUILD)/sh4der_emit.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_depthfade.c -o $(BUILD)/sh4der_depthfade.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_splash.c -o $(BUILD)/sh4der_splash.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_puddle.c -o $(BUILD)/sh4der_puddle.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4dow_dc.c -o $(BUILD)/sh4dow_dc.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4dow_foot.c -o $(BUILD)/sh4dow_foot.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_hiscore.c -o $(BUILD)/sh4der_hiscore.o
	$(DC_CC) $(DC_FLAGS) -c src/sh4der_rumble.c -o $(BUILD)/sh4der_rumble.o
	$(DC_AR) rcs $@ $(BUILD)/sh4dow_dc.o $(BUILD)/sh4dow_foot.o $(BUILD)/sh4der_ca.o $(BUILD)/sh4der_shafts.o $(BUILD)/sh4der_frame.o $(BUILD)/sh4der_core.o $(BUILD)/sh4der_blade.o $(BUILD)/sh4der_holo.o $(BUILD)/sh4der_bloom.o $(BUILD)/sh4der_glow.o $(BUILD)/sh4der_warp.o $(BUILD)/sh4der_trail.o $(BUILD)/sh4der_lens.o $(BUILD)/sh4der_focus.o $(BUILD)/sh4der_visor.o $(BUILD)/sh4der_torch.o $(BUILD)/sh4der_spark.o $(BUILD)/sh4der_pl4nar.o $(BUILD)/sh4der_pvrx.o $(BUILD)/sh4der_dmaq.o $(BUILD)/sh4der_psm_a.o $(BUILD)/sh4der_impact.o $(BUILD)/sh4der_bolt.o $(BUILD)/sh4der_motes.o $(BUILD)/sh4der_emit.o $(BUILD)/sh4der_splash.o $(BUILD)/sh4der_puddle.o $(BUILD)/sh4der_hiscore.o $(BUILD)/sh4der_rumble.o $(BUILD)/sh4der_depthfade.o

# Every disc image a build writes goes to CDI_DIR (out/cdi at the top of the repository; git ignores it).
CDI_DIR ?= out/cdi

# The hardware probe disc (demo/probe/): one PowerVR2 mode a screen (modifier volumes, two-volume polygons, fog table mode 2,
# the bump texture format, the colour clamp registers), each with a read-back verdict. For a real console. See demo/probe/README.md.
# PROBE_CDI names the image; an existing image is never replaced (a new build takes a new number).
.PHONY: probe
PROBE_CDI ?= $(CDI_DIR)/sh4der-probe-b3.cdi
probe: $(PROBE_CDI)
$(BUILD)/probe/sh4der-probe.elf: demo/probe/probe.c include/sh4der_guard.h include/sh4der_tilecut.h include/sh4der_core.h
	@mkdir -p $(BUILD)/probe
	$(DC_CC) $(DC_FLAGS) -Werror demo/probe/probe.c -o $@
$(PROBE_CDI): $(BUILD)/probe/sh4der-probe.elf
	@test ! -e "$@" || { echo "refuse existing image: $@"; exit 1; }
	@mkdir -p $(dir $@)
	$(MKDCDISC) -e $< -o $@ -N -n SH4DER-PROBE

# The short film (demo/matchlight/): a 120 second snowy night street in twelve shots and 32 seconds of end credits, built
# from the snow depth grid, the fog bank, the rising lights, the spark pools and the motes. See demo/matchlight/README.md.
# Needs SH4ZAM=<checkout>, as every Dreamcast target does.
# MATCHLIGHT_CDI names the image; an existing image is never replaced (a new build takes a new number).
.PHONY: matchlight
MATCHLIGHT_CDI ?= $(CDI_DIR)/sh4der-matchlight.cdi
# The sound files (demo/matchlight/tools/audio.py writes them here); the image is made without sound when the folder is not there.
MATCHLIGHT_DISC ?= $(BUILD)/matchlight/disc
matchlight: $(MATCHLIGHT_CDI)
# Two builds of one source: sh4der-matchlight.elf goes on the disc and reads its files from the
# disc only; sh4der-matchlight-pc.elf runs over dcload-ip and reads a file the disc does not have
# from $(MATCHLIGHT_DISC) on the PC.
# The film links the library archive, so a new library file needs no change here.
MATCHLIGHT_SRC = demo/matchlight/matchlight.c tools/netload/sh4der_assetopen.c
MATCHLIGHT_DEPS = $(MATCHLIGHT_SRC) demo/matchlight/matchlight_scene.h $(HDR) $(BUILD)/libsh4der_core.a
$(BUILD)/matchlight/sh4der-matchlight.elf: $(MATCHLIGHT_DEPS)
	@test -n "$(SH4ZAM)" || { echo "set SH4ZAM to your SH4ZAM checkout"; exit 1; }
	@mkdir -p $(BUILD)/matchlight
	$(DC_CC) $(DC_FLAGS) -Werror -DSH4DER_ASSET_DISC_ONLY -Itools/netload $(MATCHLIGHT_SRC) \
		$(BUILD)/libsh4der_core.a $(SH4ZAM_LIB) -o $@
$(BUILD)/matchlight/sh4der-matchlight-pc.elf: $(MATCHLIGHT_DEPS)
	@test -n "$(SH4ZAM)" || { echo "set SH4ZAM to your SH4ZAM checkout"; exit 1; }
	@mkdir -p $(BUILD)/matchlight
	$(DC_CC) $(DC_FLAGS) -Werror -Itools/netload $(MATCHLIGHT_SRC) \
		$(BUILD)/libsh4der_core.a $(SH4ZAM_LIB) -o $@
$(MATCHLIGHT_CDI): $(BUILD)/matchlight/sh4der-matchlight.elf
	@test ! -e "$@" || { echo "refuse existing image: $@"; exit 1; }
	@mkdir -p $(dir $@)
	$(MKDCDISC) -e $< -o $@ -N -n MATCHLIGHT $(if $(wildcard $(MATCHLIGHT_DISC)),-D $(MATCHLIGHT_DISC))

# The demo disc (demo/): one program that shows the effects, as a .cdi image for a Dreamcast, a GDEMU or an emulator.
# PYTHON turns the models into a C header; MKDCDISC writes the image (https://gitlab.com/simulant/mkdcdisc).
# SH4ZAM_LIB is linked when the checkout has been built (build/libsh4zam.a); SH4ZAM is mostly inline.
PYTHON     ?= python3
MKDCDISC   ?= mkdcdisc
SH4ZAM_LIB ?= $(wildcard $(SH4ZAM)/build/libsh4zam.a)
DEMO_DIR    = $(BUILD)/demo
DEMO_MODELS = demo/models/dude.obj demo/models/wagon.obj demo/models/jet.obj demo/models/crate.obj demo/models/lamp.obj
DEMO_SH4DOW = src/sh4dow_dc.c src/sh4dow_foot.c

demo: $(CDI_DIR)/sh4der-demo.cdi

$(DEMO_DIR)/models.h: $(DEMO_MODELS) demo/tools/obj2c.py
	@mkdir -p $(DEMO_DIR)
	$(PYTHON) demo/tools/obj2c.py $@ $(DEMO_MODELS)

$(DEMO_DIR)/sh4der-demo.elf: demo/main.c $(DEMO_DIR)/models.h $(BUILD)/libsh4der_core.a $(DEMO_SH4DOW)
	$(DC_CC) $(DC_FLAGS) -I$(DEMO_DIR) demo/main.c $(DEMO_SH4DOW) $(BUILD)/libsh4der_core.a $(SH4ZAM_LIB) -o $@

# The trace build: the demo prints a line after each start-up step and quits by itself after
# DEMO_TRACE_QUIT_S seconds, so a console run needs no button. The plain demo is unchanged.
DEMO_TRACE_QUIT_S ?= 20
$(DEMO_DIR)/sh4der-demo-trace.elf: demo/main.c $(DEMO_DIR)/models.h $(BUILD)/libsh4der_core.a $(DEMO_SH4DOW)
	$(DC_CC) $(DC_FLAGS) -DDEMO_BOOT_TRACE -DDEMO_QUIT_S=$(DEMO_TRACE_QUIT_S) \
		-I$(DEMO_DIR) demo/main.c $(DEMO_SH4DOW) $(BUILD)/libsh4der_core.a $(SH4ZAM_LIB) -o $@

$(CDI_DIR)/sh4der-demo.cdi: $(DEMO_DIR)/sh4der-demo.elf
	@mkdir -p $(dir $@)
	rm -f $@ && $(MKDCDISC) -e $< -o $@ -N -n SH4DER-PVR-DEMO

# The flag: `make dc DEMO=1` builds the demo disc after the library.
ifeq ($(DEMO),1)
dc: demo
endif

# The network test kit a console test links: screenshots and lines to the PC (tools/netload/).
NETKIT = tools/netload/sh4der_netload.c

test-dc: $(addprefix $(BUILD)/,$(addsuffix .elf,$(TESTS))) $(BUILD)/upload_dc_test.elf

$(BUILD)/psm_town_test.elf: test/psm_town_test.c $(PSM_TOWN_DEPS) $(BUILD)/libsh4der_core.a
	$(DC_CC) $(DC_FLAGS) $(DCE_INC) -DSH4DER_TEST_TOL=0.0005f -DSH4DOW_TEST_TOL=0.0005f $(PSM_TOWN_INC) $< $(BUILD)/libsh4der_core.a -o $@
# The texture load test (test/txr_upload_dc_test.c) copies each loaded texture back and prints its checksum.
$(BUILD)/txr_upload_dc_test.elf: test/txr_upload_dc_test.c $(BUILD)/libsh4der_core.a
	$(DC_CC) $(DC_FLAGS) $(DCE_INC) test/txr_upload_dc_test.c $(BUILD)/libsh4der_core.a $(SH4ZAM_LIB) -o $@

$(BUILD)/%.elf: test/%.c $(BUILD)/libsh4der_core.a
	$(DC_CC) $(DC_FLAGS) $(DCE_INC) -DSH4DER_TEST_TOL=0.0005f -DSH4DOW_TEST_TOL=0.0005f $< $(BUILD)/libsh4der_core.a -o $@

# The upload test (test/upload_dc_test.c) runs the glow, shafts and focus uploads for a fixed
# number of frames, saves each scene's screenshot as a file through dcload, and returns from main.
# It links the screenshot code.
$(BUILD)/upload_dc_test.elf: test/upload_dc_test.c $(NETKIT) $(BUILD)/libsh4der_core.a
	$(DC_CC) $(DC_FLAGS) $(DCE_INC) -Itools/netload test/upload_dc_test.c $(NETKIT) $(BUILD)/libsh4der_core.a $(SH4ZAM_LIB) -o $@

# The near-plane clip test (test/near_clip_dc_test.c) runs KOSMOS Maths' near-clip worked
# answers and a budget sweep on the console, draws a ground grid that crosses the near plane,
# saves a screenshot of each scene through dcload, and returns from main. The worked answers'
# folder is searched last (-idirafter): it holds the interpreter's stand-ins for KallistiOS
# headers, which must not hide the real ones.
$(BUILD)/near_clip_dc_test.elf: test/near_clip_dc_test.c $(NETKIT) $(BUILD)/libsh4der_core.a
	$(DC_CC) $(DC_FLAGS) $(DCE_INC) -Itools/netload -idirafter $(KOSMATHS)/tests/sh4 		test/near_clip_dc_test.c $(NETKIT) $(BUILD)/libsh4der_core.a $(SH4ZAM_LIB) -o $@

# OPB_DIAG=1 builds the object-buffer overflow report (test/opb_diag.h) into the queued glow
# test and the regression test. Make does not notice a change of OPB_DIAG: when switching it,
# also give -W with the test's source file.
OPB_DIAG ?=
OPB_DIAG_DEF = $(if $(OPB_DIAG),-DOPB_DIAG)

# The queued glow test (test/glow_queue_dc_test.c) queues one new map a frame on the transfer
# queue, prints a line for each frame, saves the first frames as screenshots, and returns from main.
$(BUILD)/glow_queue_dc_test.elf: test/glow_queue_dc_test.c test/opb_diag.c test/opb_diag.h \
		$(NETKIT) $(BUILD)/libsh4der_core.a
	$(DC_CC) $(DC_FLAGS) $(DCE_INC) $(OPB_DIAG_DEF) -Itools/netload test/glow_queue_dc_test.c \
		test/opb_diag.c $(NETKIT) $(BUILD)/libsh4der_core.a $(SH4ZAM_LIB) -o $@

# The regression test (test/regress_dc_test.c) draws each effect for a fixed number of frames,
# saves one screenshot per scene through dcload, prints one line per scene, and returns from main.
# It is built with the render-to-texture begin of the wait guard (SH4DER_PVRX_HAVE_RTT), so
# sh4der_pvrx.c is compiled here with that flag and linked in place of the archive's copy.
# REGRESS_FLAGS adds more flags to the test's own compile only (for example -Werror); the shared
# screenshot code is not built with them. The test is built without interprocedural constant
# propagation (-fno-ipa-cp): with it, GCC stops with an internal error in the reload pass on
# sh4der_bolt.h (bolt_init).
REGRESS_FLAGS ?=
$(BUILD)/regress_dc_test.o: test/regress_dc_test.c test/opb_diag.h
	$(DC_CC) $(DC_FLAGS) $(DCE_INC) -fno-ipa-cp $(REGRESS_FLAGS) $(OPB_DIAG_DEF) \
		-DSH4DER_PVRX_HAVE_RTT -Itools/netload -c test/regress_dc_test.c -o $@
$(BUILD)/regress_dc_test.elf: $(BUILD)/regress_dc_test.o test/opb_diag.c $(NETKIT) \
		src/sh4der_pvrx.c $(BUILD)/libsh4der_core.a
	$(DC_CC) $(DC_FLAGS) $(DCE_INC) $(OPB_DIAG_DEF) -DSH4DER_PVRX_HAVE_RTT -Itools/netload \
		$(BUILD)/regress_dc_test.o test/opb_diag.c $(NETKIT) src/sh4der_pvrx.c \
		$(BUILD)/libsh4der_core.a $(SH4ZAM_LIB) -o $@

clean:
	rm -rf $(BUILD)

# Separate sunset scene; original effects gallery remains `make demo`.
.PHONY: ocean ocean-preview test-water
OCEAN_CDI ?= $(CDI_DIR)/sh4der-ocean-b9.cdi
OCEAN_HEADERS = demo/ocean_scene.h include/sh4der_water.h include/sh4der_sss.h include/sh4dow_heightfield.h
ocean: $(OCEAN_CDI)
$(BUILD)/ocean/sh4der-ocean.elf: demo/ocean.c $(OCEAN_HEADERS) $(BUILD)/libsh4der_core.a
	@test -n "$(KOSMATHS)" || { echo "set KOSMATHS to your KOSMOS Maths checkout"; exit 1; }
	@mkdir -p $(BUILD)/ocean
	$(DC_CC) $(DC_FLAGS) $(DCE_INC) demo/ocean.c $(BUILD)/libsh4der_core.a $(SH4ZAM_LIB) -o $@
$(OCEAN_CDI): $(BUILD)/ocean/sh4der-ocean.elf
	@test ! -e "$@" || { echo "refuse existing image: $@"; exit 1; }
	@mkdir -p $(dir $@)
	$(MKDCDISC) -e $< -o $@ -N -n SH4DER-OCEAN
$(BUILD)/ocean-preview: demo/ocean.c $(OCEAN_HEADERS)
	@mkdir -p $(BUILD)
	$(HOST_CC) $< $(HOST_SW) -lm -o $@
ocean-preview: $(BUILD)/ocean-preview
test-water: $(BUILD)/water_test
	$(BUILD)/water_test

$(BUILD)/water_test $(BUILD)/water_test.elf $(BUILD)/pl4nar_test $(BUILD)/pl4nar_test.elf: include/sh4der_water.h include/sh4der_sss.h include/sh4dow_heightfield.h

$(BUILD)/ocean_scene_test: test/ocean_scene_test.c $(OCEAN_HEADERS)
$(BUILD)/ocean_scene_test.elf: $(OCEAN_HEADERS)

# Torch walk: a first-person walk over a dark floor with the torch, to see the normal map (highlight power 2: add passes of grey maps made from the normals, then the picture
# twice) lit by it (demo/torchwalk_ab.c, include/sh4der_normalmap.h). The R trigger fires.
# TORCHWALK_STAGE names a folder whose files go on the disc (the demo reads TWTEX.BIN from it if it is there); without it the demo makes its own textures.
# sh4der-torchwalk-ab.elf goes on the disc and reads the disc only; sh4der-torchwalk-ab-pc.elf
# runs over dcload-ip and reads TWTEX.BIN from build/torchwalk_ab/disc on the PC when it is there.
.PHONY: torchwalk-ab
TORCHWALK_AB_CDI ?= $(CDI_DIR)/sh4der-torchwalk-ab.cdi
TORCHWALK_STAGE ?= $(wildcard $(BUILD)/torchwalk_ab/disc)
torchwalk-ab: $(TORCHWALK_AB_CDI)
TORCHWALK_SRC = demo/torchwalk_ab.c tools/netload/sh4der_assetopen.c
TORCHWALK_DEPS = $(TORCHWALK_SRC) include/sh4der_normalmap.h $(BUILD)/libsh4der_core.a
TORCHWALK_LINK = $(TORCHWALK_SRC) $(BUILD)/libsh4der_core.a $(SH4ZAM_LIB) -o $@
$(BUILD)/torchwalk_ab/sh4der-torchwalk-ab.elf: $(TORCHWALK_DEPS)
	@mkdir -p $(BUILD)/torchwalk_ab
	$(DC_CC) $(DC_FLAGS) $(DCE_INC) -DSH4DER_ASSET_DISC_ONLY -Itools/netload $(TORCHWALK_LINK)
$(BUILD)/torchwalk_ab/sh4der-torchwalk-ab-pc.elf: $(TORCHWALK_DEPS)
	@mkdir -p $(BUILD)/torchwalk_ab
	$(DC_CC) $(DC_FLAGS) $(DCE_INC) -Itools/netload $(TORCHWALK_LINK)
$(TORCHWALK_AB_CDI): $(BUILD)/torchwalk_ab/sh4der-torchwalk-ab.elf
	@test ! -e "$@" || { echo "refuse existing image: $@"; exit 1; }
	@mkdir -p $(dir $@)
	$(MKDCDISC) -e $< $(if $(TORCHWALK_STAGE),-D "$(TORCHWALK_STAGE)") -o $@ -N -n SH4DER-TORCHWALK-AB

# Perspective shadow maps on the Dreamcast, two routes side by side (demo/psm/psm_dc.c): route A, the PVR draws the map into
# a render target (needs a KallistiOS with pvr_scene_begin_rtt); route B, the SH-4 draws a depth map in RAM. The scene and the
# frame logic are demo/psm/psm_scene.h (host test: build/psm_scene_test, in make test). The cow is Spot (CC0) when
# demo/psm/tools/fetch.py has fetched it, cut to PSM_COW_TRIS triangles into the build folder; a stand-in of boxes when not.
# The image boots into the town square (demo/psm/psm_town.h, the SCENE row), whose mesh is the bake rule above.
# An existing image is never replaced: a new build takes a new PSM_DC_CDI name.
.PHONY: psm-dc
PSM_DC_CDI   ?= $(CDI_DIR)/sh4der-psm-ab-b1.cdi
PSM_COW_TRIS ?= 400
PSM_COW_OBJ   = demo/psm/assets/_dl/spot.obj
PSM_COW_H     = $(BUILD)/psm_dc/psm_cow.h
PSM_COW_FLAGS = $(if $(wildcard $(PSM_COW_OBJ)),-DPSM_HAVE_COW -I$(BUILD)/psm_dc)
psm-dc: $(PSM_DC_CDI)
$(PSM_COW_H): $(PSM_COW_OBJ) demo/psm/tools/bake_cow.py
	@mkdir -p $(BUILD)/psm_dc
	$(PYTHON) -I demo/psm/tools/bake_cow.py $(PSM_COW_OBJ) $@ --tris $(PSM_COW_TRIS)
$(BUILD)/psm_dc/sh4der-psm-ab.elf: demo/psm/psm_dc.c demo/psm/psm_mapsrc.h include/sh4der_fault.h $(PSM_TOWN_DEPS) include/sh4der_psm.h $(BUILD)/libsh4der_core.a $(if $(wildcard $(PSM_COW_OBJ)),$(PSM_COW_H))
	@mkdir -p $(BUILD)/psm_dc
	$(DC_CC) $(DC_FLAGS) $(DCE_INC) -Idemo/psm $(PSM_COW_FLAGS) $(PSM_TOWN_INC) $(PSM_SQUARE_FLAGS) $(PSM_DC_EXTRA) demo/psm/psm_dc.c $(BUILD)/libsh4der_core.a $(SH4ZAM_LIB) -o $@
$(PSM_DC_CDI): $(BUILD)/psm_dc/sh4der-psm-ab.elf
	@test ! -e "$@" || { echo "refuse existing image: $@"; exit 1; }
	@mkdir -p $(dir $@)
	$(MKDCDISC) -e $< -o $@ -N -n SH4DER-PSM-AB

# Cloud fly-through (include/sh4der_cloudvolume.h): the host preview of demo/cloudvolume.c. It marches the clouds into the small
# buffer and does on the host what the PVR will do (palette, filtered quad, sky, sea), writing a 640 x 480 PPM:
#   build/cloudvolume-preview out.ppm t=12 res=128x96 steps=16 ...   (the keys are in the file's first comment)
.PHONY: cloudvolume-preview
$(BUILD)/cloudvolume-preview: demo/cloudvolume.c include/sh4der_cloudvolume.h include/sh4der_core.h
	@mkdir -p $(BUILD)
	$(HOST_CC) $< $(HOST_SW) -lm -o $@
cloudvolume-preview: $(BUILD)/cloudvolume-preview

# The Dreamcast program of the same file: the clouds, a PVR sky and the ocean demo's water under them, with rows of settings.
# CLOUDVOLUME_CDI names the image; an existing image is never replaced (a new build takes a new number).
.PHONY: cloudvolume
CLOUDVOLUME_CDI ?= $(CDI_DIR)/sh4der-cloudvolume-b1.cdi
cloudvolume: $(CLOUDVOLUME_CDI)
$(BUILD)/cloudvolume/sh4der-cloudvolume.elf: demo/cloudvolume.c include/sh4der_cloudvolume.h $(OCEAN_HEADERS) $(BUILD)/libsh4der_core.a
	@test -n "$(KOSMATHS)" || { echo "set KOSMATHS to your KOSMOS Maths checkout"; exit 1; }
	@mkdir -p $(BUILD)/cloudvolume
	$(DC_CC) $(DC_FLAGS) $(DCE_INC) demo/cloudvolume.c $(BUILD)/libsh4der_core.a $(SH4ZAM_LIB) -o $@
$(CLOUDVOLUME_CDI): $(BUILD)/cloudvolume/sh4der-cloudvolume.elf
	@test ! -e "$@" || { echo "refuse existing image: $@"; exit 1; }
	@mkdir -p $(dir $@)
	$(MKDCDISC) -e $< -o $@ -N -n SH4DER-CLOUDS
