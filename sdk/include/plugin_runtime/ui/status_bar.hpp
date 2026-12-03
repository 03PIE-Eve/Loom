/** @file status_bar.hpp
 * @brief Optional desktop service for owner-scoped status bar contributions.
 */
#pragma once
#include <plugin_runtime/instance.hpp>
#include <memory>
#include <optional>
#include <string>

namespace plugin_runtime::ui {

inline constexpr char statusBarServiceKey[] = "ui.statusBar";

enum class StatusBarAlignment { Left, Right };
enum class StatusBarIcon { None, Info, Warning, Error };

/** @brief Plain UTF-8 presentation. A command references the same owner's current generation. */
struct StatusBarItemValue {
    std::string text;
    std::string tooltip;
    StatusBarIcon icon = StatusBarIcon::None;
    bool visible = true;
    std::optional<std::string> commandId;
};

/** @brief Identity and placement are fixed for this registration. IDs are unique within each owner generation. */
struct StatusBarItemSpec {
    std::string id;
    std::string name;
    StatusBarAlignment alignment = StatusBarAlignment::Right;
    int priority = 0;
    StatusBarItemValue value;
};

/** @brief A handle for one registration. The instance's effect owns retirement. */
class StatusBarItemV1 {
public:
    virtual ~StatusBarItemV1() = default;
    /** @brief Completes when prepared. Replacement candidates are presented after publication. */
    virtual Task<void> ready() const = 0;
    /** @brief Updates the entire value on the owner thread while this generation is live. */
    virtual Result<void> update(StatusBarItemValue value) const = 0;
    /** @brief Request idempotent retirement and await the effect's cleanup report. */
    virtual Task<CleanupReport> close() const = 0;
};

/** @brief Desktop-owned service `ui.statusBar/v1` provided when the desktop supports status contributions. */
class StatusBarServiceV1 {
public:
    virtual ~StatusBarServiceV1() = default;
    virtual Result<std::shared_ptr<StatusBarItemV1>> add(const Context& owner, StatusBarItemSpec spec) const = 0;
};

} // namespace plugin_runtime::ui
