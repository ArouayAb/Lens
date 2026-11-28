// Tests of DeveloperTools: the overlay, the list of controls, the debug shapes and the frame rate in the title.
#include <doctest/doctest.h>

#include <memory>
#include <string>
#include "backends/DeviceFactory.hpp"
#include "engine/tools/DeveloperTools.hpp"
#include "engine/profiling/ProfilerImpl.hpp"
#include "platform/input/InputImpl.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    // A window that only remembers what the tools wrote to its title, so the tests need no display.
    class FakeWindow final : public DeveloperWindow {
    public:
        void setTitle(const char* title) override { title_ = title; }
        void setTitleSuffix(std::string suffix) override { suffix_ = std::move(suffix); }
        float contentScale() const override { return scale; }
        std::string shown() const { return title_ + suffix_; }
        float scale{1.0f};

    private:
        std::string title_;
        std::string suffix_;
    };

    DeveloperSettings on()
    {
        DeveloperSettings developer;
        developer.enabled = true;
        return developer;
    }

    OverlayInfo someInfo()
    {
        OverlayInfo info;
        info.version = "1.2.3";
        info.gpu = "Test GPU";
        info.backend = "NULL";
        return info;
    }

    std::string joined(const std::vector<std::string>& lines)
    {
        std::string text;
        for (const std::string& line : lines) text += line + "\n";
        return text;
    }

} // namespace

TEST_CASE("the overlay is nothing while the developer tools are off, and while the overlay itself is off")
{
    StatsCollector stats;
    DeveloperTools tools(stats, nullptr, nullptr, "Game", someInfo());
    DeveloperSettings developer;
    developer.enabled = false;
    developer.overlay = true;
    CHECK(tools.overlayFrame(developer) == nullptr);
    developer.enabled = true;
    developer.overlay = false;
    CHECK(tools.overlayFrame(developer) == nullptr);
}

TEST_CASE("with the tools on the overlay frame points at the statistics, the words and the user's size setting")
{
    StatsCollector stats;
    DeveloperTools tools(stats, nullptr, nullptr, "Game", someInfo());
    DeveloperSettings developer = on();
    developer.overlayScale = 2.0f;
    const OverlayFrame* frame = tools.overlayFrame(developer);
    REQUIRE(frame != nullptr);
    CHECK(frame->collector == &stats);
    REQUIRE(frame->info != nullptr);
    CHECK(frame->info->gpu == "Test GPU");
    CHECK(frame->contentScale == 1.0f); // no window: a screen density of 1
    CHECK(frame->overlayScale == 2.0f);
}

TEST_CASE("the overlay shows the vsync mode of the target")
{
    const auto device = Backends::createDevice(Rhi::BackendKind::Null, {});
    const auto target = device->createWindowTarget({});
    StatsCollector stats;
    DeveloperTools tools(stats, nullptr, target.get(), "Game", someInfo());

    target->setVsync(Rhi::VsyncMode::Off);
    CHECK(tools.overlayFrame(on())->info->vsync == "OFF");
    target->setVsync(Rhi::VsyncMode::LowLatency);
    CHECK(tools.overlayFrame(on())->info->vsync == "LOW LATENCY");
    target->setVsync(Rhi::VsyncMode::On);
    CHECK(tools.overlayFrame(on())->info->vsync == "ON");
}

TEST_CASE("the controls of the overlay are the overlay key and the game's hints, and only while the tools are on")
{
    StatsCollector stats;
    DeveloperTools tools(stats, nullptr, nullptr, "Game", someInfo());
    const ControlHint hints[] = {{"W A S D", "move"}, {"Space", "jump"}};
    tools.setControlHints(hints, 2, on());
    const std::string shown = joined(tools.overlayFrame(on())->info->controls);
    CHECK(shown.find("F3") != std::string::npos);
    CHECK(shown.find("move") != std::string::npos);
    CHECK(shown.find("jump") != std::string::npos);

    // Switching the tools off empties the controls; switching them on brings them back.
    DeveloperSettings off = on();
    off.enabled = false;
    tools.refresh(off);
    CHECK(tools.overlayFrame(on())->info->controls.empty());
    tools.refresh(on());
    CHECK(joined(tools.overlayFrame(on())->info->controls).find("move") != std::string::npos);
}

TEST_CASE("without a key, a hint without text, or no hints at all, the controls still work")
{
    StatsCollector stats;
    DeveloperTools tools(stats, nullptr, nullptr, "Game", someInfo());
    const ControlHint hints[] = {{nullptr, nullptr}};
    tools.setControlHints(hints, 1, on());
    tools.setControlHints(nullptr, 0, on());
    DeveloperSettings developer = on();
    developer.overlayKey = Key::Count; // the game keeps the key for itself
    tools.refresh(developer);
    CHECK(tools.overlayFrame(developer)->info->controls.empty());
}

TEST_CASE("debug drawing follows the developer switch and its own setting")
{
    StatsCollector stats;
    DeveloperTools tools(stats, nullptr, nullptr, "Game", someInfo());
    DeveloperSettings developer = on();
    tools.refresh(developer);
    CHECK(tools.debug().enabled());

    developer.debugDraw = false;
    tools.refresh(developer);
    CHECK_FALSE(tools.debug().enabled());

    developer.debugDraw = true;
    developer.enabled = false;
    tools.refresh(developer);
    CHECK_FALSE(tools.debug().enabled());
}

TEST_CASE("debug shapes last for one frame")
{
    StatsCollector stats;
    DeveloperTools tools(stats, nullptr, nullptr, "Game", someInfo());
    tools.refresh(on());
    tools.debug().line({0, 0, 0}, {1, 1, 1});
    CHECK_FALSE(tools.debug().vertices().empty());
    tools.frameFinished();
    CHECK(tools.debug().vertices().empty());
}

TEST_CASE("the overlay key counts only while the developer tools are on")
{
    StatsCollector stats;
    DeveloperTools tools(stats, nullptr, nullptr, "Game", someInfo());
    InputImpl input;
    CHECK_FALSE(tools.overlayKeyPressed(on(), input));

    input.keyEvent(Key::F3, true);
    CHECK(tools.overlayKeyPressed(on(), input));
    DeveloperSettings off = on();
    off.enabled = false;
    CHECK_FALSE(tools.overlayKeyPressed(off, input));
    DeveloperSettings noKey = on();
    noKey.overlayKey = Key::Count;
    CHECK_FALSE(tools.overlayKeyPressed(noKey, input));
}

TEST_CASE("the frame rate is written to the window title once per second, and only when asked for")
{
    FakeWindow window;
    StatsCollector stats;
    DeveloperTools tools(stats, &window, nullptr, "Game", someInfo());
    DeveloperSettings quiet; // frameRateInTitle is off by default
    tools.frameStarted(1.5, quiet);
    CHECK(window.shown().find("FPS") == std::string::npos);

    DeveloperSettings showing;
    showing.frameRateInTitle = true;
    tools.frameStarted(0.4, showing);
    CHECK(window.shown().find("FPS") == std::string::npos); // not a second yet
    tools.frameStarted(0.7, showing);
    CHECK(window.shown().find("FPS") != std::string::npos);
}

TEST_CASE("the list of controls goes after the window's title while the tools are on")
{
    FakeWindow window;
    StatsCollector stats;
    DeveloperTools tools(stats, &window, nullptr, "Game", someInfo());
    const ControlHint hints[] = {{"W A S D", "move"}};
    tools.setControlHints(hints, 1, on());
    CHECK(window.shown().find("move") != std::string::npos);

    DeveloperSettings off = on();
    off.enabled = false;
    tools.refresh(off);
    CHECK(window.shown().find("move") == std::string::npos);
}

TEST_CASE("the overlay is drawn at the screen density of the window, and at 1 without one")
{
    FakeWindow window;
    window.scale = 2.0f;
    StatsCollector stats;
    DeveloperTools tools(stats, &window, nullptr, "Game", someInfo());
    CHECK(tools.overlayFrame(on())->contentScale == 2.0f);
}

TEST_CASE("the controls of the actions come before the game's hints, replace the ones given before, and go away with the developer tools")
{
    StatsCollector stats;
    DeveloperTools tools(stats, nullptr, nullptr, "Game", someInfo());
    const ControlHint hints[] = {{"F5", "save settings"}};
    tools.setControlHints(hints, 1, on());
    tools.setActionHints({{"A D", "move sideways"}, {"R / Pad Y", "new round"}}, on());

    const std::string shown = joined(tools.overlayFrame(on())->info->controls);
    CHECK(shown.find("[A D] move sideways") != std::string::npos);
    CHECK(shown.find("[R / Pad Y] new round") != std::string::npos);
    CHECK(shown.find("[F5] save settings") != std::string::npos);
    CHECK(shown.find("move sideways") < shown.find("save settings")); // the actions first

    tools.setActionHints({{"Space", "jump"}}, on()); // what the actions say now, not what they said
    const std::string later = joined(tools.overlayFrame(on())->info->controls);
    CHECK(later.find("jump") != std::string::npos);
    CHECK(later.find("move sideways") == std::string::npos);
    CHECK(later.find("save settings") != std::string::npos);

    DeveloperSettings off = on();
    off.enabled = false;
    tools.setActionHints({{"Space", "jump"}}, off);
    CHECK(tools.overlayFrame(on())->info->controls.empty());
}

TEST_CASE("the overlay starts on the frame page, the page key shows the next one, and the overlay frame carries the page and the profiler")
{
    StatsCollector stats;
    ProfilerImpl profiler;
    DeveloperTools tools(stats, nullptr, nullptr, "Game", someInfo(), &profiler);
    CHECK(tools.overlayPage() == OverlayPage::Frame);
    const OverlayFrame* frame = tools.overlayFrame(on());
    REQUIRE(frame != nullptr);
    CHECK(frame->view.page == OverlayPage::Frame);
    CHECK(frame->view.profiler == &profiler);
    CHECK(frame->view.pageLine);

    tools.showNextOverlayPage();
    CHECK(tools.overlayFrame(on())->view.page == OverlayPage::Scopes);
    for (int i = 0; i < 3; ++i) tools.showNextOverlayPage();
    CHECK(tools.overlayPage() == OverlayPage::Frame); // round
}

TEST_CASE("the page key works only while the developer tools and the overlay are on, and a key of Count turns it off")
{
    StatsCollector stats;
    DeveloperTools tools(stats, nullptr, nullptr, "Game", someInfo());
    InputImpl input;
    input.keyEvent(Key::F4, true);
    CHECK(tools.overlayPageKeyPressed(on(), input));

    DeveloperSettings developer = on();
    developer.enabled = false;
    CHECK_FALSE(tools.overlayPageKeyPressed(developer, input));
    developer = on();
    developer.overlay = false;
    CHECK_FALSE(tools.overlayPageKeyPressed(developer, input)); // there is no overlay to turn the page of
    developer = on();
    developer.overlayPageKey = Key::Count;
    CHECK_FALSE(tools.overlayPageKeyPressed(developer, input));
    developer.overlayPageKey = Key::F9;
    CHECK_FALSE(tools.overlayPageKeyPressed(developer, input)); // another key
}

TEST_CASE("the page key is in the list of controls, next to the overlay key, unless it is turned off")
{
    StatsCollector stats;
    DeveloperTools tools(stats, nullptr, nullptr, "Game", someInfo());
    tools.refresh(on());
    const std::string shown = joined(tools.overlayFrame(on())->info->controls);
    CHECK(shown.find("F4") != std::string::npos);
    CHECK(shown.find("overlay page") != std::string::npos);

    DeveloperSettings developer = on();
    developer.overlayPageKey = Key::Count;
    tools.refresh(developer);
    CHECK(joined(tools.overlayFrame(developer)->info->controls).find("overlay page") == std::string::npos);
}
