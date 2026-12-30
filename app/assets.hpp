// Files baked into the program by embed.cmake.
#pragma once
#include <string>

namespace salvus::assets {

struct Blob {
    const unsigned char* data;
    int size;
    std::string text() const { return std::string(reinterpret_cast<const char*>(data), size_t(size)); }
};
extern const Blob common_glsl, quad_vs, sky_fs, clouds_fs, clouds_mix_fs, lit_vs, lit_fs, shadow_vs, shadow_fs, plume_vs, plume_fs,
    smoke_vs, smoke_fs, smoke_shadow_fs, cabin_vs, cabin_fs, ao_fs, rays_fs, down_fs, up_fs, final_fs, fxaa_fs, Rajdhani_Medium_ttf, Rajdhani_Bold_ttf,
    logo_png, world_fs, sun_jpg, mercury_jpg, earth_jpg, moon_jpg, mars_jpg, jupiter_jpg, saturn_jpg, uranus_jpg, neptune_jpg, voices_pack;

}  // namespace salvus::assets
