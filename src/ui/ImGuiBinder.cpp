#include "ImGuiBinder.hpp"

#include "ImGuiLayer.hpp"
#include "lua/LuaScript.hpp"
#include "lua/ScriptEngine.hpp"

extern "C" {
#include "lua.h"
#include "lauxlib.h"
}

#include "imgui.h"

#include <algorithm>
#include <cfloat>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>
#include <windows.h>
#include <d3d9.h>

#define STB_IMAGE_IMPLEMENTATION
#include "../../third_party/stb/stb_image.h"

namespace moonloader {

LuaScript* ImGuiBinder::UpvalueScript(lua_State* state)
{
    return static_cast<LuaScript*>(lua_touserdata(state, lua_upvalueindex(1)));
}

void ImGuiBinder::RegisterFunction(lua_State* state, int tableIndex, const char* name,
                                   lua_CFunction function, LuaScript& script)
{
    if (tableIndex < 0 && tableIndex > LUA_REGISTRYINDEX)
        tableIndex = lua_gettop(state) + tableIndex + 1;
    lua_pushstring(state, name);
    lua_pushlightuserdata(state, &script);
    lua_pushcclosure(state, function, 1);
    lua_settable(state, tableIndex);
}

namespace {

struct ImageEntry {
    LPDIRECT3DTEXTURE9 texture = nullptr;
    int width = 0;
    int height = 0;
};

struct PendingImageRelease {
    LPDIRECT3DTEXTURE9 texture = nullptr;
    int frame = 0;
};

std::unordered_map<int, ImageEntry> g_images;
std::vector<PendingImageRelease> g_pendingImageReleases;
std::vector<ImFont*> g_fonts;
int g_nextImageId = 1;

void FlushPendingImageReleases()
{
    int frame = ImGui::GetFrameCount();
    for (auto it = g_pendingImageReleases.begin(); it != g_pendingImageReleases.end();) {
        if (it->frame < frame) {
            if (it->texture) it->texture->Release();
            it = g_pendingImageReleases.erase(it);
        } else {
            ++it;
        }
    }
}

ImageEntry* FindImage(int id)
{
    auto it = g_images.find(id);
    return it == g_images.end() ? nullptr : &it->second;
}

ImVec4 ReadOptionalTint(lua_State* state, int index)
{
    return ImVec4(
        static_cast<float>(luaL_optnumber(state, index, 1.0)),
        static_cast<float>(luaL_optnumber(state, index + 1, 1.0)),
        static_cast<float>(luaL_optnumber(state, index + 2, 1.0)),
        static_cast<float>(luaL_optnumber(state, index + 3, 1.0)));
}

}

void ImGuiBinder::RequireFrame(lua_State* state)
{
    if (!ImGuiLayer::IsInFrame()) {
        luaL_error(state, "imgui functions can only be used inside imgui.on_draw callback");
    }
}

void ImGuiBinder::Bind(lua_State* state, LuaScript& script)
{
    lua_newtable(state);
    int table = lua_gettop(state);

    RegisterFunction(state, table, "on_draw", &ImGuiBinder::OnDraw, script);
    RegisterFunction(state, table, "clear_draw", &ImGuiBinder::ClearDraw, script);
    RegisterFunction(state, table, "is_ready", &ImGuiBinder::IsReady, script);
    RegisterFunction(state, table, "set_input_capture", &ImGuiBinder::SetInputCapture, script);
    RegisterFunction(state, table, "begin_window", &ImGuiBinder::BeginWindow, script);
    RegisterFunction(state, table, "end_window", &ImGuiBinder::EndWindow, script);
    RegisterFunction(state, table, "text", &ImGuiBinder::Text, script);
    RegisterFunction(state, table, "text_colored", &ImGuiBinder::TextColored, script);
    RegisterFunction(state, table, "text_wrapped", &ImGuiBinder::TextWrapped, script);
    RegisterFunction(state, table, "bullet", &ImGuiBinder::Bullet, script);
    RegisterFunction(state, table, "bullet_text", &ImGuiBinder::BulletText, script);
    RegisterFunction(state, table, "separator", &ImGuiBinder::Separator, script);
    RegisterFunction(state, table, "spacing", &ImGuiBinder::Spacing, script);
    RegisterFunction(state, table, "new_line", &ImGuiBinder::NewLine, script);
    RegisterFunction(state, table, "same_line", &ImGuiBinder::SameLine, script);
    RegisterFunction(state, table, "button", &ImGuiBinder::Button, script);
    RegisterFunction(state, table, "small_button", &ImGuiBinder::SmallButton, script);
    RegisterFunction(state, table, "checkbox", &ImGuiBinder::Checkbox, script);
    RegisterFunction(state, table, "slider_float", &ImGuiBinder::SliderFloat, script);
    RegisterFunction(state, table, "slider_int", &ImGuiBinder::SliderInt, script);
    RegisterFunction(state, table, "drag_float", &ImGuiBinder::DragFloat, script);
    RegisterFunction(state, table, "drag_int", &ImGuiBinder::DragInt, script);
    RegisterFunction(state, table, "input_text", &ImGuiBinder::InputText, script);
    RegisterFunction(state, table, "input_multiline", &ImGuiBinder::InputMultiline, script);
    RegisterFunction(state, table, "input_int", &ImGuiBinder::InputInt, script);
    RegisterFunction(state, table, "input_float", &ImGuiBinder::InputFloat, script);
    RegisterFunction(state, table, "combo", &ImGuiBinder::Combo, script);
    RegisterFunction(state, table, "progress_bar", &ImGuiBinder::ProgressBar, script);
    RegisterFunction(state, table, "collapsing_header", &ImGuiBinder::CollapsingHeader, script);
    RegisterFunction(state, table, "tree_node", &ImGuiBinder::TreeNode, script);
    RegisterFunction(state, table, "tree_pop", &ImGuiBinder::TreePop, script);
    RegisterFunction(state, table, "begin_child", &ImGuiBinder::BeginChild, script);
    RegisterFunction(state, table, "end_child", &ImGuiBinder::EndChild, script);
    RegisterFunction(state, table, "begin_tab_bar", &ImGuiBinder::BeginTabBar, script);
    RegisterFunction(state, table, "end_tab_bar", &ImGuiBinder::EndTabBar, script);
    RegisterFunction(state, table, "begin_tab_item", &ImGuiBinder::BeginTabItem, script);
    RegisterFunction(state, table, "end_tab_item", &ImGuiBinder::EndTabItem, script);
    RegisterFunction(state, table, "begin_group", &ImGuiBinder::BeginGroup, script);
    RegisterFunction(state, table, "end_group", &ImGuiBinder::EndGroup, script);
    RegisterFunction(state, table, "set_next_window_pos", &ImGuiBinder::SetNextWindowPos, script);
    RegisterFunction(state, table, "set_next_window_size", &ImGuiBinder::SetNextWindowSize, script);
    RegisterFunction(state, table, "set_next_window_collapsed", &ImGuiBinder::SetNextWindowCollapsed, script);
    RegisterFunction(state, table, "get_window_pos", &ImGuiBinder::GetWindowPos, script);
    RegisterFunction(state, table, "get_window_size", &ImGuiBinder::GetWindowSize, script);
    RegisterFunction(state, table, "get_content_region_avail", &ImGuiBinder::GetContentRegionAvail, script);
    RegisterFunction(state, table, "get_cursor_pos", &ImGuiBinder::GetCursorPos, script);
    RegisterFunction(state, table, "set_cursor_pos", &ImGuiBinder::SetCursorPos, script);
    RegisterFunction(state, table, "dummy", &ImGuiBinder::Dummy, script);
    RegisterFunction(state, table, "is_item_active", &ImGuiBinder::IsItemActive, script);
    RegisterFunction(state, table, "is_window_collapsed", &ImGuiBinder::IsWindowCollapsed, script);
    RegisterFunction(state, table, "calc_text_size", &ImGuiBinder::CalcTextSize, script);
    RegisterFunction(state, table, "is_item_hovered", &ImGuiBinder::IsItemHovered, script);
    RegisterFunction(state, table, "is_item_clicked", &ImGuiBinder::IsItemClicked, script);
    RegisterFunction(state, table, "color_edit3", &ImGuiBinder::ColorEdit3, script);
    RegisterFunction(state, table, "push_item_width", &ImGuiBinder::PushItemWidth, script);
    RegisterFunction(state, table, "pop_item_width", &ImGuiBinder::PopItemWidth, script);
    RegisterFunction(state, table, "get_io", &ImGuiBinder::GetIO, script);
    RegisterFunction(state, table, "load_image", &ImGuiBinder::LoadTexture, script);
    RegisterFunction(state, table, "free_image", &ImGuiBinder::FreeTexture, script);
    RegisterFunction(state, table, "image", &ImGuiBinder::Image, script);
    RegisterFunction(state, table, "draw_image", &ImGuiBinder::DrawImage, script);
    RegisterFunction(state, table, "load_font", &ImGuiBinder::LoadFont, script);
    RegisterFunction(state, table, "push_font", &ImGuiBinder::PushFont, script);
    RegisterFunction(state, table, "pop_font", &ImGuiBinder::PopFont, script);
    RegisterFunction(state, table, "draw_line", &ImGuiBinder::DrawLine, script);
    RegisterFunction(state, table, "draw_rect", &ImGuiBinder::DrawRect, script);
    RegisterFunction(state, table, "draw_rect_filled", &ImGuiBinder::DrawRectFilled, script);
    RegisterFunction(state, table, "draw_circle", &ImGuiBinder::DrawCircle, script);
    RegisterFunction(state, table, "draw_circle_filled", &ImGuiBinder::DrawCircleFilled, script);
    RegisterFunction(state, table, "draw_text", &ImGuiBinder::DrawLabel, script);
    RegisterFunction(state, table, "draw_text_centered", &ImGuiBinder::DrawLabelCentered, script);
    RegisterFunction(state, table, "draw_triangle", &ImGuiBinder::DrawTriangle, script);
    RegisterFunction(state, table, "draw_triangle_filled", &ImGuiBinder::DrawTriangleFilled, script);
    RegisterFunction(state, table, "draw_quad_filled", &ImGuiBinder::DrawQuadFilled, script);
    RegisterFunction(state, table, "draw_rect_filled_gradient", &ImGuiBinder::DrawRectFilledGradient, script);
    RegisterFunction(state, table, "draw_polyline", &ImGuiBinder::DrawPolyline, script);
    RegisterFunction(state, table, "draw_convex_poly_filled", &ImGuiBinder::DrawConvexPolyFilled, script);
    RegisterFunction(state, table, "draw_ngon", &ImGuiBinder::DrawNgon, script);
    RegisterFunction(state, table, "draw_ngon_filled", &ImGuiBinder::DrawNgonFilled, script);
    RegisterFunction(state, table, "draw_ellipse", &ImGuiBinder::DrawEllipse, script);
    RegisterFunction(state, table, "draw_ellipse_filled", &ImGuiBinder::DrawEllipseFilled, script);
    RegisterFunction(state, table, "draw_arc", &ImGuiBinder::DrawArc, script);
    RegisterFunction(state, table, "draw_bezier_cubic", &ImGuiBinder::DrawBezierCubic, script);
    RegisterFunction(state, table, "draw_bezier_quadratic", &ImGuiBinder::DrawBezierQuadratic, script);
    RegisterFunction(state, table, "push_clip_rect", &ImGuiBinder::PushClipRect, script);
    RegisterFunction(state, table, "pop_clip_rect", &ImGuiBinder::PopClipRect, script);
    RegisterFunction(state, table, "measure_text", &ImGuiBinder::MeasureText, script);

    // Window flags and condition constants.
    lua_newtable(state);
    int flags = lua_gettop(state);
    auto setFlag = [&](const char* name, int value) {
        lua_pushinteger(state, value);
        lua_setfield(state, flags, name);
    };
    setFlag("no_title_bar", ImGuiWindowFlags_NoTitleBar);
    setFlag("no_resize", ImGuiWindowFlags_NoResize);
    setFlag("no_move", ImGuiWindowFlags_NoMove);
    setFlag("no_scrollbar", ImGuiWindowFlags_NoScrollbar);
    setFlag("no_scroll_with_mouse", ImGuiWindowFlags_NoScrollWithMouse);
    setFlag("no_collapse", ImGuiWindowFlags_NoCollapse);
    setFlag("always_auto_resize", ImGuiWindowFlags_AlwaysAutoResize);
    setFlag("no_background", ImGuiWindowFlags_NoBackground);
    setFlag("no_saved_settings", ImGuiWindowFlags_NoSavedSettings);
    setFlag("menu_bar", ImGuiWindowFlags_MenuBar);
    setFlag("horizontal_scrollbar", ImGuiWindowFlags_HorizontalScrollbar);
    setFlag("no_focus_on_appearing", ImGuiWindowFlags_NoFocusOnAppearing);
    setFlag("no_bring_to_front", ImGuiWindowFlags_NoBringToFrontOnFocus);
    setFlag("always_vertical_scrollbar", ImGuiWindowFlags_AlwaysVerticalScrollbar);
    setFlag("always_horizontal_scrollbar", ImGuiWindowFlags_AlwaysHorizontalScrollbar);
    setFlag("no_nav", ImGuiWindowFlags_NoNav);
    setFlag("no_nav_inputs", ImGuiWindowFlags_NoNavInputs);
    setFlag("no_nav_focus", ImGuiWindowFlags_NoNavFocus);
    lua_setfield(state, table, "window_flags");

    lua_newtable(state);
    int cond = lua_gettop(state);
    auto setCond = [&](const char* name, int value) {
        lua_pushinteger(state, value);
        lua_setfield(state, cond, name);
    };
    setCond("none", 0);
    setCond("always", ImGuiCond_Always);
    setCond("once", ImGuiCond_Once);
    setCond("first_use_ever", ImGuiCond_FirstUseEver);
    setCond("appearing", ImGuiCond_Appearing);
    lua_setfield(state, table, "cond");

    lua_setglobal(state, "imgui");
    (void)script;
}

int ImGuiBinder::OnDraw(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    if (!script) return 0;
    luaL_checktype(state, 1, LUA_TFUNCTION);
    script->AddImGuiCallback(state, 1);
    return 0;
}

int ImGuiBinder::ClearDraw(lua_State* state)
{
    LuaScript* script = UpvalueScript(state);
    if (script) script->ClearImGuiCallbacks();
    return 0;
}

int ImGuiBinder::IsReady(lua_State* state)
{
    lua_pushboolean(state, ImGuiLayer::IsAvailable() ? 1 : 0);
    return 1;
}

int ImGuiBinder::SetInputCapture(lua_State* state)
{
    ImGuiLayer::SetScriptCapture(lua_toboolean(state, 1) != 0);
    return 0;
}

int ImGuiBinder::BeginWindow(lua_State* state)
{
    RequireFrame(state);
    const char* title = luaL_checkstring(state, 1);
    int flags = static_cast<int>(luaL_optinteger(state, 2, 0));
    bool visible = ImGui::Begin(title, nullptr, flags);
    lua_pushboolean(state, visible ? 1 : 0);
    return 1;
}

int ImGuiBinder::EndWindow(lua_State* state)
{
    RequireFrame(state);
    ImGui::End();
    return 0;
}

int ImGuiBinder::Text(lua_State* state)
{
    RequireFrame(state);
    ImGui::TextUnformatted(luaL_optstring(state, 1, ""));
    return 0;
}

int ImGuiBinder::TextColored(lua_State* state)
{
    RequireFrame(state);
    const char* text = luaL_optstring(state, 1, "");
    ImVec4 color(static_cast<float>(luaL_optnumber(state, 2, 1.0)),
                 static_cast<float>(luaL_optnumber(state, 3, 1.0)),
                 static_cast<float>(luaL_optnumber(state, 4, 1.0)),
                 static_cast<float>(luaL_optnumber(state, 5, 1.0)));
    ImGui::TextColored(color, "%s", text);
    return 0;
}

int ImGuiBinder::TextWrapped(lua_State* state)
{
    RequireFrame(state);
    ImGui::TextWrapped("%s", luaL_optstring(state, 1, ""));
    return 0;
}

int ImGuiBinder::Bullet(lua_State* state) { RequireFrame(state); ImGui::Bullet(); return 0; }

int ImGuiBinder::BulletText(lua_State* state)
{
    RequireFrame(state);
    ImGui::BulletText("%s", luaL_optstring(state, 1, ""));
    return 0;
}

int ImGuiBinder::Separator(lua_State* state) { RequireFrame(state); ImGui::Separator(); return 0; }
int ImGuiBinder::Spacing(lua_State* state) { RequireFrame(state); ImGui::Spacing(); return 0; }
int ImGuiBinder::NewLine(lua_State* state) { RequireFrame(state); ImGui::NewLine(); return 0; }

int ImGuiBinder::SameLine(lua_State* state)
{
    RequireFrame(state);
    if (lua_gettop(state) >= 1)
        ImGui::SameLine(static_cast<float>(luaL_checknumber(state, 1)));
    else
        ImGui::SameLine();
    return 0;
}

int ImGuiBinder::Button(lua_State* state)
{
    RequireFrame(state);
    lua_pushboolean(state, ImGui::Button(luaL_checkstring(state, 1)) ? 1 : 0);
    return 1;
}

int ImGuiBinder::SmallButton(lua_State* state)
{
    RequireFrame(state);
    lua_pushboolean(state, ImGui::SmallButton(luaL_checkstring(state, 1)) ? 1 : 0);
    return 1;
}

int ImGuiBinder::Checkbox(lua_State* state)
{
    RequireFrame(state);
    const char* label = luaL_checkstring(state, 1);
    bool value = lua_toboolean(state, 2) != 0;
    bool changed = ImGui::Checkbox(label, &value);
    lua_pushboolean(state, value ? 1 : 0);
    lua_pushboolean(state, changed ? 1 : 0);
    return 2;
}

int ImGuiBinder::SliderFloat(lua_State* state)
{
    RequireFrame(state);
    const char* label = luaL_checkstring(state, 1);
    float value = static_cast<float>(luaL_checknumber(state, 2));
    float minValue = static_cast<float>(luaL_checknumber(state, 3));
    float maxValue = static_cast<float>(luaL_checknumber(state, 4));
    const char* format = luaL_optstring(state, 5, "%.3f");
    bool changed = ImGui::SliderFloat(label, &value, minValue, maxValue, format);
    lua_pushnumber(state, value);
    lua_pushboolean(state, changed ? 1 : 0);
    return 2;
}

int ImGuiBinder::SliderInt(lua_State* state)
{
    RequireFrame(state);
    const char* label = luaL_checkstring(state, 1);
    int value = static_cast<int>(luaL_checkinteger(state, 2));
    int minValue = static_cast<int>(luaL_checkinteger(state, 3));
    int maxValue = static_cast<int>(luaL_checkinteger(state, 4));
    bool changed = ImGui::SliderInt(label, &value, minValue, maxValue);
    lua_pushinteger(state, value);
    lua_pushboolean(state, changed ? 1 : 0);
    return 2;
}

int ImGuiBinder::DragFloat(lua_State* state)
{
    RequireFrame(state);
    const char* label = luaL_checkstring(state, 1);
    float value = static_cast<float>(luaL_checknumber(state, 2));
    float speed = static_cast<float>(luaL_optnumber(state, 3, 1.0));
    float minValue = static_cast<float>(luaL_optnumber(state, 4, 0.0));
    float maxValue = static_cast<float>(luaL_optnumber(state, 5, 0.0));
    bool changed = ImGui::DragFloat(label, &value, speed, minValue, maxValue);
    lua_pushnumber(state, value);
    lua_pushboolean(state, changed ? 1 : 0);
    return 2;
}

int ImGuiBinder::DragInt(lua_State* state)
{
    RequireFrame(state);
    const char* label = luaL_checkstring(state, 1);
    int value = static_cast<int>(luaL_checkinteger(state, 2));
    float speed = static_cast<float>(luaL_optnumber(state, 3, 1.0));
    int minValue = static_cast<int>(luaL_optinteger(state, 4, 0));
    int maxValue = static_cast<int>(luaL_optinteger(state, 5, 0));
    bool changed = ImGui::DragInt(label, &value, speed, minValue, maxValue);
    lua_pushinteger(state, value);
    lua_pushboolean(state, changed ? 1 : 0);
    return 2;
}

namespace {

void PushTextInputResult(lua_State* state, const char* buffer, bool changed)
{
    lua_pushstring(state, buffer);
    lua_pushboolean(state, changed ? 1 : 0);
}

} // namespace

int ImGuiBinder::InputText(lua_State* state)
{
    RequireFrame(state);
    const char* label = luaL_checkstring(state, 1);
    std::string current = luaL_optstring(state, 2, "");
    int maxLength = static_cast<int>(luaL_optinteger(state, 3, 256));
    maxLength = std::clamp(maxLength, 1, 4096);
    std::vector<char> buffer(static_cast<size_t>(maxLength) + 1, '\0');
    std::memcpy(buffer.data(), current.data(), std::min(current.size(), static_cast<size_t>(maxLength)));
    bool changed = ImGui::InputText(label, buffer.data(), buffer.size());
    PushTextInputResult(state, buffer.data(), changed);
    return 2;
}

int ImGuiBinder::InputMultiline(lua_State* state)
{
    RequireFrame(state);
    const char* label = luaL_checkstring(state, 1);
    std::string current = luaL_optstring(state, 2, "");
    int maxLength = static_cast<int>(luaL_optinteger(state, 3, 1024));
    maxLength = std::clamp(maxLength, 1, 8192);
    float width = static_cast<float>(luaL_optnumber(state, 4, 0.0));
    float height = static_cast<float>(luaL_optnumber(state, 5, 0.0));
    std::vector<char> buffer(static_cast<size_t>(maxLength) + 1, '\0');
    std::memcpy(buffer.data(), current.data(), std::min(current.size(), static_cast<size_t>(maxLength)));
    bool changed = ImGui::InputTextMultiline(label, buffer.data(), buffer.size(), ImVec2(width, height));
    PushTextInputResult(state, buffer.data(), changed);
    return 2;
}

int ImGuiBinder::InputInt(lua_State* state)
{
    RequireFrame(state);
    int value = static_cast<int>(luaL_checkinteger(state, 2));
    bool changed = ImGui::InputInt(luaL_checkstring(state, 1), &value);
    lua_pushinteger(state, value);
    lua_pushboolean(state, changed ? 1 : 0);
    return 2;
}

int ImGuiBinder::InputFloat(lua_State* state)
{
    RequireFrame(state);
    float value = static_cast<float>(luaL_checknumber(state, 2));
    bool changed = ImGui::InputFloat(luaL_checkstring(state, 1), &value);
    lua_pushnumber(state, value);
    lua_pushboolean(state, changed ? 1 : 0);
    return 2;
}

int ImGuiBinder::Combo(lua_State* state)
{
    RequireFrame(state);
    const char* label = luaL_checkstring(state, 1);
    int current = static_cast<int>(luaL_optinteger(state, 2, 1));
    luaL_checktype(state, 3, LUA_TTABLE);

    int itemCount = static_cast<int>(lua_objlen(state, 3));
    if (itemCount <= 0) {
        lua_pushinteger(state, current);
        return 1;
    }
    if (current < 1) current = 1;
    if (current > itemCount) current = itemCount;

    lua_rawgeti(state, 3, current);
    const char* preview = lua_tostring(state, -1);
    if (!preview) preview = "";
    int result = current;
    if (ImGui::BeginCombo(label, preview)) {
        for (int i = 1; i <= itemCount; ++i) {
            lua_rawgeti(state, 3, i);
            const char* item = lua_tostring(state, -1);
            if (!item) item = "";
            bool selected = (i == current);
            if (ImGui::Selectable(item, selected)) result = i;
            if (selected) ImGui::SetItemDefaultFocus();
            lua_pop(state, 1);
        }
        ImGui::EndCombo();
    }
    lua_pop(state, 1);
    lua_pushinteger(state, result);
    return 1;
}

int ImGuiBinder::ProgressBar(lua_State* state)
{
    RequireFrame(state);
    float fraction = static_cast<float>(luaL_checknumber(state, 1));
    float width = static_cast<float>(luaL_optnumber(state, 2, -FLT_MIN));
    float height = static_cast<float>(luaL_optnumber(state, 3, 0.0));
    const char* overlay = lua_isstring(state, 4) ? lua_tostring(state, 4) : nullptr;
    ImGui::ProgressBar(fraction, ImVec2(width, height), overlay);
    return 0;
}

int ImGuiBinder::CollapsingHeader(lua_State* state)
{
    RequireFrame(state);
    lua_pushboolean(state, ImGui::CollapsingHeader(luaL_checkstring(state, 1)) ? 1 : 0);
    return 1;
}

int ImGuiBinder::TreeNode(lua_State* state)
{
    RequireFrame(state);
    lua_pushboolean(state, ImGui::TreeNode(luaL_checkstring(state, 1)) ? 1 : 0);
    return 1;
}

int ImGuiBinder::TreePop(lua_State* state) { RequireFrame(state); ImGui::TreePop(); return 0; }

int ImGuiBinder::BeginChild(lua_State* state)
{
    RequireFrame(state);
    const char* id = luaL_checkstring(state, 1);
    float width = static_cast<float>(luaL_optnumber(state, 2, 0.0));
    float height = static_cast<float>(luaL_optnumber(state, 3, 0.0));
    bool border = lua_toboolean(state, 4) != 0;
    bool visible = ImGui::BeginChild(id, ImVec2(width, height),
                                     border ? ImGuiChildFlags_Borders : ImGuiChildFlags_None, 0);
    lua_pushboolean(state, visible ? 1 : 0);
    return 1;
}

int ImGuiBinder::EndChild(lua_State* state) { RequireFrame(state); ImGui::EndChild(); return 0; }

int ImGuiBinder::BeginTabBar(lua_State* state)
{
    RequireFrame(state);
    lua_pushboolean(state, ImGui::BeginTabBar(luaL_checkstring(state, 1)) ? 1 : 0);
    return 1;
}

int ImGuiBinder::EndTabBar(lua_State* state) { RequireFrame(state); ImGui::EndTabBar(); return 0; }

int ImGuiBinder::BeginTabItem(lua_State* state)
{
    RequireFrame(state);
    lua_pushboolean(state, ImGui::BeginTabItem(luaL_checkstring(state, 1)) ? 1 : 0);
    return 1;
}

int ImGuiBinder::EndTabItem(lua_State* state) { RequireFrame(state); ImGui::EndTabItem(); return 0; }
int ImGuiBinder::BeginGroup(lua_State* state) { RequireFrame(state); ImGui::BeginGroup(); return 0; }
int ImGuiBinder::EndGroup(lua_State* state) { RequireFrame(state); ImGui::EndGroup(); return 0; }

int ImGuiBinder::SetNextWindowPos(lua_State* state)
{
    RequireFrame(state);
    float x = static_cast<float>(luaL_checknumber(state, 1));
    float y = static_cast<float>(luaL_checknumber(state, 2));
    int condition = static_cast<int>(luaL_optinteger(state, 3, 0));
    ImGui::SetNextWindowPos(ImVec2(x, y), condition);
    return 0;
}

int ImGuiBinder::SetNextWindowSize(lua_State* state)
{
    RequireFrame(state);
    float width = static_cast<float>(luaL_checknumber(state, 1));
    float height = static_cast<float>(luaL_checknumber(state, 2));
    int condition = static_cast<int>(luaL_optinteger(state, 3, 0));
    ImGui::SetNextWindowSize(ImVec2(width, height), condition);
    return 0;
}

int ImGuiBinder::SetNextWindowCollapsed(lua_State* state)
{
    RequireFrame(state);
    bool collapsed = lua_toboolean(state, 1) != 0;
    int condition = static_cast<int>(luaL_optinteger(state, 2, 0));
    ImGui::SetNextWindowCollapsed(collapsed, condition);
    return 0;
}

int ImGuiBinder::GetWindowPos(lua_State* state)
{
    RequireFrame(state);
    ImVec2 pos = ImGui::GetWindowPos();
    lua_pushnumber(state, pos.x);
    lua_pushnumber(state, pos.y);
    return 2;
}

int ImGuiBinder::GetWindowSize(lua_State* state)
{
    RequireFrame(state);
    ImVec2 size = ImGui::GetWindowSize();
    lua_pushnumber(state, size.x);
    lua_pushnumber(state, size.y);
    return 2;
}

int ImGuiBinder::GetContentRegionAvail(lua_State* state)
{
    RequireFrame(state);
    ImVec2 avail = ImGui::GetContentRegionAvail();
    lua_pushnumber(state, avail.x);
    lua_pushnumber(state, avail.y);
    return 2;
}

int ImGuiBinder::GetCursorPos(lua_State* state)
{
    RequireFrame(state);
    ImVec2 pos = ImGui::GetCursorPos();
    lua_pushnumber(state, pos.x);
    lua_pushnumber(state, pos.y);
    return 2;
}

int ImGuiBinder::SetCursorPos(lua_State* state)
{
    RequireFrame(state);
    ImGui::SetCursorPos(ImVec2(static_cast<float>(luaL_checknumber(state, 1)),
                               static_cast<float>(luaL_checknumber(state, 2))));
    return 0;
}

int ImGuiBinder::Dummy(lua_State* state)
{
    RequireFrame(state);
    ImGui::Dummy(ImVec2(static_cast<float>(luaL_checknumber(state, 1)),
                        static_cast<float>(luaL_checknumber(state, 2))));
    return 0;
}

int ImGuiBinder::IsItemActive(lua_State* state)
{
    RequireFrame(state);
    lua_pushboolean(state, ImGui::IsItemActive() ? 1 : 0);
    return 1;
}

int ImGuiBinder::IsWindowCollapsed(lua_State* state)
{
    RequireFrame(state);
    lua_pushboolean(state, ImGui::IsWindowCollapsed() ? 1 : 0);
    return 1;
}

int ImGuiBinder::CalcTextSize(lua_State* state)
{
    RequireFrame(state);
    ImVec2 size = ImGui::CalcTextSize(luaL_checkstring(state, 1));
    lua_pushnumber(state, size.x);
    lua_pushnumber(state, size.y);
    return 2;
}

int ImGuiBinder::IsItemHovered(lua_State* state)
{
    RequireFrame(state);
    lua_pushboolean(state, ImGui::IsItemHovered() ? 1 : 0);
    return 1;
}

int ImGuiBinder::IsItemClicked(lua_State* state)
{
    RequireFrame(state);
    int button = static_cast<int>(luaL_optinteger(state, 1, 0));
    lua_pushboolean(state, ImGui::IsItemClicked(button) ? 1 : 0);
    return 1;
}

int ImGuiBinder::ColorEdit3(lua_State* state)
{
    RequireFrame(state);
    const char* label = luaL_checkstring(state, 1);
    float color[3] = {
        static_cast<float>(luaL_optnumber(state, 2, 1.0)),
        static_cast<float>(luaL_optnumber(state, 3, 1.0)),
        static_cast<float>(luaL_optnumber(state, 4, 1.0))
    };
    bool changed = ImGui::ColorEdit3(label, color);
    lua_pushnumber(state, color[0]);
    lua_pushnumber(state, color[1]);
    lua_pushnumber(state, color[2]);
    lua_pushboolean(state, changed ? 1 : 0);
    return 4;
}

int ImGuiBinder::PushItemWidth(lua_State* state)
{
    RequireFrame(state);
    ImGui::PushItemWidth(static_cast<float>(luaL_checknumber(state, 1)));
    return 0;
}

int ImGuiBinder::PopItemWidth(lua_State* state) { RequireFrame(state); ImGui::PopItemWidth(); return 0; }

int ImGuiBinder::GetIO(lua_State* state)
{
    RequireFrame(state);
    ImGuiIO& io = ImGui::GetIO();
    lua_newtable(state);
    int table = lua_gettop(state);

    lua_newtable(state);
    lua_pushnumber(state, io.MousePos.x); lua_rawseti(state, -2, 1);
    lua_pushnumber(state, io.MousePos.y); lua_rawseti(state, -2, 2);
    lua_setfield(state, table, "mouse_pos");

    lua_newtable(state);
    lua_pushboolean(state, io.MouseDown[0] ? 1 : 0); lua_setfield(state, -2, "left");
    lua_pushboolean(state, io.MouseDown[1] ? 1 : 0); lua_setfield(state, -2, "right");
    lua_pushboolean(state, io.MouseDown[2] ? 1 : 0); lua_setfield(state, -2, "middle");
    lua_setfield(state, table, "mouse_down");

    lua_newtable(state);
    lua_pushboolean(state, ImGui::IsMouseClicked(ImGuiMouseButton_Left) ? 1 : 0); lua_setfield(state, -2, "left");
    lua_pushboolean(state, ImGui::IsMouseClicked(ImGuiMouseButton_Right) ? 1 : 0); lua_setfield(state, -2, "right");
    lua_pushboolean(state, ImGui::IsMouseClicked(ImGuiMouseButton_Middle) ? 1 : 0); lua_setfield(state, -2, "middle");
    lua_setfield(state, table, "mouse_clicked");

    lua_newtable(state);
    lua_pushboolean(state, ImGui::IsMouseReleased(ImGuiMouseButton_Left) ? 1 : 0); lua_setfield(state, -2, "left");
    lua_pushboolean(state, ImGui::IsMouseReleased(ImGuiMouseButton_Right) ? 1 : 0); lua_setfield(state, -2, "right");
    lua_pushboolean(state, ImGui::IsMouseReleased(ImGuiMouseButton_Middle) ? 1 : 0); lua_setfield(state, -2, "middle");
    lua_setfield(state, table, "mouse_released");

    lua_pushnumber(state, io.MouseWheel); lua_setfield(state, table, "mouse_wheel");
    lua_pushnumber(state, io.DeltaTime); lua_setfield(state, table, "delta_time");
    lua_pushboolean(state, io.WantCaptureMouse ? 1 : 0); lua_setfield(state, table, "want_capture_mouse");
    lua_pushboolean(state, io.WantCaptureKeyboard ? 1 : 0); lua_setfield(state, table, "want_capture_keyboard");

    lua_newtable(state);
    lua_pushnumber(state, io.DisplaySize.x); lua_rawseti(state, -2, 1);
    lua_pushnumber(state, io.DisplaySize.y); lua_rawseti(state, -2, 2);
    lua_setfield(state, table, "display_size");

    return 1;
}


int ImGuiBinder::LoadTexture(lua_State* state)
{
    RequireFrame(state);
    FlushPendingImageReleases();
    const char* path = luaL_checkstring(state, 1);
    IDirect3DDevice9* device = static_cast<IDirect3DDevice9*>(ImGuiLayer::DeviceHandle());
    if (!device) {
        lua_pushnil(state);
        lua_pushliteral(state, "D3D9 device is not available");
        return 2;
    }
    int width = 0, height = 0, channels = 0;
    stbi_uc* pixels = stbi_load(path, &width, &height, &channels, 4);
    if (!pixels || width <= 0 || height <= 0) {
        if (pixels) stbi_image_free(pixels);
        lua_pushnil(state);
        lua_pushstring(state, stbi_failure_reason() ? stbi_failure_reason() : "cannot load image");
        return 2;
    }
    LPDIRECT3DTEXTURE9 texture = nullptr;
    HRESULT hr = device->CreateTexture(static_cast<UINT>(width), static_cast<UINT>(height), 1, 0,
                                       D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &texture, nullptr);
    if (FAILED(hr) || !texture) {
        stbi_image_free(pixels);
        lua_pushnil(state);
        lua_pushliteral(state, "CreateTexture failed");
        return 2;
    }
    D3DLOCKED_RECT locked{};
    if (FAILED(texture->LockRect(0, &locked, nullptr, 0))) {
        texture->Release();
        stbi_image_free(pixels);
        lua_pushnil(state);
        lua_pushliteral(state, "LockRect failed");
        return 2;
    }
    for (int y = 0; y < height; ++y) {
        const uint8_t* src = pixels + static_cast<size_t>(y) * width * 4;
        uint8_t* dst = static_cast<uint8_t*>(locked.pBits) + static_cast<size_t>(y) * locked.Pitch;
        for (int x = 0; x < width; ++x) {
            dst[x * 4 + 0] = src[x * 4 + 2];
            dst[x * 4 + 1] = src[x * 4 + 1];
            dst[x * 4 + 2] = src[x * 4 + 0];
            dst[x * 4 + 3] = src[x * 4 + 3];
        }
    }
    texture->UnlockRect(0);
    stbi_image_free(pixels);

    int id = g_nextImageId++;
    g_images[id] = ImageEntry{ texture, width, height };
    lua_pushinteger(state, id);
    lua_pushinteger(state, width);
    lua_pushinteger(state, height);
    return 3;
}

int ImGuiBinder::FreeTexture(lua_State* state)
{
    RequireFrame(state);
    FlushPendingImageReleases();
    int id = static_cast<int>(luaL_checkinteger(state, 1));
    auto it = g_images.find(id);
    if (it == g_images.end()) {
        lua_pushboolean(state, 0);
        return 1;
    }
    g_pendingImageReleases.push_back(PendingImageRelease{ it->second.texture, ImGui::GetFrameCount() });
    g_images.erase(it);
    lua_pushboolean(state, 1);
    return 1;
}

int ImGuiBinder::Image(lua_State* state)
{
    RequireFrame(state);
    FlushPendingImageReleases();
    int id = static_cast<int>(luaL_checkinteger(state, 1));
    float width = static_cast<float>(luaL_checknumber(state, 2));
    float height = static_cast<float>(luaL_checknumber(state, 3));
    ImageEntry* entry = FindImage(id);
    if (!entry) {
        lua_pushboolean(state, 0);
        return 1;
    }
    ImVec4 tint = ReadOptionalTint(state, 4);
    ImGui::ImageWithBg(ImTextureRef(static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(entry->texture))),
                       ImVec2(width, height), ImVec2(0, 0), ImVec2(1, 1), ImVec4(0, 0, 0, 0), tint);
    lua_pushboolean(state, 1);
    return 1;
}

int ImGuiBinder::DrawImage(lua_State* state)
{
    RequireFrame(state);
    FlushPendingImageReleases();
    int id = static_cast<int>(luaL_checkinteger(state, 1));
    float x = static_cast<float>(luaL_checknumber(state, 2));
    float y = static_cast<float>(luaL_checknumber(state, 3));
    float width = static_cast<float>(luaL_checknumber(state, 4));
    float height = static_cast<float>(luaL_checknumber(state, 5));
    ImageEntry* entry = FindImage(id);
    if (!entry) {
        lua_pushboolean(state, 0);
        return 1;
    }
    ImVec4 tint = ReadOptionalTint(state, 6);
    ImGui::GetForegroundDrawList()->AddImage(
        ImTextureRef(static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(entry->texture))),
        ImVec2(x, y), ImVec2(x + width, y + height), ImVec2(0, 0), ImVec2(1, 1),
        ImGui::ColorConvertFloat4ToU32(tint));
    lua_pushboolean(state, 1);
    return 1;
}

int ImGuiBinder::LoadFont(lua_State* state)
{
    RequireFrame(state);
    FlushPendingImageReleases();
    const char* path = luaL_checkstring(state, 1);
    float size = static_cast<float>(luaL_optnumber(state, 2, 16.0));
    if (size < 6.0f) size = 6.0f;
    if (size > 96.0f) size = 96.0f;
    DWORD attributes = GetFileAttributesA(path);
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY)) {
        lua_pushnil(state);
        lua_pushliteral(state, "font file not found");
        return 2;
    }
    ImFont* font = ImGui::GetIO().Fonts->AddFontFromFileTTF(path, size);
    if (!font) {
        lua_pushnil(state);
        lua_pushliteral(state, "cannot load font");
        return 2;
    }
    g_fonts.push_back(font);
    lua_pushinteger(state, static_cast<lua_Integer>(g_fonts.size()));
    return 1;
}

int ImGuiBinder::PushFont(lua_State* state)
{
    RequireFrame(state);
    int id = static_cast<int>(luaL_checkinteger(state, 1));
    if (id < 1 || static_cast<size_t>(id) > g_fonts.size() || !g_fonts[static_cast<size_t>(id - 1)]) {
        lua_pushboolean(state, 0);
        return 1;
    }
    ImGui::PushFont(g_fonts[static_cast<size_t>(id - 1)]);
    lua_pushboolean(state, 1);
    return 1;
}

int ImGuiBinder::PopFont(lua_State* state)
{
    RequireFrame(state);
    ImGui::PopFont();
    return 0;
}

namespace {
ImU32 ReadDrawColor(lua_State* state, int index)
{
    float r = static_cast<float>(luaL_optnumber(state, index, 1.0));
    float g = static_cast<float>(luaL_optnumber(state, index + 1, 1.0));
    float b = static_cast<float>(luaL_optnumber(state, index + 2, 1.0));
    float a = static_cast<float>(luaL_optnumber(state, index + 3, 1.0));
    return ImGui::ColorConvertFloat4ToU32(ImVec4(r, g, b, a));
}
}

int ImGuiBinder::DrawLine(lua_State* state)
{
    RequireFrame(state);
    float x1 = static_cast<float>(luaL_checknumber(state, 1));
    float y1 = static_cast<float>(luaL_checknumber(state, 2));
    float x2 = static_cast<float>(luaL_checknumber(state, 3));
    float y2 = static_cast<float>(luaL_checknumber(state, 4));
    ImU32 col = ReadDrawColor(state, 5);
    float thickness = static_cast<float>(luaL_optnumber(state, 9, 1.0));
    ImGui::GetForegroundDrawList()->AddLine(ImVec2(x1, y1), ImVec2(x2, y2), col, thickness);
    return 0;
}

int ImGuiBinder::DrawRect(lua_State* state)
{
    RequireFrame(state);
    float x = static_cast<float>(luaL_checknumber(state, 1));
    float y = static_cast<float>(luaL_checknumber(state, 2));
    float w = static_cast<float>(luaL_checknumber(state, 3));
    float h = static_cast<float>(luaL_checknumber(state, 4));
    ImU32 col = ReadDrawColor(state, 5);
    float thickness = static_cast<float>(luaL_optnumber(state, 9, 1.0));
    float rounding = static_cast<float>(luaL_optnumber(state, 10, 0.0));
    ImGui::GetForegroundDrawList()->AddRect(ImVec2(x, y), ImVec2(x + w, y + h), col, rounding, 0, thickness);
    return 0;
}

int ImGuiBinder::DrawRectFilled(lua_State* state)
{
    RequireFrame(state);
    float x = static_cast<float>(luaL_checknumber(state, 1));
    float y = static_cast<float>(luaL_checknumber(state, 2));
    float w = static_cast<float>(luaL_checknumber(state, 3));
    float h = static_cast<float>(luaL_checknumber(state, 4));
    ImU32 col = ReadDrawColor(state, 5);
    float rounding = static_cast<float>(luaL_optnumber(state, 9, 0.0));
    ImGui::GetForegroundDrawList()->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), col, rounding);
    return 0;
}

int ImGuiBinder::DrawCircle(lua_State* state)
{
    RequireFrame(state);
    float x = static_cast<float>(luaL_checknumber(state, 1));
    float y = static_cast<float>(luaL_checknumber(state, 2));
    float radius = static_cast<float>(luaL_checknumber(state, 3));
    ImU32 col = ReadDrawColor(state, 4);
    float thickness = static_cast<float>(luaL_optnumber(state, 8, 1.0));
    ImGui::GetForegroundDrawList()->AddCircle(ImVec2(x, y), radius, col, 0, thickness);
    return 0;
}

int ImGuiBinder::DrawCircleFilled(lua_State* state)
{
    RequireFrame(state);
    float x = static_cast<float>(luaL_checknumber(state, 1));
    float y = static_cast<float>(luaL_checknumber(state, 2));
    float radius = static_cast<float>(luaL_checknumber(state, 3));
    ImU32 col = ReadDrawColor(state, 4);
    ImGui::GetForegroundDrawList()->AddCircleFilled(ImVec2(x, y), radius, col, 0);
    return 0;
}

int ImGuiBinder::DrawLabel(lua_State* state)
{
    RequireFrame(state);
    float x = static_cast<float>(luaL_checknumber(state, 1));
    float y = static_cast<float>(luaL_checknumber(state, 2));
    const char* text = luaL_checkstring(state, 3);
    ImU32 col = ReadDrawColor(state, 4);
    float size = static_cast<float>(luaL_optnumber(state, 8, ImGui::GetFontSize()));
    ImGui::GetForegroundDrawList()->AddText(ImGui::GetFont(), size, ImVec2(x, y), col, text);
    return 0;
}

int ImGuiBinder::DrawLabelCentered(lua_State* state)
{
    RequireFrame(state);
    float cx = static_cast<float>(luaL_checknumber(state, 1));
    float cy = static_cast<float>(luaL_checknumber(state, 2));
    const char* text = luaL_checkstring(state, 3);
    ImU32 col = ReadDrawColor(state, 4);
    float size = static_cast<float>(luaL_optnumber(state, 8, ImGui::GetFontSize()));
    ImFont* font = ImGui::GetFont();
    ImVec2 ts = font ? font->CalcTextSizeA(size, FLT_MAX, 0.0f, text) : ImVec2(0, 0);
    ImGui::GetForegroundDrawList()->AddText(font, size, ImVec2(cx - ts.x * 0.5f, cy - ts.y * 0.5f), col, text);
    return 0;
}

int ImGuiBinder::DrawTriangleFilled(lua_State* state)
{
    RequireFrame(state);
    float x1 = static_cast<float>(luaL_checknumber(state, 1));
    float y1 = static_cast<float>(luaL_checknumber(state, 2));
    float x2 = static_cast<float>(luaL_checknumber(state, 3));
    float y2 = static_cast<float>(luaL_checknumber(state, 4));
    float x3 = static_cast<float>(luaL_checknumber(state, 5));
    float y3 = static_cast<float>(luaL_checknumber(state, 6));
    ImU32 col = ReadDrawColor(state, 7);
    ImGui::GetForegroundDrawList()->AddTriangleFilled(ImVec2(x1, y1), ImVec2(x2, y2), ImVec2(x3, y3), col);
    return 0;
}


namespace {
std::vector<ImVec2> ReadPointList(lua_State* state, int index, int& outColorIndex)
{
    std::vector<ImVec2> pts;
    if (!lua_istable(state, index)) {
        outColorIndex = index + 1;
        return pts;
    }
    int n = static_cast<int>(lua_objlen(state, index));
    pts.reserve(static_cast<size_t>(n));
    for (int i = 1; i <= n; ++i) {
        lua_rawgeti(state, index, i);
        float x = 0.0f, y = 0.0f;
        if (lua_istable(state, -1)) {
            lua_rawgeti(state, -1, 1);
            x = static_cast<float>(lua_tonumber(state, -1));
            lua_pop(state, 1);
            lua_rawgeti(state, -1, 2);
            y = static_cast<float>(lua_tonumber(state, -1));
            lua_pop(state, 1);
        }
        lua_pop(state, 1);
        pts.emplace_back(x, y);
    }
    outColorIndex = index + 1;
    return pts;
}
}

int ImGuiBinder::DrawTriangle(lua_State* state)
{
    RequireFrame(state);
    float x1 = static_cast<float>(luaL_checknumber(state, 1));
    float y1 = static_cast<float>(luaL_checknumber(state, 2));
    float x2 = static_cast<float>(luaL_checknumber(state, 3));
    float y2 = static_cast<float>(luaL_checknumber(state, 4));
    float x3 = static_cast<float>(luaL_checknumber(state, 5));
    float y3 = static_cast<float>(luaL_checknumber(state, 6));
    ImU32 col = ReadDrawColor(state, 7);
    float thickness = static_cast<float>(luaL_optnumber(state, 11, 1.0));
    ImGui::GetForegroundDrawList()->AddTriangle(ImVec2(x1, y1), ImVec2(x2, y2), ImVec2(x3, y3), col, thickness);
    return 0;
}

int ImGuiBinder::DrawQuadFilled(lua_State* state)
{
    RequireFrame(state);
    float x1 = static_cast<float>(luaL_checknumber(state, 1));
    float y1 = static_cast<float>(luaL_checknumber(state, 2));
    float x2 = static_cast<float>(luaL_checknumber(state, 3));
    float y2 = static_cast<float>(luaL_checknumber(state, 4));
    float x3 = static_cast<float>(luaL_checknumber(state, 5));
    float y3 = static_cast<float>(luaL_checknumber(state, 6));
    float x4 = static_cast<float>(luaL_checknumber(state, 7));
    float y4 = static_cast<float>(luaL_checknumber(state, 8));
    ImU32 col = ReadDrawColor(state, 9);
    ImGui::GetForegroundDrawList()->AddQuadFilled(ImVec2(x1, y1), ImVec2(x2, y2), ImVec2(x3, y3), ImVec2(x4, y4), col);
    return 0;
}

int ImGuiBinder::DrawRectFilledGradient(lua_State* state)
{
    RequireFrame(state);
    float x = static_cast<float>(luaL_checknumber(state, 1));
    float y = static_cast<float>(luaL_checknumber(state, 2));
    float w = static_cast<float>(luaL_checknumber(state, 3));
    float h = static_cast<float>(luaL_checknumber(state, 4));
    ImU32 c1 = ReadDrawColor(state, 5);
    ImU32 c2 = ReadDrawColor(state, 9);
    bool vertical = lua_isnoneornil(state, 13) ? true : (lua_toboolean(state, 13) != 0);
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    if (vertical) {
        dl->AddRectFilledMultiColor(ImVec2(x, y), ImVec2(x + w, y + h), c1, c1, c2, c2);
    } else {
        dl->AddRectFilledMultiColor(ImVec2(x, y), ImVec2(x + w, y + h), c1, c2, c2, c1);
    }
    return 0;
}

int ImGuiBinder::DrawPolyline(lua_State* state)
{
    RequireFrame(state);
    int colorIndex = 2;
    std::vector<ImVec2> pts = ReadPointList(state, 1, colorIndex);
    if (pts.size() < 2) return 0;
    ImU32 col = ReadDrawColor(state, colorIndex);
    float thickness = static_cast<float>(luaL_optnumber(state, colorIndex + 4, 1.0));
    bool closed = lua_toboolean(state, colorIndex + 5) != 0;
    ImGui::GetForegroundDrawList()->AddPolyline(pts.data(), static_cast<int>(pts.size()), col,
        closed ? ImDrawFlags_Closed : ImDrawFlags_None, thickness);
    return 0;
}

int ImGuiBinder::DrawConvexPolyFilled(lua_State* state)
{
    RequireFrame(state);
    int colorIndex = 2;
    std::vector<ImVec2> pts = ReadPointList(state, 1, colorIndex);
    if (pts.size() < 3) return 0;
    ImU32 col = ReadDrawColor(state, colorIndex);
    ImGui::GetForegroundDrawList()->AddConvexPolyFilled(pts.data(), static_cast<int>(pts.size()), col);
    return 0;
}

int ImGuiBinder::DrawNgon(lua_State* state)
{
    RequireFrame(state);
    float cx = static_cast<float>(luaL_checknumber(state, 1));
    float cy = static_cast<float>(luaL_checknumber(state, 2));
    float radius = static_cast<float>(luaL_checknumber(state, 3));
    int sides = static_cast<int>(luaL_checknumber(state, 4));
    if (sides < 3) sides = 3;
    ImU32 col = ReadDrawColor(state, 5);
    float thickness = static_cast<float>(luaL_optnumber(state, 9, 1.0));
    ImGui::GetForegroundDrawList()->AddNgon(ImVec2(cx, cy), radius, col, sides, thickness);
    return 0;
}

int ImGuiBinder::DrawNgonFilled(lua_State* state)
{
    RequireFrame(state);
    float cx = static_cast<float>(luaL_checknumber(state, 1));
    float cy = static_cast<float>(luaL_checknumber(state, 2));
    float radius = static_cast<float>(luaL_checknumber(state, 3));
    int sides = static_cast<int>(luaL_checknumber(state, 4));
    if (sides < 3) sides = 3;
    ImU32 col = ReadDrawColor(state, 5);
    ImGui::GetForegroundDrawList()->AddNgonFilled(ImVec2(cx, cy), radius, col, sides);
    return 0;
}

int ImGuiBinder::DrawEllipse(lua_State* state)
{
    RequireFrame(state);
    float cx = static_cast<float>(luaL_checknumber(state, 1));
    float cy = static_cast<float>(luaL_checknumber(state, 2));
    float rx = static_cast<float>(luaL_checknumber(state, 3));
    float ry = static_cast<float>(luaL_checknumber(state, 4));
    ImU32 col = ReadDrawColor(state, 5);
    float thickness = static_cast<float>(luaL_optnumber(state, 9, 1.0));
    float rotation = static_cast<float>(luaL_optnumber(state, 10, 0.0));
    int segments = static_cast<int>(luaL_optnumber(state, 11, 0));
    ImGui::GetForegroundDrawList()->AddEllipse(ImVec2(cx, cy), ImVec2(rx, ry), col, rotation, segments, thickness);
    return 0;
}

int ImGuiBinder::DrawEllipseFilled(lua_State* state)
{
    RequireFrame(state);
    float cx = static_cast<float>(luaL_checknumber(state, 1));
    float cy = static_cast<float>(luaL_checknumber(state, 2));
    float rx = static_cast<float>(luaL_checknumber(state, 3));
    float ry = static_cast<float>(luaL_checknumber(state, 4));
    ImU32 col = ReadDrawColor(state, 5);
    float rotation = static_cast<float>(luaL_optnumber(state, 9, 0.0));
    int segments = static_cast<int>(luaL_optnumber(state, 10, 0));
    ImGui::GetForegroundDrawList()->AddEllipseFilled(ImVec2(cx, cy), ImVec2(rx, ry), col, rotation, segments);
    return 0;
}

int ImGuiBinder::DrawArc(lua_State* state)
{
    RequireFrame(state);
    float cx = static_cast<float>(luaL_checknumber(state, 1));
    float cy = static_cast<float>(luaL_checknumber(state, 2));
    float radius = static_cast<float>(luaL_checknumber(state, 3));
    float startDeg = static_cast<float>(luaL_checknumber(state, 4));
    float endDeg = static_cast<float>(luaL_checknumber(state, 5));
    ImU32 col = ReadDrawColor(state, 6);
    float thickness = static_cast<float>(luaL_optnumber(state, 10, 2.0));
    int segments = static_cast<int>(luaL_optnumber(state, 11, 0));
    const float PI = 3.14159265358979323846f;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    dl->PathArcTo(ImVec2(cx, cy), radius, startDeg * PI / 180.0f, endDeg * PI / 180.0f, segments);
    dl->PathStroke(col, 0, thickness);
    return 0;
}

int ImGuiBinder::DrawBezierCubic(lua_State* state)
{
    RequireFrame(state);
    float x1 = static_cast<float>(luaL_checknumber(state, 1));
    float y1 = static_cast<float>(luaL_checknumber(state, 2));
    float cx1 = static_cast<float>(luaL_checknumber(state, 3));
    float cy1 = static_cast<float>(luaL_checknumber(state, 4));
    float cx2 = static_cast<float>(luaL_checknumber(state, 5));
    float cy2 = static_cast<float>(luaL_checknumber(state, 6));
    float x2 = static_cast<float>(luaL_checknumber(state, 7));
    float y2 = static_cast<float>(luaL_checknumber(state, 8));
    ImU32 col = ReadDrawColor(state, 9);
    float thickness = static_cast<float>(luaL_optnumber(state, 13, 1.0));
    int segments = static_cast<int>(luaL_optnumber(state, 14, 0));
    ImGui::GetForegroundDrawList()->AddBezierCubic(ImVec2(x1, y1), ImVec2(cx1, cy1), ImVec2(cx2, cy2), ImVec2(x2, y2), col, thickness, segments);
    return 0;
}

int ImGuiBinder::DrawBezierQuadratic(lua_State* state)
{
    RequireFrame(state);
    float x1 = static_cast<float>(luaL_checknumber(state, 1));
    float y1 = static_cast<float>(luaL_checknumber(state, 2));
    float cx = static_cast<float>(luaL_checknumber(state, 3));
    float cy = static_cast<float>(luaL_checknumber(state, 4));
    float x2 = static_cast<float>(luaL_checknumber(state, 5));
    float y2 = static_cast<float>(luaL_checknumber(state, 6));
    ImU32 col = ReadDrawColor(state, 7);
    float thickness = static_cast<float>(luaL_optnumber(state, 11, 1.0));
    int segments = static_cast<int>(luaL_optnumber(state, 12, 0));
    ImGui::GetForegroundDrawList()->AddBezierQuadratic(ImVec2(x1, y1), ImVec2(cx, cy), ImVec2(x2, y2), col, thickness, segments);
    return 0;
}

int ImGuiBinder::PushClipRect(lua_State* state)
{
    RequireFrame(state);
    float x = static_cast<float>(luaL_checknumber(state, 1));
    float y = static_cast<float>(luaL_checknumber(state, 2));
    float w = static_cast<float>(luaL_checknumber(state, 3));
    float h = static_cast<float>(luaL_checknumber(state, 4));
    bool intersect = lua_isnoneornil(state, 5) ? true : (lua_toboolean(state, 5) != 0);
    ImGui::GetForegroundDrawList()->PushClipRect(ImVec2(x, y), ImVec2(x + w, y + h), intersect);
    return 0;
}

int ImGuiBinder::PopClipRect(lua_State* state)
{
    RequireFrame(state);
    ImGui::GetForegroundDrawList()->PopClipRect();
    return 0;
}

int ImGuiBinder::MeasureText(lua_State* state)
{
    RequireFrame(state);
    const char* text = luaL_checkstring(state, 1);
    float size = static_cast<float>(luaL_optnumber(state, 2, ImGui::GetFontSize()));
    ImFont* font = ImGui::GetFont();
    ImVec2 ts = font ? font->CalcTextSizeA(size, FLT_MAX, 0.0f, text) : ImVec2(0, 0);
    lua_pushnumber(state, ts.x);
    lua_pushnumber(state, ts.y);
    return 2;
}

} // namespace moonloader
