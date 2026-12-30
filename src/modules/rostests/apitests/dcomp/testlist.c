#define STANDALONE
#include <apitest.h>

extern void func_composition_minimize(void);
extern void func_composition_modechange(void);
extern void func_composition_present(void);
extern void func_compositor_clock(void);
extern void func_dwm_exports(void);
extern void func_effects(void);
extern void func_noredirection_style(void);
extern void func_noredirection_transparency(void);
extern void func_noredirection_caption(void);
extern void func_noredirection_chrome_and_backdrop(void);
extern void func_shared_visual_handle(void);
extern void func_surface_handle(void);
extern void func_surface_update(void);
extern void func_target_lifetime(void);
extern void func_target_commit(void);
extern void func_transform3d(void);
extern void func_transform_parent(void);
extern void func_visual_modes(void);
extern void func_animated_neighbours(void);
extern void func_surface_scroll(void);
extern void func_virtual_surface(void);
extern void func_surface_from_handle(void);
extern void func_surface_from_hwnd(void);
extern void func_visual_input(void);
extern void func_visual_relative(void);
extern void func_visual_reset(void);
extern void func_visual_tree_multi_surface(void);
extern void func_visual_tree_transforms_clip_anim(void);
extern void func_visual_tree_d3d12_composition(void);
extern void func_visual_tree_nested_and_3d_clips(void);
extern void func_visual_tree_cross_adapter_warp(void);
extern void func_visual3_overloads(void);

const struct test winetest_testlist[] =
{
    { "composition_minimize", func_composition_minimize },
    { "composition_modechange", func_composition_modechange },
    { "composition_present", func_composition_present },
    { "compositor_clock", func_compositor_clock },
    { "dwm_exports", func_dwm_exports },
    { "effects", func_effects },
    { "noredirection_style", func_noredirection_style },
    { "noredirection_transparency", func_noredirection_transparency },
    { "noredirection_caption", func_noredirection_caption },
    { "noredirection_chrome_and_backdrop", func_noredirection_chrome_and_backdrop },
    { "shared_visual_handle", func_shared_visual_handle },
    { "surface_handle", func_surface_handle },
    { "surface_update", func_surface_update },
    { "target_lifetime", func_target_lifetime },
    { "target_commit", func_target_commit },
    { "transform3d", func_transform3d },
    { "transform_parent", func_transform_parent },
    { "visual_modes", func_visual_modes },
    { "animated_neighbours", func_animated_neighbours },
    { "surface_scroll", func_surface_scroll },
    { "virtual_surface", func_virtual_surface },
    { "surface_from_handle", func_surface_from_handle },
    { "surface_from_hwnd", func_surface_from_hwnd },
    { "visual_input", func_visual_input },
    { "visual_relative", func_visual_relative },
    { "visual_reset", func_visual_reset },
    { "visual_tree_multi_surface", func_visual_tree_multi_surface },
    { "visual_tree_transforms_clip_anim", func_visual_tree_transforms_clip_anim },
    { "visual_tree_d3d12_composition", func_visual_tree_d3d12_composition },
    { "visual_tree_nested_and_3d_clips", func_visual_tree_nested_and_3d_clips },
    { "visual_tree_cross_adapter_warp", func_visual_tree_cross_adapter_warp },
    { "visual3_overloads", func_visual3_overloads },
    { 0, 0 }
};
