#pragma once
#include <plugin_runtime/ui/pages.hpp>

namespace plugin_runtime::ui {
inline constexpr char startPageServiceKey[] = "ui.startPage";

struct StartPageSpec {
    std::string id;
    PageFactory factory;
};

struct StartPageSnapshot {
    ContextIdentity owner;
    std::string id;
    bool widgetAlive;
    bool visible;
    bool retiring;
};

/** Effect-owned contribution. Preparation alone never makes a candidate visible. */
class StartPageHandleV1 {
public:
    virtual ~StartPageHandleV1() = default;
    virtual Task<void> ready() const = 0;
    virtual Result<void> reveal() const = 0;
    virtual Task<CleanupReport> close() const = 0;
    virtual Result<StartPageSnapshot> snapshot() const = 0;
};

/** Optional desktop service. A single published view can occupy the start page. */
class StartPageServiceV1 {
public:
    virtual ~StartPageServiceV1() = default;
    virtual Result<std::shared_ptr<StartPageHandleV1>> add(const Context& owner, StartPageSpec spec) const = 0;
};
}
