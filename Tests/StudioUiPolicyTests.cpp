#include "../Studio/src/HeightProfile.h"
#include "../Studio/src/LuaSyntax.h"
#include "../Studio/src/StudioTextureDrag.h"
#include "../Studio/src/StudioUiPolicy.h"
#include <cstdlib>
#include <iostream>

using namespace renegade::studio::ui;
static void Check(bool condition, const char* message)
{
    if (!condition) { std::cerr << message << '\n'; std::exit(1); }
}
int main()
{
    {
        using namespace renegade::studio::lua_source;
        const std::wstring_view source = L"local a = 'a\\'b' -- if\r--[=[\rreturn 1 ]=]\rplay([[end]], true)";
        const Token expected[] = { Token::Keyword, Token::String, Token::Comment,
            Token::Comment, Token::Function, Token::String, Token::Value };
        const std::wstring_view values[] = { L"local", L"'a\\'b'", L"-- if",
            L"--[=[\rreturn 1 ]=]", L"play", L"[[end]]", L"true" };
        size_t i = 0;
        Scan(source, [&](size_t first, size_t end, Token token) {
            Check(i < 7 && token == expected[i] && source.substr(first, end-first) == values[i],
                "Lua editor colours must follow source ranges across lines and escapes");
            ++i;
        });
        Check(i == 7, "Lua scanner skipped source tokens");
    }
    {
        HeightProfile p{{.01f,.1f,.11f,.2f}};
        Check(p.Valid() && p.Value(0)==0 && p.Value(.105f)==1 && p.Value(1)==0,
            "Cloud ramp and plateau must match the native four breakpoints");
        p.Move(1,1); p.Move(2,-1);
        Check(p.Valid() && p.points[1]==p.points[2],"Overlapping plateau handles must remain editable");
        p.Move(0,.8f); p.Move(3,0);
        Check(p.Valid() && p.points[0]<p.points[1] && p.points[3]>p.points[2],"Ramps cannot collapse");
        const auto before=p.points;
        p.Move(0,NAN); p.Move(-1,.4f);
        Check(p.points==before,"Invalid handles must not change the profile");
    }

    {
        TextureDrag drag;
        const TextureDrag::Mapping start{2.f, 3.f, -.35f, .9f};
        drag.Grab(start,.2f,.8f,0,400.f,TextureDrag::Tool::Move);
        auto near = [](float a,float b) { return std::abs(a-b) < .00001f; };
        auto moved = drag.At(.4f,.5f,0,410.f);
        Check(near(.4f*moved.u + moved.x,.2f*start.u + start.x) &&
            near(.5f*moved.v + moved.y,.8f*start.v + start.y),
            "Drag must preserve the original texel under the pointer");
        auto back = drag.At(.2f,.8f,0,500.f);
        Check(near(back.x,start.x) && near(back.y,start.y),
            "Returning the cursor to the start must not accumulate drift");
        drag.Grab(moved,.4f,.5f,0,410.f,TextureDrag::Tool::Move);
        auto resumed = drag.At(.4f,.5f,0,410.f);
        Check(near(resumed.x,moved.x) && near(resumed.y,moved.y),
            "Re-grabbing a preview must not reset the mapping");
        drag.Grab(start,.2f,.8f,0,400.f,TextureDrag::Tool::Scale);
        auto scaled = drag.At(0,0,0,250.f);
        Check(near(scaled.u,1.f) && near(scaled.v,1.5f) &&
            near(.2f*scaled.u+scaled.x,.2f*start.u + start.x) &&
            near(.8f*scaled.v+scaled.y,.8f*start.v + start.y),
            "Scale must anchor the grabbed UV and keep aspect ratio");
        for (float y : {-3000.f,3000.f})
        {
            scaled = drag.At(0,0,0,y);
            Check(scaled.u >= .00999f && scaled.v <= 10.00001f &&
                near(scaled.u/scaled.v,start.u/start.v), "Scale limits changed the aspect ratio");
        }
        drag.Grab(start,.2f,.8f,100.f,400.f,TextureDrag::Tool::Rotate);
        const auto turn = drag.At(0,0,280.f,401.f);
        const auto sample = start.Sample(.2f,.8f);
        const auto pivot = turn.Sample(.2f,.8f);
        const auto right = turn.Sample(.7f,.8f);
        Check(near(turn.degrees,90) && near(pivot.x,sample.x) && near(pivot.y,sample.y) &&
            near(right.x,pivot.x) && near(right.y,pivot.y-1.f),
            "A quarter turn must preserve the grab on non-uniform tiling");
        Check(near(drag.At(0,0,186,0,true).degrees,45) &&
            near(drag.At(0,0,820,0).degrees,0), "Snapping and full turns");
        drag.Grab(turn,.2f,.8f,20,20,TextureDrag::Tool::Move);
        const auto slid = drag.At(.4f,.5f,42,30);
        const auto follow = slid.Sample(.4f,.5f);
        Check(near(follow.x,pivot.x) && near(follow.y,pivot.y), "Grab after rotation");
        drag.Grab(slid,.4f,.5f,20,200,TextureDrag::Tool::Scale);
        const auto zoom = drag.At(0,0,20,50);
        Check(near(zoom.Sample(.4f,.5f).x,pivot.x) && near(zoom.Sample(.4f,.5f).y,pivot.y) &&
            near(zoom.degrees,90) && near(zoom.v,1.5f), "Scale after move and rotation");
        using Tool = TextureDrag::Tool;
        const TextureDrag::Point centre{.2f,.8f}, px{1.f/2048,1.f/512};
        auto step=[&](Tool mode,int x,int y)
        {
            return TextureDrag::Step(start,mode,centre,px,x,y);
        };
        const auto one=step(Tool::Move,1,-1);
        Check(near(one.x,start.x-px.x) && near(one.y,start.y+px.y),
            "An arrow moves by a single texel on each axis of a rectangular texture");
        const auto quarter=step(Tool::Rotate,4,0);
        const auto full=step(Tool::Rotate,16,0);
        Check(step(Tool::Rotate,-1,0).degrees==-22.5f && quarter.degrees==90 &&
            near(quarter.Sample(.2f,.8f).x,sample.x) && near(quarter.Sample(.2f,.8f).y,sample.y) &&
            full.x==start.x && full.y==start.y && full.degrees==start.degrees,
            "Keyboard turns must preserve the anchor and close exactly after sixteen taps");
        const auto scale=step(Tool::Scale,0,-1);
        Check(near(start.u/scale.u,1.01f) && near(start.v/scale.v,1.01f) &&
            near(scale.Sample(.2f,.8f).x,sample.x) && near(scale.Sample(.2f,.8f).y,sample.y) &&
            near(start.u/step(Tool::Scale,0,1).u,.99f),"Size changes one percent around the pivot");
        drag.Grab({},0,0,0,0,Tool::Move);
        const auto snapped=drag.At(.65f*px.x,1.4f*px.y,0,0,true,px);
        Check(snapped.x==-px.x && snapped.y==-px.y,"Snapped drag uses the map resolution");
        drag.Grab({},0,0,0,0,Tool::Scale);
        Check(near(1.f/drag.At(0,0,0,-15,true).v,1.07f),"Snapped zoom uses whole percentages");
    }
    for (int panel = 280; panel <= 520; ++panel)
    {
        const float content = InspectorContentWidth(float(panel), 20.f);
        const float side = MaterialTileSide(content);
        Check(side >= 70.f && MaterialTileLeft(content, 0) == 12.f &&
            MaterialTileLeft(content, 1) - 12.f - side >= 5.99f &&
            MaterialTileLeft(content, 2) + side <= 12.f + content + .01f,
            "Material tiles must stay clear of neighbours and the scroll bar");
    }
    const auto hd = DefaultScenePanels(1920.f);
    Check(hd.hierarchy == 236.f && hd.inspector == 296.f,
        "Full HD initial layout should reserve 1388 pixels for the scene");
    for (int w = 1024; w <= 3840; ++w)
    {
        const auto panels = DefaultScenePanels(float(w));
        Check(panels.hierarchy >= 220 && panels.inspector >= 280 &&
            w - panels.hierarchy - panels.inspector >= w * .5f,
            "Initial layout must respect panel minima and reserve half the width");
        const float toolsEnd = CompactSceneTools(float(w)) ? 712.f : 860.f;
        Check(w - 268.f - 12.f - TestGameWidth(float(w)) >= toolsEnd,
            "Test Game overlaps the left toolbar");
    }
    Check(TestGameWidth(1280.f) == 32 && TestGameWidth(1366.f) == 160,
        "Test Game must keep the compact button on narrow layouts");

    // Every blocking surface must independently suppress world markers,
    // including a loading cover retained after background work completes.
    for (unsigned mask = 0; mask < 64; ++mask)
    {
        SceneOverlayState surface;
        surface.levelWorkspace = !(mask & 1);
        surface.hub = (mask & 2) != 0;
        surface.loading = (mask & 4) != 0;
        surface.runtime = (mask & 8) != 0;
        surface.physics = (mask & 16) != 0;
        surface.toolWindow = (mask & 32) != 0;
        Check(surface.Visible() == (mask == 0), "World overlay escaped a blocking surface");
        Check(surface.CanNavigateViewport() == ((mask & ~16u) == 0),
              "Viewport navigation must stay available with the Physics Lab dock open");
    }
    Check(InspectorContentWidth(280.f,20.f)==236.f, "Narrow inspector forgot its scrollbar column");
    Check(InspectorContentWidth(360.f,20.f)==316.f, "Normal inspector content width is wrong");
    Check(InspectorContentWidth(20.f,20.f)>0.f, "Tiny width produced a negative control size");
    for (const float panel : {280.f,360.f,480.f})
        Check(12.f+InspectorContentWidth(panel,20.f)<=panel-20.f-12.f,
              "Control or numeric field intrudes into the scrollbar");
    ReleaseAction gesture;
    Check(gesture.Release(2) == -1, "Release without press invoked an action");
    gesture.Begin(2);
    Check(gesture.Target() == 2, "Held row lost its visual state");
    Check(gesture.Release(2) == 2, "Matching release did not invoke");
    Check(gesture.Release(2) == -1, "One press invoked twice");
    gesture.Begin(2);
    Check(gesture.Release(3) == -1, "Dragging onto a different row invoked it");
    gesture.Begin(2);
    Check(gesture.Release(-1) == -1, "Dragging outside invoked a row");
    gesture.Begin(2); gesture.Cancel();
    Check(gesture.Release(2) == -1, "Escape/focus loss left a pending action");
    gesture.Begin(32 + 11);
    Check(gesture.Release(32 + 11) == 43, "Last Add row cannot activate");
    ButtonVisual button;
    Check(button.Depression() == 0, "Idle button is depressed");
    button.pressed = true;
    Check(button.Depression() == 2, "Held button lacks tactile offset");
    button.enabled = false;
    Check(button.Depression() == 0, "Disabled button responds to press");
    std::cout << "Studio UI policy checks passed\n";
}
