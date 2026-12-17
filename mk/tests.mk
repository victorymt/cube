# Each test keeps its focused source closure, but the build metadata lives in
# one declarative manifest consumed by the shared Makefile recipe.

TEST_TARGETS :=
TEST_BINARY_NAMES :=

comma := ,
GC_SECTIONS_LDFLAG := -Wl$(comma)--gc-sections
# A test that stubs some raylib functions while still linking the library needs
# the program's definitions to win, which is what a shared raylib gave it for
# free. With a static archive both definitions are present, so ask the linker
# the same question explicitly.
ALLOW_DUP_LDFLAG := -Wl$(comma)--allow-multiple-definition

define define_test
$1 := $$(TEST_BUILD_DIR)/$2
TEST_TARGETS += $$($1)
TEST_BINARY_NAMES += $2
TEST_SOURCES_$2 := $(sort $3)
TEST_CPPFLAGS_$2 := $4
TEST_CFLAGS_$2 := $5
TEST_LDFLAGS_$2 := $6
TEST_LDLIBS_$2 := $7
TEST_RAYLIB_CFLAGS_$2 := $8
TEST_RAYLIB_LIBS_$2 := $9
endef

define define_benchmark
$1 := $$(TEST_BUILD_DIR)/$2
TEST_BINARY_NAMES += $2
TEST_SOURCES_$2 := $(sort $3)
TEST_CPPFLAGS_$2 := $4
TEST_CFLAGS_$2 := $5
TEST_LDFLAGS_$2 := $6
TEST_LDLIBS_$2 := $7
TEST_RAYLIB_CFLAGS_$2 := $8
TEST_RAYLIB_LIBS_$2 := $9
endef

$(eval $(call define_test,TEST_TARGET,test_world_environment,src/world/world_environment.c src/world/surface_topology.c $(WORLD_SURFACE_SNAPSHOT_SRC),,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,WORLD_SURFACE_SNAPSHOT_TEST_TARGET,test_world_surface_snapshot,$(WORLD_SURFACE_SNAPSHOT_SRC),,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,WORLD_ECOLOGY_HOOKS_TEST_TARGET,test_world_ecology_hooks,src/world/ecology_hooks.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,PLANET_SURFACE_TEST_TARGET,test_planet_surface,src/core/simulation_time.c $(PLANET_SURFACE_SRC) src/space/planet_profile.c src/space/planet_climate.c src/space/space_illumination.c src/space/space_units.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,PLANET_MATERIAL_TEST_TARGET,test_planet_material,src/space/planet_material.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,PLANET_CLIMATE_TEST_TARGET,test_planet_climate,src/space/planet_climate.c,,,, -lm,,))
$(eval $(call define_test,RADIATION_BALANCE_TEST_TARGET,test_radiation_balance,src/world/radiation_balance.c,,,, -lm,,))
$(eval $(call define_test,RADIATION_RUNTIME_TEST_TARGET,test_radiation_runtime,src/world/radiation_runtime.c src/world/radiation_balance.c src/world/surface_contract.c src/world/surface_topology.c src/world/surface_topology_version.c src/world/world_surface_snapshot.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,PLANET_OBSERVATION_TEST_TARGET,test_planet_observation,src/space/planet_observation.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,SPACE_PHYSICS_TEST_TARGET,test_space_physics,src/space/space_physics.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,SPACE_BARYCENTER_TEST_TARGET,test_space_barycenter,src/space/space_barycenter.c src/space/space_orbit.c src/space/space_units.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,SPACE_ORBIT_TEST_TARGET,test_space_orbit,src/space/space_orbit.c src/space/space_coordinates.c src/space/space_units.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,SPACE_REMNANT_TEST_TARGET,test_space_remnant,src/space/space_remnant.c src/space/stellar.c src/space/space_units.c,,,, -lm,,))
$(eval $(call define_test,SPACE_ILLUMINATION_TEST_TARGET,test_space_illumination,src/space/space_illumination.c src/space/space_units.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,SPACE_SATELLITE_TEST_TARGET,test_space_satellite,src/space/space_satellite.c src/space/space_illumination.c src/space/space_units.c,,,, -lm,,))
$(eval $(call define_test,SPACE_UNITS_TEST_TARGET,test_space_units,src/space/space_units.c,,,, -lm,,))
$(eval $(call define_test,SPACE_COORDINATES_TEST_TARGET,test_space_coordinates,src/space/space_coordinates.c src/space/space_units.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,SURFACE_TOPOLOGY_TEST_TARGET,test_surface_topology,src/world/surface_topology.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,VOLCANO_TERRAIN_TEST_TARGET,test_volcano_terrain,src/world/volcano_terrain.c src/world/surface_topology.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,SURFACE_CUBE_TEST_TARGET,test_surface_cube,src/world/surface_cube.c src/world/surface_topology.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,SURFACE_POSE_TEST_TARGET,test_surface_pose,src/world/surface_pose.c src/world/world_location.c src/world/surface_cube.c src/world/surface_topology.c $(WORLD_SURFACE_SNAPSHOT_SRC),,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,CUBE_POSE_ROUNDTRIP_TEST_TARGET,test_cube_pose_roundtrip,src/world/surface_pose.c src/world/surface_cube.c src/world/surface_topology.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,MOVING_FRAME_TEST_TARGET,test_moving_frame,src/world/moving_frame.c $(TEST_SOURCES_test_cube_pose_roundtrip),,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,SUBVOXEL_TEST_TARGET,test_subvoxel,src/world/subvoxel.c src/world/subvoxel_shapes.c,,,, -lm,,))
SUBVOXEL_SCENE_SRC := $(TEST_SOURCES_test_subvoxel) src/world/subvoxel_scene.c
SUBVOXEL_QUERY_SRC := $(SUBVOXEL_SCENE_SRC) src/world/subvoxel_query.c src/world/surface_geometry.c
$(eval $(call define_test,SUBVOXEL_SCENE_TEST_TARGET,test_subvoxel_scene,$(SUBVOXEL_QUERY_SRC) src/world/surface_pose.c src/world/surface_cube.c src/world/surface_topology.c,,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,SURFACE_GEOMETRY_TEST_TARGET,test_surface_geometry,src/world/surface_geometry.c src/world/surface_pose.c src/world/world_location.c src/world/surface_cube.c src/world/surface_topology.c $(WORLD_SURFACE_SNAPSHOT_SRC),,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,SURFACE_COVERAGE_TEST_TARGET,test_surface_coverage,src/world/surface_coverage.c src/world/surface_pose.c src/world/surface_cube.c src/world/surface_topology.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,COVERAGE_EVIDENCE_TEST_TARGET,test_coverage_evidence,tests/coverage_evidence_fixture.c src/app/game_coverage_evidence.c src/world/surface_coverage.c src/world/surface_pose.c src/world/surface_cube.c src/world/surface_topology.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,TERRAIN_CUBE_TEST_TARGET,test_terrain_cube,$(TERRAIN_CUBE_SRC),,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm -pthread,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,FAR_CACHE_TEST_TARGET,test_far_cache,src/world/surface_far_cache.c,,,, -lm -pthread,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,CUBE_RAYCAST_TEST_TARGET,test_cube_raycast,src/world/home_tree_wood.c src/world/home_tree_query.c src/world/chunks_flora.c src/world/home_tree_shape.c src/world/subvoxel_query.c src/world/cube_raycast.c src/world/surface_geometry.c src/world/world_cube.c src/world/world_location.c src/world/surface_pose.c src/world/surface_cube.c src/world/surface_topology.c src/world/chunks_storage.c src/world/world_environment.c $(WORLD_SURFACE_SNAPSHOT_SRC) src/world/world.c $(SUBVOXEL_SCENE_SRC),-DCHUNKS_TESTING,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm -pthread,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,HOME_TREE_WOOD_TEST_TARGET,test_home_tree_wood,$(TEST_SOURCES_test_cube_raycast) src/world/flora_taxa.c,-DCHUNKS_TESTING,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm -pthread,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,CUBE_SWITCH_TEST_TARGET,test_cube_switch,src/world/cube_switch.c $(WORLD_SURFACE_SNAPSHOT_SRC) src/world/surface_topology.c,-DCUBE_SWITCH_TESTING,,,-lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,WORLD_BLOCK_LANDING_TEST_TARGET,test_world_block_landing,src/world/world_location.c src/world/surface_pose.c src/world/surface_cube.c src/world/surface_topology.c $(WORLD_SURFACE_SNAPSHOT_SRC),,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,WORLD_BLOCK_BOX_TEST_TARGET,test_world_block_box,src/world/world_location.c src/world/surface_pose.c src/world/surface_cube.c src/world/surface_topology.c $(WORLD_SURFACE_SNAPSHOT_SRC),,,, -lm,$(RAYLIB_CFLAGS),))
# The codec's edit-store helpers link the real store in test_cube_generation;
# this focused target covers only the pure address encoding.
# A tool rather than a unit test: it takes a path argument and is driven by
# tests/test_cube_save_reload.sh, so it is not part of the unit-test matrix.
$(eval $(call define_benchmark,CUBE_SAVE_RELOAD_TEST_TARGET,cube_save_reload_tool,src/world/cube_address_save.c src/world/world_cube.c src/world/world_location.c src/world/surface_pose.c src/world/surface_cube.c src/world/surface_topology.c src/world/surface_contract.c src/world/chunks_storage.c,-DCHUNKS_TESTING,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm -pthread,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,CUBE_ADDRESS_SAVE_TEST_TARGET,test_cube_address_save,src/world/cube_address_save.c src/world/world_location.c src/world/surface_pose.c src/world/surface_cube.c src/world/surface_topology.c $(WORLD_SURFACE_SNAPSHOT_SRC),,-DCUBE_ADDRESS_SAVE_NO_EDIT_STORE -ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,CUBE_STORAGE_TEST_TARGET,test_cube_storage,src/world/terrain_cube_chunk.c $(TEST_SOURCES_test_terrain_cube) src/world/flora_taxa.c src/world/home_tree_shape.c src/world/world.c $(SUBVOXEL_SCENE_SRC),,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm -pthread,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,CUBE_GENERATION_TEST_TARGET,test_cube_generation,src/world/surface_geometry.c src/presentation/surface_render_transform.c src/world/cube_address_save.c src/world/world_location.c src/world/chunks_cube.c src/world/terrain_cube_chunk.c $(TEST_SOURCES_test_terrain_cube) $(CHUNKS_FEATURE_SRC) $(BLOCK_ATLAS_FEATURE_SRC) src/world/world.c $(SUBVOXEL_SCENE_SRC),,-DCHUNKS_TESTING -ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm -pthread,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
MONUMENT_SHAPE_SRC := src/world/monument_shape.c src/world/monument_ring.c src/world/monument_crossing.c src/world/monument_query.c
MONUMENT_SHAPE_SRC += src/world/monument_salvage.c src/world/monument_citadel.c src/world/monument_orbit.c
MONUMENT_SRC := src/world/monument_atlas.c src/world/monument_traffic.c $(MONUMENT_SHAPE_SRC)
$(eval $(call define_test,MONUMENT_TEST_TARGET,test_monument,$(MONUMENT_SRC) $(TEST_SOURCES_test_terrain_cube),,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm -pthread,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,SURFACE_CONTRACT_TEST_TARGET,test_surface_contract,$(MONUMENT_SRC) src/world/surface_far.c src/world/surface_far_cache.c src/world/surface_lod.c src/world/surface_lod_mesh.c tests/surface_contract_fixture.c src/world/surface_contract_factory.c src/world/surface_legacy_contract.c src/world/surface_cube_contract.c src/world/terrain_cube_chunk.c src/world/world_environment.c src/world/hydrology_model.c src/world/hydrology_runtime.c src/world/radiation_balance.c src/world/radiation_runtime.c $(TEST_SOURCES_test_terrain_cube) $(CHUNKS_FEATURE_SRC) $(BLOCK_ATLAS_FEATURE_SRC) src/world/world.c $(SUBVOXEL_SCENE_SRC),,-DCHUNKS_TESTING -ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm -pthread,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,FLUID_CUBE_TEST_TARGET,test_fluid_cube,$(TEST_SOURCES_test_surface_contract) src/world/fluid.c,,-DCHUNKS_TESTING -DVOXELCRAFT_FLUID_TESTING -ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm -pthread,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,SURFACE_SAVE_TEST_TARGET,test_surface_save,src/world/surface_save.c src/world/surface_topology.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,GAME_SAVE_SPHERICAL_TEST_TARGET,test_game_save_spherical,$(SUBVOXEL_SCENE_SRC) src/app/game_save.c src/world/cube_address_save.c src/world/world_frame.c src/world/world_location.c src/world/surface_pose.c src/world/surface_cube.c src/world/world_cube.c src/gameplay/inventory.c src/world/ash_runtime.c src/world/lava_model.c src/world/lava_runtime.c src/world/volcano_model.c src/world/volcano_runtime.c src/world/surface_save.c src/world/surface_topology.c src/world/surface_contract.c src/world/hydrology_runtime.c src/world/hydrology_model.c,-DGAME_SAVE_TESTING -ffunction-sections -fdata-sections,,$(GC_SECTIONS_LDFLAG),-lm,$(RAYLIB_CFLAGS),))

$(eval $(call define_test,DIMENSION_EDITS_TEST_TARGET,test_dimension_edits,src/space/space_chunks.c src/world/nether.c,,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm -pthread,$(RAYLIB_CFLAGS),))

SPACE_PROPERTIES_SOURCES := \
	$(SPACE_FEATURE_SRC) \
	src/space/solar_catalog.c \
	src/space/space_query_cache.c \
	src/space/planet_profile.c \
	src/space/space_system_physics.c \
	src/space/space_system.c \
	src/space/space_barycenter.c \
	src/space/space_orbit.c \
	src/space/space_remnant.c \
	src/space/space_illumination.c \
	src/space/planet_climate.c \
	$(PLANET_SURFACE_SRC) \
	src/space/space_physics.c \
	src/space/space_satellite.c \
	src/space/space_units.c \
	src/space/stellar.c \
	$(TERRAIN_FEATURE_SRC) \
	$(BLOCK_ATLAS_FEATURE_SRC) \
	$(CHUNKS_FEATURE_SRC) \
	src/world/weather_model.c \
	$(GAME_EFFECTS_SRC)
$(eval $(call define_test,SPACE_PROPERTIES_TEST_TARGET,test_space_properties,$(SPACE_PROPERTIES_SOURCES),,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm -pthread,$(RAYLIB_CFLAGS),))

$(eval $(call define_test,SPACE_SYSTEM_TEST_TARGET,test_space_system,src/space/space_system.c src/space/space_units.c,,,, -lm,,))

ECOLOGY_SYSTEM_SOURCES := \
	tests/ecology_test_fixture.c \
	$(SPACE_FEATURE_SRC) \
	src/space/solar_catalog.c \
	src/space/space_query_cache.c \
	src/space/planet_profile.c \
	src/space/space_system_physics.c \
	src/space/space_system.c \
	src/space/space_barycenter.c \
	src/space/space_orbit.c \
	src/space/space_remnant.c \
	src/space/space_illumination.c \
	src/space/planet_climate.c \
	$(PLANET_SURFACE_SRC) \
	src/space/space_physics.c \
	src/space/space_satellite.c \
	src/space/space_units.c \
	src/space/stellar.c \
	$(TERRAIN_FEATURE_SRC) \
	$(BLOCK_ATLAS_FEATURE_SRC) \
	$(CHUNKS_FEATURE_SRC) \
	src/world/world_environment.c \
	src/world/terrain_cube.c \
	src/world/terrain_cube_chunk.c \
	src/ecology/ecology.c \
	src/ecology/ecology_profile.c \
	src/ecology/ecology_population.c \
	src/ecology/ecology_population_environment.c \
	src/ecology/ecology_population_storage.c \
	src/ecology/ecology_flora.c \
	src/ecology/ecology_model.c \
	src/ecology/ecology_nutrient_model.c \
	src/ecology/evolution.c \
	src/world/weather.c \
	src/world/radiation_runtime.c \
	src/world/radiation_balance.c \
	src/world/weather_model.c \
	src/world/local_climate.c \
	$(GAME_EFFECTS_SRC)
$(eval $(call define_test,ECOLOGY_SYSTEM_TEST_TARGET,test_ecology_system,$(ECOLOGY_SYSTEM_SOURCES),-Itests,-DCHUNKS_TESTING -DECOLOGY_TESTING -ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm -pthread,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,ECOLOGY_PROPERTIES_TEST_TARGET,test_ecology_properties,$(ECOLOGY_SYSTEM_SOURCES),-Itests,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm -pthread,$(RAYLIB_CFLAGS),))

SIMULATION_INTEGRATION_SOURCES := \
	$(ECOLOGY_SYSTEM_SOURCES) \
	src/core/simulation_clock.c \
	src/core/simulation_replay.c \
	src/gameplay/player_state.c \
	src/world/fluid.c \
	src/world/weather_impact.c \
	src/world/wildfire_model.c
$(eval $(call define_test,SIMULATION_INTEGRATION_TEST_TARGET,test_simulation_integration,$(SIMULATION_INTEGRATION_SOURCES),-Itests,-DCHUNKS_TESTING -DECOLOGY_TESTING -ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm -pthread,$(RAYLIB_CFLAGS),))

$(eval $(call define_test,STELLAR_TEST_TARGET,test_stellar,src/space/stellar.c src/space/space_units.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,ECOLOGY_MODEL_TEST_TARGET,test_ecology_model,src/ecology/ecology_model.c,,,, -lm,,))
$(eval $(call define_test,ECOLOGY_NUTRIENT_MODEL_TEST_TARGET,test_ecology_nutrient_model,src/ecology/ecology_nutrient_model.c,,,, -lm,,))
$(eval $(call define_test,FLORA_TAXA_TEST_TARGET,test_flora_taxa,src/world/flora_taxa.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,FAUNA_MOTION_TEST_TARGET,test_fauna_motion,src/ecology/fauna_motion.c,,,, -lm,,))
$(eval $(call define_test,FAUNA_BEHAVIOR_TEST_TARGET,test_fauna_behavior,src/ecology/fauna_behavior.c,,,, -lm,,))
$(eval $(call define_test,FAUNA_POSE_TEST_TARGET,test_fauna_pose,src/ecology/fauna_pose.c,,,, -lm,,))
$(eval $(call define_test,CREATURE_POSE_TEST_TARGET,test_creature_pose,src/presentation/creature_pose.c src/ecology/fauna_pose.c src/ecology/evolution.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,EVOLUTION_TEST_TARGET,test_evolution,src/ecology/evolution.c src/ecology/creature_visual.c,,,, -lm,,))
$(eval $(call define_test,EVOLUTION_CATALOG_TEST_TARGET,test_evolution_catalog,src/ecology/evolution_catalog.c src/ecology/evolution.c,,,, -lm,,))
$(eval $(call define_test,FLUID_TEST_TARGET,test_fluid,src/world/fluid.c src/world/surface_contract.c src/world/surface_cube.c src/world/surface_topology.c src/world/surface_topology_version.c,,-DVOXELCRAFT_FLUID_TESTING,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,HYDROLOGY_MODEL_TEST_TARGET,test_hydrology_model,src/world/hydrology_model.c,,,, -lm,,))
$(eval $(call define_test,HYDROLOGY_RUNTIME_TEST_TARGET,test_hydrology_runtime,src/world/hydrology_runtime.c src/world/hydrology_model.c src/world/surface_contract.c src/world/surface_topology.c src/world/surface_topology_version.c src/world/world_surface_snapshot.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,BLOCK_MATERIAL_TEST_TARGET,test_block_material,,,,,,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,LOCAL_CLIMATE_TEST_TARGET,test_local_climate,src/world/local_climate.c src/world/atmosphere_model.c,,,, -lm,,))
$(eval $(call define_test,ATMOSPHERE_MODEL_TEST_TARGET,test_atmosphere_model,$(ATMOSPHERE_FEATURE_SRC),,,, -lm,,))
$(eval $(call define_test,WEATHER_MODEL_TEST_TARGET,test_weather_model,src/world/weather_model.c,,,, -lm,,))
$(eval $(call define_test,VOLCANO_TEST_TARGET,test_volcano,src/world/volcano_model.c src/world/volcano_runtime.c src/world/surface_cube.c src/world/surface_topology.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,LAVA_TEST_TARGET,test_lava,src/world/lava_model.c src/world/lava_runtime.c src/world/volcano_model.c src/world/volcano_runtime.c src/world/surface_cube.c src/world/surface_topology.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,ASH_TEST_TARGET,test_ash,src/world/ash_runtime.c src/world/volcano_model.c src/world/volcano_runtime.c src/world/surface_topology.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,BLOCK_COLLECTION_TEST_TARGET,test_block_collection,src/app/game_interaction.c src/app/game_geology.c src/gameplay/inventory.c src/world/ash_runtime.c src/world/lava_runtime.c src/world/lava_model.c src/world/surface_topology.c,,-DGAME_INTERACTION_TESTING -ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,WEATHER_IMPACT_TEST_TARGET,test_weather_impact,src/world/weather_impact.c src/world/wildfire_model.c src/world/flora_taxa.c src/world/surface_topology.c $(WORLD_SURFACE_SNAPSHOT_SRC),,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,WEATHER_RUNTIME_TEST_TARGET,test_weather_runtime,src/core/simulation_time.c src/world/weather.c src/world/weather_model.c src/world/local_climate.c $(ATMOSPHERE_FEATURE_SRC) src/world/radiation_runtime.c src/world/radiation_balance.c src/world/surface_topology.c src/presentation/weather_visual.c src/presentation/weather_presentation.c $(GAME_EFFECTS_SRC) $(WORLD_SURFACE_SNAPSHOT_SRC),,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,WEATHER_VISUAL_TEST_TARGET,test_weather_visual,src/presentation/weather_visual.c,,,, -lm,,))
$(eval $(call define_test,WEATHER_OPTICS_TEST_TARGET,test_weather_optics,src/presentation/weather_optics.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,WILDFIRE_MODEL_TEST_TARGET,test_wildfire_model,src/world/wildfire_model.c,,,, -lm,,))
$(eval $(call define_test,HAZARD_PHYSICS_TEST_TARGET,test_hazard_physics,src/world/hazard_physics.c,,,, -lm,,))
$(eval $(call define_test,TORNADO_MODEL_TEST_TARGET,test_tornado_model,src/world/tornado_model.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,TORNADO_TEST_TARGET,test_tornado,src/world/tornado.c src/world/tornado_model.c src/world/surface_topology.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,HOMEWORLD_MAP_MODEL_TEST_TARGET,test_homeworld_map_model,src/presentation/homeworld_map_model.c src/presentation/homeworld_map_layout.c src/world/surface_topology.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,MAP_RELIEF_TEST_TARGET,test_map_relief,src/presentation/map_relief.c $(TEST_SOURCES_test_homeworld_map_model),,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,MAP_GEOLOGY_TEST_TARGET,test_map_geology,src/presentation/map_geology.c src/presentation/map_geology_ui.c src/world/world.c $(TEST_SOURCES_test_homeworld_map_model) $(TEST_SOURCES_test_terrain_cube),,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG) $(ALLOW_DUP_LDFLAG),-lm -pthread,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,MAP_MARKERS_TEST_TARGET,test_map_markers,src/gameplay/map_markers.c src/world/surface_topology.c,-DMAP_MARKERS_TESTING,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,SURVEY_SCOPE_TEST_TARGET,test_survey_scope,src/gameplay/survey_scope.c src/gameplay/map_markers.c src/world/monument_atlas.c src/world/surface_pose.c src/world/surface_topology.c,,-DRAYMATH_STATIC_INLINE -ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,FIELD_LOG_TEST_TARGET,test_field_log,src/presentation/field_log.c src/gameplay/map_markers.c src/world/surface_topology.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,WORLD_RULES_TEST_TARGET,test_world_rules,src/world/world_rules.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,GAME_PHOTO_TEST_TARGET,test_game_photo,src/app/game_photo.c src/app/game_player_input.c src/app/input_source.c src/core/input_event.c src/gameplay/photo_camera.c src/world/surface_pose.c src/world/surface_cube.c src/world/surface_topology.c,,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,PHOTO_CAMERA_TEST_TARGET,test_photo_camera,src/gameplay/photo_camera.c src/world/surface_pose.c src/world/surface_cube.c src/world/surface_topology.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,CAMERA_TEST_TARGET,test_camera,src/gameplay/camera.c src/gameplay/camera_distance.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,PLAYER_STATE_TEST_TARGET,test_player_state,src/gameplay/player_state.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,ACTOR_LOCOMOTION_TEST_TARGET,test_actor_locomotion,src/gameplay/actor_locomotion.c,-DRAYMATH_STATIC_INLINE,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,PLAYER_MOTION_SIMULATION_TEST_TARGET,test_player_motion_simulation,src/gameplay/player_motion_simulation.c src/gameplay/actor_locomotion.c,-DRAYMATH_STATIC_INLINE,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,PLAYER_COLLISION_TEST_TARGET,test_player_collision,$(MONUMENT_SHAPE_SRC) src/gameplay/ship_approach.c src/gameplay/ship_docking.c src/gameplay/ship_flight_controller.c src/gameplay/ship_planetary.c src/gameplay/player.c src/gameplay/player_world.c src/gameplay/player_motion.c src/gameplay/player_motion_simulation.c src/gameplay/actor_locomotion.c src/gameplay/player_sensors.c src/gameplay/player_state.c src/gameplay/camera.c src/gameplay/camera_distance.c src/gameplay/camera_world.c src/world/actor_motion.c src/world/flight_motion.c src/world/landed_hull.c $(SUBVOXEL_QUERY_SRC) src/world/environment_query.c src/world/world_rules.c src/world/world_collision.c src/world/world_frame.c src/world/world_location.c src/world/surface_pose.c src/world/surface_cube.c src/world/surface_topology.c src/space/space_frame.c $(WORLD_SURFACE_SNAPSHOT_SRC) $(GAME_EFFECTS_SRC),,-DRAYMATH_STATIC_INLINE -ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,CHARACTER_STRUCTURE_PHYSICS_TEST_TARGET,test_character_structure_physics,src/gameplay/character_structure_physics.c,,,, -lm,,))
# This test replaces the raylib calls it makes (IsKeyDown, GetMouseDelta,
# TextFormat) with its own stubs and supplies raymath inline, so it must not
# link raylib: a static archive's definitions would collide with the stubs.
$(eval $(call define_test,SHIP_STATE_TEST_TARGET,test_ship_state,src/app/game_flight_input.c src/app/game_ui_input.c src/app/game_debug_gate.c src/app/game_ecology.c src/app/input_source.c src/core/input_event.c src/gameplay/player_state.c src/world/surface_cube.c src/gameplay/ship_autopilot.c src/gameplay/map_markers.c src/world/surface_topology.c src/gameplay/ship.c src/gameplay/ship_save.c src/world/surface_pose.c src/gameplay/ship_planetary.c src/gameplay/ship_runtime.c src/gameplay/ship_navigation.c src/gameplay/ship_flight_controller.c src/gameplay/ship_locator.c $(ATMOSPHERE_FEATURE_SRC),,-DRAYMATH_STATIC_INLINE -ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,SHIP_FLIGHT_CONTROLLER_TEST_TARGET,test_ship_flight_controller,src/gameplay/ship_flight_controller.c,,,, -lm,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,SHIP_EXHAUST_TEST_TARGET,test_ship_exhaust,src/gameplay/ship_exhaust.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,SHIP_LOCATOR_TEST_TARGET,test_ship_locator,src/gameplay/ship_locator.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,BLOCK_ATLAS_TEST_TARGET,test_block_atlas,$(BLOCK_ATLAS_FEATURE_SRC) src/world/world.c $(WORLD_SURFACE_SNAPSHOT_SRC),,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,INVENTORY_TEST_TARGET,test_inventory,src/gameplay/inventory.c,,,,,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,ALBUM_TEST_TARGET,test_album,src/gameplay/album.c,,,,,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,CHUNK_ATLAS_TEST_TARGET,test_chunk_atlas,src/core/simulation_time.c $(BLOCK_ATLAS_FEATURE_SRC) $(CHUNKS_FEATURE_SRC) src/world/world.c $(SUBVOXEL_SCENE_SRC),,-DCHUNKS_TESTING -ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm -pthread,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,FLORA_FLOOD_TEST_TARGET,test_flora_flood,$(TEST_SOURCES_test_chunk_atlas),,-DCHUNKS_TESTING -ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm -pthread,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,CHUNK_STREAMING_TEST_TARGET,test_chunk_streaming,src/core/simulation_time.c $(BLOCK_ATLAS_FEATURE_SRC) $(CHUNKS_FEATURE_SRC) src/world/fluid.c src/world/world.c $(SUBVOXEL_SCENE_SRC) src/app/game_debug_lod.c,,-DCHUNKS_TESTING -ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm -pthread,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,TERRAIN_SCALE_TEST_TARGET,test_terrain_scale,src/space/space_units.c src/core/simulation_time.c $(PLANET_SURFACE_SRC) src/space/planet_profile.c src/space/planet_climate.c $(TERRAIN_FEATURE_SRC) $(BLOCK_ATLAS_FEATURE_SRC) $(CHUNKS_FEATURE_SRC),,-DTERRAIN_TESTING -DCHUNKS_TESTING -ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm -pthread,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,CGA_VOXEL_TEST_TARGET,test_cga_voxel,src/world/cga_voxel.c src/world/surface_topology.c,-DTERRAIN_TESTING,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm -pthread,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,SUBSURFACE_TEST_TARGET,test_subsurface,src/world/subsurface.c src/world/surface_topology.c,,,, -lm,$(RAYLIB_CFLAGS),))
# The benchmark build closure is not the test closure: `TERRAIN_FEATURE_SRC`
# samples planet surfaces, so `PLANET_SURFACE_SRC` and the two space samplers
# must be linked as well. `$(sort ...)` in `define_benchmark` removes the
# duplicate `surface_topology.c` that `CHUNKS_FEATURE_SRC` and
# `PLANET_SURFACE_SRC` both list.
$(eval $(call define_benchmark,CHUNK_BENCHMARK_TARGET,benchmark_chunks,src/core/simulation_time.c $(BLOCK_ATLAS_FEATURE_SRC) $(CHUNKS_FEATURE_SRC) $(TERRAIN_FEATURE_SRC) $(PLANET_SURFACE_SRC) src/space/planet_profile.c src/space/planet_climate.c src/world/world.c $(SUBVOXEL_SCENE_SRC) src/ecology/evolution_catalog.c,,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm -pthread,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,PERF_TEST_TARGET,test_perf,src/core/perf.c,,-DPERF_TESTING,,-lm,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,SUBVOXEL_MESH_TEST_TARGET,test_subvoxel_mesh,src/presentation/subvoxel_mesh.c src/world/subvoxel_query.c $(TEST_SOURCES_test_subvoxel) src/world/block_atlas.c src/world/world.c src/world/surface_cube.c src/world/surface_topology.c src/world/surface_pose.c,,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,MICRO_MESH_TEST_TARGET,test_micro_mesh,src/presentation/micro_mesh.c,,,, -lm,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,MICRO_ROCK_TEST_TARGET,test_micro_rock,src/presentation/micro_rock.c src/world/home_nature.c,,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,COASTAL_ROCK_TEST_TARGET,test_coastal_rock,src/world/coastal_rock.c src/world/home_windmill.c,,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,WINDMILL_TEST_TARGET,test_windmill,src/presentation/windmill.c src/world/home_windmill.c src/world/home_nature.c,,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,RENDER_SORT_TEST_TARGET,test_render_sort,src/presentation/render_sort.c,,,,,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,RENDER_HORIZON_TEST_TARGET,test_render_horizon,src/presentation/render_horizon.c src/world/surface_topology.c,,,$(ALLOW_DUP_LDFLAG),-lm,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,RENDER_VOLCANO_TEST_TARGET,test_render_volcano,src/presentation/render_volcano.c src/presentation/surface_render_transform.c src/world/surface_pose.c src/world/surface_cube.c src/world/surface_coverage.c src/world/surface_topology.c src/world/lava_model.c,,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,RENDER_RESOURCES_TEST_TARGET,test_render_resources,src/core/render_resources.c,,,,,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,RENDER_UI_TEST_TARGET,test_render_ui,src/core/simulation_time.c src/presentation/render_ui.c src/core/game_notice.c,,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,SURFACE_GLOBE_TEST_TARGET,test_surface_globe,src/presentation/surface_globe.c,,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,WORLD_RENDERER_TEST_TARGET,test_world_renderer,src/presentation/world_renderer.c src/presentation/render_quality.c,,-DWORLD_RENDERER_TESTING,,-lm,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,WORLD_LIGHTING_TEST_TARGET,test_world_lighting,src/presentation/world_lighting.c src/presentation/world_renderer.c src/presentation/environment_presentation.c src/presentation/render_quality.c,,,, -lm,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,SAVE_IO_TEST_TARGET,test_save_io,src/core/save_io.c,,,,,,))
$(eval $(call define_test,SAVE_FORMAT_TEST_TARGET,test_save_format,src/world/save_format.c src/world/surface_topology.c $(WORLD_SURFACE_SNAPSHOT_SRC),,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,GAME_SETTINGS_TEST_TARGET,test_game_settings,src/app/game_settings.c src/core/save_io.c src/presentation/render_quality.c,,,, -lm,,))
$(eval $(call define_test,SCREENSHOT_TEST_TARGET,test_screenshot,src/app/screenshot.c,,,,,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,DEBUG_CONTROL_TEST_TARGET,test_debug_control,src/core/debug_control.c,,,,,,))
$(eval $(call define_test,INPUT_EVENT_TEST_TARGET,test_input_event,src/core/input_event.c,,,,,,))
$(eval $(call define_test,UI_EVENT_TEST_TARGET,test_ui_event,src/presentation/ui_event.c src/core/input_event.c,,,,,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,PAUSE_MENU_UI_TEST_TARGET,test_pause_menu_ui,src/presentation/pause_menu_ui.c src/presentation/ui_event.c src/core/input_event.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,IMPORT_DIALOG_UI_TEST_TARGET,test_import_dialog_ui,src/presentation/import_dialog_ui.c src/presentation/ui_event.c src/core/input_event.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,INPUT_SOURCE_TEST_TARGET,test_input_source,src/app/input_source.c src/core/input_event.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,PLUGIN_TEST_TARGET,test_plugin,src/core/plugin.c,,,, -ldl,,))
$(eval $(call define_test,DEBUG_DSL_STDIN_TEST_TARGET,test_debug_dsl_stdin,src/core/debug_dsl_stdin.c,,,,,,))
$(eval $(call define_test,DEBUG_DSL_TEST_TARGET,test_debug_dsl,src/core/debug_dsl.c src/core/debug_dsl_execute.c src/core/debug_dsl_error.c,,,, -lm,,))
$(eval $(call define_test,GAME_EFFECTS_TEST_TARGET,test_game_effects,$(GAME_EFFECTS_SRC),,,,, $(RAYLIB_CFLAGS),))
$(eval $(call define_test,GAME_NOTICE_TEST_TARGET,test_game_notice,src/core/game_notice.c,,,,,,))
$(eval $(call define_test,SIMULATION_TIME_TEST_TARGET,test_simulation_time,src/core/simulation_time.c,,,, -lm,,))
$(eval $(call define_test,SIMULATION_CLOCK_TEST_TARGET,test_simulation_clock,src/core/simulation_clock.c,,,, -lm,,))
$(eval $(call define_test,GAME_ECOLOGY_TICK_TEST_TARGET,test_game_ecology_tick,src/app/game_ecology.c src/core/simulation_clock.c src/core/simulation_time.c,,,, -lm -pthread,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,SIMULATION_REPLAY_TEST_TARGET,test_simulation_replay,src/core/simulation_replay.c,,,,,,))
$(eval $(call define_test,GAME_DEBUG_TRACE_TEST_TARGET,test_game_debug_trace,src/app/game_debug_trace.c,,-DGAME_DEBUG_TRACE_TESTING -ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,GAME_DEBUG_DIAGNOSTICS_TEST_TARGET,test_game_debug_diagnostics,src/app/game_debug_diagnostics.c src/app/game_runtime.c,,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,GAME_WINDOW_TEST_TARGET,test_game_window,src/app/game_runtime.c,,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,GAME_DEBUG_GATE_TEST_TARGET,test_game_debug_gate,src/app/game_debug_gate.c,,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,GAME_PLUGIN_STREAM_TEST_TARGET,test_game_plugin_stream,src/app/game_plugin_stream.c src/app/game_runtime.c,,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,GAME_STREAM_AUDIT_TEST_TARGET,test_game_stream_audit,src/app/game_stream_audit.c,,-DGAME_STREAM_AUDIT_TESTING -ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,ENVIRONMENT_PRESENTATION_TEST_TARGET,test_environment_presentation,src/presentation/environment_presentation.c src/presentation/render_quality.c,,,, -lm,,))
$(eval $(call define_test,ENVIRONMENT_RUNTIME_TEST_TARGET,test_environment_runtime,src/presentation/environment_runtime.c src/presentation/environment_presentation.c src/presentation/render_quality.c,,,, -lm,,))
$(eval $(call define_test,AUDIO_ENVIRONMENT_TEST_TARGET,test_audio_environment,src/presentation/audio.c,,,, -lm,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,ENTITY_REPLAY_TEST_TARGET,test_entity_replay,$(ENTITY_FEATURE_SRC) src/world/surface_topology.c src/presentation/creature_renderer.c src/ecology/creature_visual.c src/ecology/fauna_motion.c src/ecology/fauna_behavior.c src/ecology/evolution.c src/ecology/evolution_catalog.c src/ecology/ecology_model.c $(GAME_EFFECTS_SRC),,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm,$(RAYLIB_CFLAGS),))

ENTITY_ECOLOGY_SOURCES := \
	tests/ecology_test_fixture.c \
	$(ENTITY_FEATURE_SRC) \
	src/presentation/creature_renderer.c \
	src/ecology/creature_visual.c \
	src/ecology/fauna_motion.c \
	src/ecology/fauna_behavior.c \
	src/ecology/evolution.c \
	src/ecology/evolution_catalog.c \
	$(SPACE_FEATURE_SRC) \
	src/space/solar_catalog.c \
	src/space/space_query_cache.c \
	src/space/planet_profile.c \
	src/space/space_system_physics.c \
	src/space/space_system.c \
	src/space/space_barycenter.c \
	src/space/space_orbit.c \
	src/space/space_remnant.c \
	src/space/space_illumination.c \
	src/space/planet_climate.c \
	$(PLANET_SURFACE_SRC) \
	src/space/space_physics.c \
	src/space/space_satellite.c \
	src/space/space_units.c \
	src/space/stellar.c \
	$(TERRAIN_FEATURE_SRC) \
	$(BLOCK_ATLAS_FEATURE_SRC) \
	$(CHUNKS_FEATURE_SRC) \
	src/ecology/ecology.c \
	src/ecology/ecology_profile.c \
	src/ecology/ecology_population.c \
	src/ecology/ecology_population_environment.c \
	src/ecology/ecology_population_storage.c \
	src/ecology/ecology_flora.c \
	src/ecology/ecology_model.c \
	src/ecology/ecology_nutrient_model.c \
	src/world/weather.c \
	src/world/radiation_runtime.c \
	src/world/radiation_balance.c \
	src/world/weather_model.c \
	src/world/local_climate.c \
	$(GAME_EFFECTS_SRC)
$(eval $(call define_test,ENTITY_ECOLOGY_TEST_TARGET,test_entity_ecology,$(ENTITY_ECOLOGY_SOURCES),-Itests,-DENTITY_TESTING -ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm -pthread,$(RAYLIB_CFLAGS),))

$(eval $(call define_test,INTERACTION_RAYCAST_TEST_TARGET,test_interaction_raycast,src/gameplay/interaction.c,,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,PLANET_RENDERER_RESOURCES_TEST_TARGET,test_planet_renderer_resources,src/presentation/planet_renderer.c,,-DPLANET_RENDERER_TESTING -ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,PLANET_TEXTURE_RESOURCES_TEST_TARGET,test_planet_texture_resources,src/core/simulation_time.c src/presentation/render_planets.c src/presentation/render_sky.c src/space/planet_material.c src/space/space_units.c,,-DRENDER_PLANETS_TESTING -ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG) $(ALLOW_DUP_LDFLAG),-lm -pthread,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))

$(eval $(call define_test,LANDFORM_TEST_TARGET,test_landform,src/world/landform_model.c src/world/landform_relief.c src/world/landform_physics.c src/world/surface_topology.c,,,, -lm,$(RAYLIB_CFLAGS),))

$(eval $(call define_test,LANDFORM_PHYSICS_TEST_TARGET,test_landform_physics,src/world/landform_physics.c,,,, -lm,,))

$(eval $(call define_test,PLANET_LANDFORM_STRATEGY_TEST_TARGET,test_planet_landform_strategy,$(TERRAIN_FEATURE_SRC) $(WORLD_SURFACE_SNAPSHOT_SRC) src/world/chunks_storage.c src/world/surface_topology.c src/core/simulation_time.c $(PLANET_SURFACE_SRC) src/space/planet_profile.c src/space/planet_climate.c,,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm,$(RAYLIB_CFLAGS),))

$(eval $(call define_test,PLANET_LANDFORM_QUALITY_TEST_TARGET,test_planet_landform_quality,$(TERRAIN_FEATURE_SRC) $(WORLD_SURFACE_SNAPSHOT_SRC) src/world/chunks_storage.c src/world/surface_topology.c src/core/simulation_time.c $(PLANET_SURFACE_SRC) src/space/planet_profile.c src/space/planet_climate.c,,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm,$(RAYLIB_CFLAGS),))

$(eval $(call define_test,VOLCANO_DEPOSITION_TEST_TARGET,test_volcano_deposition,src/world/volcano_deposition_model.c src/world/lava_model.c,-DVOLCANO_DEPOSITION_TESTING,,, -lm,,))

$(eval $(call define_test,GAME_PLAYER_INPUT_TEST_TARGET,test_game_player_input,src/app/game_player_input.c src/app/input_source.c src/core/input_event.c,,,,,$(RAYLIB_CFLAGS),$(RAYLIB_LIBS)))
$(eval $(call define_test,VOLCANO_HISTORY_TEST_TARGET,test_volcano_history,src/world/volcano_history.c src/world/volcano_deposition_model.c src/world/lava_model.c src/world/volcano_terrain.c src/world/surface_topology.c,,,, -lm,$(RAYLIB_CFLAGS),))
$(eval $(call define_test,VOLCANO_HISTORY_CACHE_TEST_TARGET,test_volcano_history_cache,$(TEST_SOURCES_test_terrain_cube) src/space/space_units.c,,-ffunction-sections -fdata-sections,$(GC_SECTIONS_LDFLAG),-lm -pthread,$(RAYLIB_CFLAGS),))
