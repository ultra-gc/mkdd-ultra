// The scene hooks of the cup, stage and character select, which call into several menu files. Included by ultra.c
// after all of them.

// In LAN play the menu and the karts are LAN's own (lan.c), and Z doesn't open the menu there
static void scene_menus_calc()
{
    if (lan_scene)
    {
        set_widescreen();
        widen_ortho();
        return;
    }
    menus_calc(1, &gRaceInfo);
    fit_cpus();
}

static void scene_ultra_hint(J2DOrthoGraph* const ortho)
{
    if (!lan_scene)
    {
        draw_ultra_hint(ortho);
    }
}

VTABLE_HOOK(0x8034B7FC, SceneCourseSelect__calc, course_select_calc_ex)  // its vtable +0x14
void course_select_calc_ex(SceneCourseSelect* scene)
{
    scene_menus_calc();
    course_select_frame(scene);
    SceneCourseSelect__calc(scene);
    course_select_after(scene);
}

VTABLE_HOOK(0x8034B7F8, SceneCourseSelect__draw, course_select_draw_ex)  // its vtable +0x10
void course_select_draw_ex(SceneCourseSelect* scene)
{
    course_background(scene);
    SceneCourseSelect__draw(scene);
    cover_sides(scene->ortho, LEFT_SIDE | RIGHT_SIDE);
    set_menu_background(PAGE_BACKGROUNDS[0]);
    scene_ultra_hint(scene->ortho);
    draw_course_page(scene);
    rules_draw(scene->ortho, cup_pages());
}

VTABLE_HOOK(0x8034B9F4, SceneMapSelect__calc, map_select_calc_ex)  // its vtable +0x14
void map_select_calc_ex(SceneMapSelect* scene)
{
    scene_menus_calc();
    stage_select_frame(scene);
    SceneMapSelect__calc(scene);
    stage_select_after(scene);
}

VTABLE_HOOK(0x8034B9F0, SceneMapSelect__draw, map_select_draw_ex)  // its vtable +0x10
void map_select_draw_ex(SceneMapSelect* scene)
{
    stage_background(scene);
    draw_stage_screen(scene);
    cover_sides(scene->ortho, LEFT_SIDE | RIGHT_SIDE);
    set_menu_background(PAGE_BACKGROUNDS[0]);
    scene_ultra_hint(scene->ortho);
    draw_stage_page(scene);
    rules_draw(scene->ortho, stage_pages());
}

// SceneMenu runs the player count, mode, class and character screens
VTABLE_HOOK(0x8034B778, SceneMenu__calc, scene_menu_calc_ex)  // its vtable +0x14
void scene_menu_calc_ex(SceneMenu* scene)
{
    const int state = scene->state;
    menus_calc(0, 0);
    if (state == MENU_CHARACTER)
    {
        skins_calc(scene);
    }
    mode_rows_frame(scene);
    SceneMenu__calc(scene);
    mode_rows_done(scene);
}

VTABLE_HOOK(0x8034B774, SceneMenu__draw, scene_menu_draw_ex)  // its vtable +0x10
void scene_menu_draw_ex(SceneMenu* scene)
{
    if (scene->state == MENU_CHARACTER)
    {
        hide_skin_tags(scene);
    }
    SceneMenu__draw(scene);
    mode_rows_draw(scene);
    cover_sides(scene->ortho, RIGHT_SIDE);
    const int state = scene->state;
    if (state == MENU_CHARACTER && setting_kart_stats)
    {
        draw_kart_stats(scene, skin_names_shown(scene));
    }
    if (state == MENU_CHARACTER)
    {
        draw_skins(scene);
    }
    draw_skin_hint(scene->ortho);
}

// Runs the skins first, since they may leave a seat out
CALL_HOOK(0x8015A9C8, CharacterSelect3D__calc, preview_calc_ex)  // in SceneMenu::calc
void preview_calc_ex(CharacterSelect3D* const preview)
{
    fit_preview();
    double_seats(preview);
    CharacterSelect3D__calc(preview);
}
