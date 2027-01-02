set(SRC_FILES
png.cpp
jpeg.cpp
screen.cpp
ui_scale.cpp
v_video.cpp
v_canvas.cpp
r_font.cpp
r_render.cpp
r_bsp.cpp
r_data.cpp
r_draw.cpp
r_draw8.cpp
r_draw16.cpp
r_main.cpp
r_plane.cpp
r_segs.cpp
r_sky.cpp
r_skygen.cpp
r_splats.cpp
r_sprite.cpp
r_things.cpp
r_corona.cpp
r_skin.cpp
r_fogwater.cpp
r_water.cpp
r_anim.cpp
hardware/oglrenderer.cpp
hardware/md3.cpp
hardware/oglshaders.cpp
hardware/oglhelpers.cpp
hardware/hw_gbuffer.cpp
hardware/hw_postfx.cpp
hardware/hw_detail.cpp
hardware/hw_bend.cpp
hardware/hw_block.cpp
hardware/hw_cast.cpp
hardware/hw_soft.cpp
hardware/hw_solid.cpp
hardware/hw_liquid.cpp
hardware/hw_water.cpp
hardware/ogl_speed.cpp
hardware/hw_lightdefs.cpp
hardware/hw_quadbatch.cpp
hardware/hw_shadowmap.cpp
)

add_library(video STATIC ${SRC_FILES})

target_link_libraries(video PUBLIC ${GLEW_LINK_TARGET} ${OPENGL_LIBRARIES} $<$<NOT:$<BOOL:${ANDROID}>>:stdc++> util_base)

target_include_directories(video PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
    ${CMAKE_SOURCE_DIR}/include/hardware
    ${GLEW_INCLUDE_DIR}
)