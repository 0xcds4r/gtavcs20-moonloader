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
    static int GetContentRegionAvail(lua_State* state);
    static int GetCursorPos(lua_State* state);
    static int SetCursorPos(lua_State* state);
    static int Dummy(lua_State* state);
    static int IsItemActive(lua_State* state);
    static int IsWindowCollapsed(lua_State* state);
    static int CalcTextSize(lua_State* state);
    static int IsItemHovered(lua_State* state);
    static int IsItemClicked(lua_State* state);
    static int ColorEdit3(lua_State* state);
    static int PushItemWidth(lua_State* state);
    static int PopItemWidth(lua_State* state);
    static int GetIO(lua_State* state);
    static int LoadTexture(lua_State* state);
    static int FreeTexture(lua_State* state);
    static int Image(lua_State* state);
    static int DrawImage(lua_State* state);
    static int LoadFont(lua_State* state);
    static int PushFont(lua_State* state);
    static int PopFont(lua_State* state);
    static int DrawLine(lua_State* state);
    static int DrawRect(lua_State* state);
    static int DrawRectFilled(lua_State* state);
    static int DrawCircle(lua_State* state);
    static int DrawCircleFilled(lua_State* state);
    static int DrawLabel(lua_State* state);
    static int DrawLabelCentered(lua_State* state);
    static int DrawTriangle(lua_State* state);
    static int DrawTriangleFilled(lua_State* state);
    static int DrawQuadFilled(lua_State* state);
    static int DrawRectFilledGradient(lua_State* state);
    static int DrawPolyline(lua_State* state);
    static int DrawConvexPolyFilled(lua_State* state);
    static int DrawNgon(lua_State* state);
    static int DrawNgonFilled(lua_State* state);
    static int DrawEllipse(lua_State* state);
    static int DrawEllipseFilled(lua_State* state);
    static int DrawArc(lua_State* state);
    static int DrawBezierCubic(lua_State* state);
    static int DrawBezierQuadratic(lua_State* state);
    static int PushClipRect(lua_State* state);
    static int PopClipRect(lua_State* state);
    static int MeasureText(lua_State* state);
};

} // namespace moonloader
