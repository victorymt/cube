CORE_SRC := $(sort $(wildcard src/core/*.c))
WORLD_SRC := $(sort $(wildcard src/world/*.c))
SPACE_SRC := $(sort $(wildcard src/space/*.c))
ECOLOGY_SRC := $(sort $(wildcard src/ecology/*.c))
GAMEPLAY_SRC := $(sort $(wildcard src/gameplay/*.c))
PRESENTATION_SRC := $(sort $(wildcard src/presentation/*.c))
APP_SRC := $(sort $(wildcard src/app/*.c))

ATMOSPHERE_FEATURE_SRC := src/world/atmosphere_model.c src/space/planet_atmosphere.c
PLANET_SURFACE_SRC := src/space/planet_surface.c src/world/volcano_terrain.c src/world/surface_topology.c

SPACE_FEATURE_SRC := \
	$(ATMOSPHERE_FEATURE_SRC) \
	src/core/simulation_time.c \
	src/space/space.c \
	src/space/space_state.c \
	src/space/space_runtime.c \
	src/space/space_query.c \
	src/space/space_chunks.c \
	src/space/planet_world.c \
	src/space/planet_lighting.c

WORLD_SURFACE_SNAPSHOT_SRC := src/world/world_surface_snapshot.c src/world/surface_contract.c src/world/surface_topology_version.c

CHUNKS_FEATURE_SRC := \
	src/world/chunks_cube.c \
	src/world/chunks_cube_mesh.c \
	src/world/surface_pose.c \
	src/world/surface_coverage.c \
	src/world/world_cube.c \
	src/world/world_location.c \
	src/world/flora_taxa.c \
	$(WORLD_SURFACE_SNAPSHOT_SRC) \
	src/world/chunks.c \
	src/world/chunks_test_api.c \
	src/world/chunks_storage.c \
	src/world/chunks_streaming.c \
	src/world/chunks_ecology.c \
	src/world/chunks_greedy_mesh.c \
	src/world/chunks_lod.c \
	src/world/chunks_lod_mesh.c \
	src/world/home_nature.c \
	src/world/chunks_mesh_job.c \
	src/world/chunks_mesh_scratch.c \
	src/world/chunks_mesh.c \
	src/world/chunks_plant_mesh.c \
	src/world/chunks_water.c \
	src/world/chunks_flora.c \
	src/world/chunks_tree_wood.c \
	src/world/home_tree_wood.c \
	src/world/subvoxel.c \
	src/world/subvoxel_shapes.c \
	src/world/subvoxel_query.c \
	src/world/chunks_rebuild.c \
	src/world/chunks_runtime.c \
	src/world/chunks_runtime_diagnostics.c \
	src/world/ecology_hooks.c \
	src/world/home_tree_shape.c \
	src/world/surface_topology.c \
	src/world/surface_cube.c

ENTITY_FEATURE_SRC := \
	src/ecology/fauna_pose.c \
	src/ecology/entity.c \
	src/ecology/entity_interpolation.c \
	src/ecology/entity_simulation.c \
	src/ecology/entity_spawn.c \
	src/world/tornado_model.c

BLOCK_ATLAS_FEATURE_SRC := \
	src/world/block_atlas.c \
	src/world/block_atlas_expansion.c \
	src/world/block_atlas_ecology.c \
	src/world/block_atlas_geology.c \
	src/world/block_atlas_items.c \
	src/world/block_atlas_space.c

GAME_EFFECTS_SRC := src/core/game_effects.c

TERRAIN_FEATURE_SRC := \
    src/world/cga_voxel.c \
	src/world/terrain_cube_structures.c \
	src/world/terrain_cube_flora.c \
	src/world/terrain_site.c \
	src/world/volcano_history_cache.c \
	src/world/volcano_history.c \
	src/world/volcano_deposition_model.c \
	src/world/lava_model.c \
	src/world/terrain.c \
	src/world/terrain_mountains.c \
	src/world/terrain_province.c \
	src/world/terrain_glacier.c \
	src/world/terrain_planet_sample.c \
	src/world/terrain_planet_height.c \
	src/world/landform_relief.c \
	src/world/landform_model.c \
	src/world/landform_physics.c \
	src/world/planet_landform_strategy.c \
	src/world/landform_runtime.c \
	src/world/terrain_littoral.c \
	src/world/terrain_geology.c \
	src/world/terrain_home_materials.c \
	src/world/terrain_structures.c \
	src/world/subsurface.c

# Keep the far-column fingerprint and the cube generator link test on the
# same source closure. The compiler follows each unit's includes.
TERRAIN_CUBE_SRC := $(sort $(TERRAIN_FEATURE_SRC) $(WORLD_SURFACE_SNAPSHOT_SRC) \
    src/world/surface_pose.c src/world/terrain_cube.c src/world/chunks_storage.c \
    src/world/surface_cube.c src/core/simulation_time.c $(PLANET_SURFACE_SRC) \
    src/space/planet_profile.c src/space/planet_climate.c)
FAR_SAMPLE_SRC := $(sort $(TERRAIN_CUBE_SRC) src/world/surface_lod.c src/world/surface_far_cache.c)

MODULE_SRC := \
	$(CORE_SRC) \
	$(WORLD_SRC) \
	$(SPACE_SRC) \
	$(ECOLOGY_SRC) \
	$(GAMEPLAY_SRC) \
	$(PRESENTATION_SRC) \
	$(APP_SRC)
