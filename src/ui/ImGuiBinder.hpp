#pragma once

struct lua_State;

namespace moonloader {

class LuaScript;

class ImGuiBinder {
public:
    static void Bind(lua_State* state, LuaScript& script);

private:
    static LuaScript* UpvalueScript(lua_State* state);
    static void RegisterFunction(lua_State* state, int tableIndex, const char* name,
                                 int (*function)(lua_State*), LuaScript& script);
    static void RequireFrame(lua_State* state);

    static int OnDraw(lua_State* state);
    static int ClearDraw(lua_State* state);
    static int IsReady(lua_State* state);
    static int SetInputCapture(lua_State* state);
    static int BeginWindow(lua_State* state);
    static int EndWindow(lua_State* state);
    static int Text(lua_State* state);
    static int TextColored(lua_State* state);
    static int TextWrapped(lua_State* state);
    static int Bullet(lua_State* state);
    static int BulletText(lua_State* state);
    static int Separator(lua_State* state);
    static int Spacing(lua_State* state);
    static int NewLine(lua_State* state);
    static int SameLine(lua_State* state);
    static int Button(lua_State* state);
    static int SmallButton(lua_State* state);
    static int Checkbox(lua_State* state);
    static int SliderFloat(lua_State* state);
    static int SliderInt(lua_State* state);
    static int DragFloat(lua_State* state);
    static int DragInt(lua_State* state);
    static int InputText(lua_State* state);
    static int InputMultiline(lua_State* state);
    static int InputInt(lua_State* state);
    static int InputFloat(lua_State* state);
    static int Combo(lua_State* state);
    static int ProgressBar(lua_State* state);
    static int CollapsingHeader(lua_State* state);
    static int TreeNode(lua_State* state);
    static int TreePop(lua_State* state);
    static int BeginChild(lua_State* state);
    static int EndChild(lua_State* state);
    static int BeginTabBar(lua_State* state);
    static int EndTabBar(lua_State* state);
    static int BeginTabItem(lua_State* state);
    static int EndTabItem(lua_State* state);
    static int BeginGroup(lua_State* state);
    static int EndGroup(lua_State* state);
    static int SetNextWindowPos(lua_State* state);
    static int SetNextWindowSize(lua_State* state);
    static int SetNextWindowCollapsed(lua_State* state);
    static int GetWindowPos(lua_State* state);
    static int GetWindowSize(lua_State* state);
    static int CalcTextSize(lua_State* state);
    static int IsItemHovered(lua_State* state);
    static int IsItemClicked(lua_State* state);
    static int ColorEdit3(lua_State* state);
    static int PushItemWidth(lua_State* state);
    static int PopItemWidth(lua_State* state);
    static int GetIO(lua_State* state);
};

} // namespace moonloader
